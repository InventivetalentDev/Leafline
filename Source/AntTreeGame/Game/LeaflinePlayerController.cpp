#include "Game/LeaflinePlayerController.h"
#include "Misc/App.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntCamera.h"
#include "Ant/AntMovementComponent.h"
#include "Debug/LeafDebug.h"
#include "Game/Upgrades.h"
#include "UI/LeaflineHUD.h"
#include "UI/Credits.h"
#include "World/DayDirector.h"
#include "World/ExposureOverlay.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "InputAction.h"
#include "World/BirdSystem.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "AudioDevice.h"
#include "Audio/LeafSound.h"
#include "Engine/Engine.h"
#include "InputKeyEventArgs.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/PlatformProcess.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <Windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	/** O7: the cut button's device state, read now: 1 down, 0 up, -1 not known here. Windows: the mouse button (the logical
	 *  left one, swapped buttons allowed for) and E from the hardware; the pad's face button from its polled state. */
	int32 PollCutDevice(const APlayerController* PC)
	{
		if (LeafDebug::CutTestPhys >= 0) return LeafDebug::CutTestPhys;
#if PLATFORM_WINDOWS
		const int Lmb = ::GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
		const bool bDown = (::GetAsyncKeyState(Lmb) & 0x8000) != 0 || (::GetAsyncKeyState('E') & 0x8000) != 0 ||
			PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Left);
		return bDown ? 1 : 0;
#else
		return -1;
#endif
	}

	const FKey& CutKeyAt(int32 i)
	{
		static const FKey Keys[3] = { EKeys::LeftMouseButton, EKeys::E, EKeys::Gamepad_FaceButton_Left };
		return Keys[i];
	}

	/** O7: sends the engine a key event as if from the device (the stuck key's release, Leaf.CutInputTest's presses). */
	void SendKey(APlayerController* PC, const FKey& Key, EInputEvent Event)
	{
		const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0); // the first local device (keyboard and mouse)
		FViewport* Viewport = PC->GetLocalPlayer() && PC->GetLocalPlayer()->ViewportClient ? PC->GetLocalPlayer()->ViewportClient->Viewport : nullptr;
		PC->InputKey(FInputKeyEventArgs(Viewport, Device, Key, Event, FPlatformTime::Cycles64()));
	}

	/** Leaf.CutInputTest's state (file-local: debug only). */
	struct FCutTest
	{
		int32 Mode = 0;      // as LeafDebug::CutTestRequest (1..4)
		int32 Queue = 0;     // "all": the modes still to run after this one
		int32 Step = 0;
		double T = 0.0;
		float SizeHeld = -1.f;
		bool bStallNow = false;
		bool bSawCut = false;
		int32 Pass = 0, Fail = 0;
	};
	FCutTest GCutTest;

	const TCHAR* CutTestName(int32 Mode)
	{
		switch (Mode) { case 1: return TEXT("lost"); case 2: return TEXT("stall"); case 3: return TEXT("focus"); case 4: return TEXT("tap"); default: return TEXT("?"); }
	}
}

namespace
{
	void FinishCutTestMode(APlayerController* PC, AAntPawn* Ant, bool bPass, const FString& Detail)
	{
		FCutTest& T = GCutTest;
		(bPass ? T.Pass : T.Fail)++;
		const ADayDirector* D = ADayDirector::Get(PC);
		UE_LOG(LogLeafline, Log, TEXT("Cut input test %s: %s: %s (poll %s, focus rule %s)"), CutTestName(T.Mode), bPass ? TEXT("PASS") : TEXT("FAIL"), *Detail,
			D && D->CleanCut.bCutPollButtons ? TEXT("on") : TEXT("off"), D && D->CleanCut.bCutEndOnFocusLoss ? TEXT("on") : TEXT("off"));
		// Clean up: the button up for the engine and the device, the piece gone so the next mode can cut.
		LeafDebug::CutTestPhys = 0;
		LeafDebug::CutTestNoFocusFrames = 0;
		if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) SendKey(PC, EKeys::LeftMouseButton, IE_Released);
		if (Ant && Ant->IsCutting()) Ant->EndCutNow(TEXT("the test ended"));
		if (Ant && Ant->IsCarrying()) Ant->ClearFragment();
		T.Step = 9; // a few frames for the release to reach the engine before the next mode
		T.T = FPlatformTime::Seconds();
	}

	/** Leaf.CutInputTest, before the input is read this frame. */
	void TickCutTestBegin(APlayerController* PC, AAntPawn* Ant)
	{
		FCutTest& T = GCutTest;
		if (LeafDebug::CutTestRequest > 0)
		{
			T = FCutTest();
			const int32 R = LeafDebug::CutTestRequest;
			LeafDebug::CutTestRequest = 0;
			T.Mode = R == 5 ? 1 : R;
			T.Queue = R == 5 ? 3 : 0;
			LeafDebug::bCutTestActive = true;
		}
		if (T.Mode == 0) return;
		const double Now = FPlatformTime::Seconds();
		if (!Ant)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Cut input test: no ant"));
			T.Mode = 0;
			LeafDebug::bCutTestActive = false;
			return;
		}
		switch (T.Step)
		{
		case 0:
			if (Ant->GetLeafInReach() == INDEX_NONE || Ant->IsCarrying() || Ant->IsCutting())
			{
				FinishCutTestMode(PC, Ant, false, TEXT("no leaf in reach (Leaf.GoLeaf first), or the ant carries or cuts"));
				return;
			}
			SendKey(PC, EKeys::LeftMouseButton, IE_Pressed);
			if (T.Mode == 4)
			{
				SendKey(PC, EKeys::LeftMouseButton, IE_Released); // the whole tap inside one frame
				LeafDebug::CutTestPhys = 0;
			}
			else
			{
				LeafDebug::CutTestPhys = 1;
			}
			T.Step = 1;
			T.T = Now;
			break;
		case 1:
			if (Ant->IsCutting()) T.bSawCut = true;
			if (T.Mode == 4)
			{
				if (Now - T.T > 0.5)
				{
					FinishCutTestMode(PC, Ant, T.bSawCut && !Ant->IsCutting(),
						FString::Printf(TEXT("a press and release in one frame %s a cut%s"), T.bSawCut ? TEXT("started") : TEXT("did not start"),
							Ant->IsCutting() ? TEXT(", and it is still cutting") : TEXT(" (and it ended: a tap cuts nothing, below the minimum size)")));
				}
				break;
			}
			if (!T.bSawCut && Now - T.T > 0.3)
			{
				FinishCutTestMode(PC, Ant, false, TEXT("the press did not start a cut"));
				return;
			}
			if (T.bSawCut && Now - T.T >= LeafDebug::CutTestHold)
			{
				if (T.Mode == 3)
				{
					// Focus goes now: the cut must end in this frame's ant tick, at the size it has now.
					T.SizeHeld = Ant->GetCutSize();
					LeafDebug::CutTestNoFocusFrames = 20;
					T.Step = 3;
				}
				else
				{
					// This frame reads the button held; the release happens during a 200 ms stall at its end (TickCutTestEnd).
					T.bStallNow = true;
					T.Step = 2;
				}
				T.T = Now;
			}
			break;
		case 2:
			// The frame after the stall: the size the player let go at is the size now, before the ant ticks.
			T.SizeHeld = Ant->GetCutSize();
			T.Step = 3;
			T.T = Now;
			break;
		case 3:
			if (!Ant->IsCutting())
			{
				const float Piece = Ant->GetCarriedSize();
				const bool bPass = Ant->IsCarrying() && FMath::Abs(Piece - T.SizeHeld) < 0.005f;
				FinishCutTestMode(PC, Ant, bPass, FString::Printf(TEXT("size held %.3f, piece %.3f, cut ended %.0f ms after the release"),
					T.SizeHeld, Piece, (Now - T.T) * 1000.0));
			}
			else if (Now - T.T > 2.0)
			{
				FinishCutTestMode(PC, Ant, false, FString::Printf(TEXT("still cutting 2 s after the release: size held %.3f, now %.3f (stuck)"), T.SizeHeld, Ant->GetCutSize()));
			}
			break;
		case 9:
			if (Now - T.T > 0.3)
			{
				LeafDebug::CutTestPhys = -1;
				if (T.Queue > 0)
				{
					--T.Queue;
					++T.Mode;
					T.Step = 0;
					T.bSawCut = false;
					T.SizeHeld = -1.f;
				}
				else
				{
					UE_LOG(LogLeafline, Log, TEXT("Cut input test done: %d passed, %d failed"), T.Pass, T.Fail);
					T.Mode = 0;
					LeafDebug::bCutTestActive = false;
				}
			}
			break;
		default:
			break;
		}
	}

	/** Leaf.CutInputTest, after the input has gone to the ant this frame: the stalled release. */
	void TickCutTestEnd(APlayerController* PC)
	{
		FCutTest& T = GCutTest;
		if (!T.bStallNow) return;
		T.bStallNow = false;
		FPlatformProcess::Sleep(0.2f);
		LeafDebug::CutTestPhys = 0; // let go during the stall
		if (T.Mode == 2) SendKey(PC, EKeys::LeftMouseButton, IE_Released); // the release arrives (mode lost: it never does)
		UE_LOG(LogLeafline, Log, TEXT("Cut input test %s: 200 ms stall, button let go during it%s"), CutTestName(T.Mode),
			T.Mode == 2 ? TEXT(", release event delivered") : TEXT(", release event lost"));
	}
}

ALeaflinePlayerController::ALeaflinePlayerController()
{
	bAutoManageActiveCameraTarget = false;
	bShowMouseCursor = false;
	// While paused the engine only calls Tick, not PlayerTick, unless this is set; pause and resume live in PlayerTick.
	bShouldPerformFullTickWhenPaused = true;
}

AAntPawn* ALeaflinePlayerController::GetAnt() const
{
	return Cast<AAntPawn>(GetPawn());
}

void ALeaflinePlayerController::CreateInput()
{
	if (MappingContext) return;

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	MoveAction = MakeAction(TEXT("IA_Move"), EInputActionValueType::Axis2D);
	LookMouseAction = MakeAction(TEXT("IA_LookMouse"), EInputActionValueType::Axis2D);
	LookStickAction = MakeAction(TEXT("IA_LookStick"), EInputActionValueType::Axis2D);
	SprintAction = MakeAction(TEXT("IA_Sprint"), EInputActionValueType::Boolean);
	CutAction = MakeAction(TEXT("IA_Cut"), EInputActionValueType::Boolean);
	GripAction = MakeAction(TEXT("IA_Grip"), EInputActionValueType::Boolean);
	SendHomeAction = MakeAction(TEXT("IA_SendHome"), EInputActionValueType::Boolean);
	FollowAction = MakeAction(TEXT("IA_Follow"), EInputActionValueType::Boolean);
	CycleAction = MakeAction(TEXT("IA_Cycle"), EInputActionValueType::Boolean);
	PauseAction = MakeAction(TEXT("IA_Pause"), EInputActionValueType::Boolean);
	DropAction = MakeAction(TEXT("IA_Drop"), EInputActionValueType::Boolean);
	CancelAction = MakeAction(TEXT("IA_Cancel"), EInputActionValueType::Boolean);
	// Resume and quit must still work while the game is paused.
	PauseAction->bTriggerWhenPaused = true;
	SendHomeAction->bTriggerWhenPaused = true;
	// The pause menu is driven by the stick / WASD and confirmed with cut or grip.
	MoveAction->bTriggerWhenPaused = true;
	CutAction->bTriggerWhenPaused = true;
	GripAction->bTriggerWhenPaused = true;
	// Mouse movement shows the cursor on the pause screen (mouse look itself is ignored in menus).
	LookMouseAction->bTriggerWhenPaused = true;

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Leafline"));
	UInputMappingContext* Ctx = MappingContext;
	auto Swizzle = [Ctx]() { return NewObject<UInputModifierSwizzleAxis>(Ctx); };
	auto Negate = [Ctx]() { return NewObject<UInputModifierNegate>(Ctx); };
	auto DeadZone = [Ctx]()
	{
		UInputModifierDeadZone* D = NewObject<UInputModifierDeadZone>(Ctx);
		D->LowerThreshold = 0.18f;
		return D;
	};

	// Move: WASD and left stick. Value is (X right, Y forward).
	Ctx->MapKey(MoveAction, EKeys::W).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& M = Ctx->MapKey(MoveAction, EKeys::S);
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
	}
	Ctx->MapKey(MoveAction, EKeys::A).Modifiers.Add(Negate());
	Ctx->MapKey(MoveAction, EKeys::D);
	Ctx->MapKey(MoveAction, EKeys::Gamepad_Left2D).Modifiers.Add(DeadZone());

	Ctx->MapKey(LookMouseAction, EKeys::Mouse2D);
	Ctx->MapKey(LookStickAction, EKeys::Gamepad_Right2D).Modifiers.Add(DeadZone());

	Ctx->MapKey(SprintAction, EKeys::LeftShift);
	Ctx->MapKey(SprintAction, EKeys::Gamepad_LeftTrigger);
	Ctx->MapKey(CutAction, EKeys::LeftMouseButton);
	Ctx->MapKey(CutAction, EKeys::E);
	Ctx->MapKey(CutAction, EKeys::Gamepad_FaceButton_Left);
	Ctx->MapKey(GripAction, EKeys::SpaceBar);
	Ctx->MapKey(GripAction, EKeys::Gamepad_FaceButton_Bottom);
	Ctx->MapKey(SendHomeAction, EKeys::Q);
	Ctx->MapKey(SendHomeAction, EKeys::Gamepad_FaceButton_Top);
	Ctx->MapKey(FollowAction, EKeys::F);
	Ctx->MapKey(FollowAction, EKeys::Gamepad_RightShoulder);
	Ctx->MapKey(CycleAction, EKeys::Tab);
	Ctx->MapKey(CycleAction, EKeys::Gamepad_LeftShoulder);
	Ctx->MapKey(PauseAction, EKeys::Escape);
	Ctx->MapKey(PauseAction, EKeys::P);
	Ctx->MapKey(PauseAction, EKeys::Gamepad_Special_Right);
	// The bird's bait (World/BirdSystem.*): only acts while the bird is about and the ant carries a piece.
	Ctx->MapKey(DropAction, EKeys::G);
	Ctx->MapKey(DropAction, EKeys::Gamepad_FaceButton_Right);
	// F2: while aiming a puffball, keep it (the pad's B then drops nothing; see PlayerTick). Nothing else reads it.
	Ctx->MapKey(CancelAction, EKeys::RightMouseButton);
	Ctx->MapKey(CancelAction, EKeys::Gamepad_FaceButton_Right);
}

void ALeaflinePlayerController::EnsureCamera()
{
	if (AntCamera) return;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	AntCamera = GetWorld()->SpawnActor<AAntCamera>(AAntCamera::StaticClass(), FTransform::Identity, Params);
}

void ALeaflinePlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;

	CreateInput();
	LoadOptions();
	if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Sub->AddMappingContext(MappingContext, 0);
	}
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;

	EnsureCamera();
	if (AntCamera)
	{
		if (AAntPawn* Ant = GetAnt()) AntCamera->SetTarget(Ant, false);
		SetViewTarget(AntCamera);
	}
}

void ALeaflinePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	EnsureCamera();
	if (AntCamera)
	{
		AntCamera->SetTarget(Cast<AAntPawn>(InPawn), bPossessedBefore);
		SetViewTarget(AntCamera);
	}
	bPossessedBefore = true;
}

void ALeaflinePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	UEnhancedPlayerInput* Input = Cast<UEnhancedPlayerInput>(PlayerInput);
	if (!Input || !MoveAction || !AntCamera) return;

	// Without focus (alt-tab, clicking another window) the input system stops getting stick updates and the last
	// analog value would stay applied: the camera kept spinning. Ignore device input until focus returns.
	const bool bHasFocus = FApp::HasFocus();
	FVector2D Move = bHasFocus ? Input->GetActionValue(MoveAction).Get<FVector2D>() : FVector2D::ZeroVector;
	Move.Y = FMath::Clamp(Move.Y + LeafDebug::AutoMove, -1.0, 1.0);
	Move.X = FMath::Clamp(Move.X + LeafDebug::AutoStrafe, -1.0, 1.0);

	if (!Director.IsValid()) Director = ADayDirector::Get(this);
	const bool bMenu = (Director.IsValid() && Director->IsMenuPhase()) || IsPaused();

	const FVector2D Mouse = bHasFocus ? Input->GetActionValue(LookMouseAction).Get<FVector2D>() : FVector2D::ZeroVector;
	FVector2D Stick = bHasFocus ? Input->GetActionValue(LookStickAction).Get<FVector2D>() : FVector2D::ZeroVector;
	// The owner's preference (2026-11-12): the right stick looks inverted (push up to look down); the mouse does not.
	// bInvertPitch below still flips both.
	Stick.Y = -Stick.Y;
	// In menus the mouse moves the cursor, not the camera.
	// F2: the look keeps its pace while the puff shot's aim slows the world (real seconds then).
	const ABirdSystem* LookBird = ABirdSystem::Get(this);
	const float LookDt = LookBird && LookBird->IsAimSlowActive() && GetWorld() ? FMath::Min((float)GetWorld()->DeltaRealTimeSeconds, 0.1f) : DeltaTime;
	FVector2D Look = (bMenu ? FVector2D::ZeroVector : Mouse * MouseSensitivity) + Stick * (StickLookRate * LookDt);
	if (bInvertPitch) Look.Y = -Look.Y;
	AntCamera->AddLookInput(Look);

	// O7: a cut ends at the size held when a pause or menu comes up (the ant does not tick while paused), and the button
	// counts again only once let go.
	AAntPawn* CutAnt = GetAnt();
	TickCutTestBegin(this, CutAnt);
	if (bMenu && CutAnt && CutAnt->IsCutting() && (!Director.IsValid() || Director->CleanCut.bCutEndOnFocusLoss))
	{
		CutAnt->EndCutNow(IsPaused() ? TEXT("paused") : TEXT("a menu came up"));
		bCutNeedsRelease = true;
	}
	const TCHAR* CutUpWhy = nullptr;
	bool bCutPress = false;
	uint32 Held = 0;
	if (Input->GetActionValue(SprintAction).Get<bool>()) Held |= LeafButtons::Sprint;
	if (ReadCutButton(Input, bMenu, CutUpWhy, bCutPress)) Held |= LeafButtons::Cut;
	if (Input->GetActionValue(GripAction).Get<bool>()) Held |= LeafButtons::Grip;
	if (Input->GetActionValue(SendHomeAction).Get<bool>()) Held |= LeafButtons::SendHome;
	if (Input->GetActionValue(FollowAction).Get<bool>()) Held |= LeafButtons::Follow;
	if (Input->GetActionValue(CycleAction).Get<bool>()) Held |= LeafButtons::Cycle;
	if (Input->GetActionValue(PauseAction).Get<bool>()) Held |= LeafButtons::Pause;
	if (DropAction && Input->GetActionValue(DropAction).Get<bool>()) Held |= LeafButtons::Drop;
	if (CancelAction && Input->GetActionValue(CancelAction).Get<bool>()) Held |= LeafButtons::Cancel;
	// Debug: buttons held by Leaf.Hold.
	const bool bDebugCut = LeafDebug::HoldCut > 0.f && !(Held & LeafButtons::Cut);
	if (LeafDebug::HoldCut > 0.f) { Held |= LeafButtons::Cut; LeafDebug::HoldCut -= DeltaTime; }
	if (LeafDebug::HoldGrip > 0.f) { Held |= LeafButtons::Grip; LeafDebug::HoldGrip -= DeltaTime; }
	if (LeafDebug::HoldFollow > 0.f) { Held |= LeafButtons::Follow; LeafDebug::HoldFollow -= DeltaTime; }
	if (LeafDebug::HoldCycle > 0.f) { Held |= LeafButtons::Cycle; LeafDebug::HoldCycle -= DeltaTime; }
	if (bSwallowClick)
	{
		if (IsInputKeyDown(EKeys::LeftMouseButton))
		{
			if (Held & LeafButtons::Cut) CutUpWhy = TEXT("a menu click, still held");
			Held &= ~LeafButtons::Cut;
		}
		else bSwallowClick = false;
	}
	// After a menu choice with cut or grip (say Resume), those buttons count again only once released, so the ant does
	// not start a cut or a grip the moment the game continues.
	if (bSwallowConfirm)
	{
		if (Held & (LeafButtons::Cut | LeafButtons::Grip))
		{
			if (Held & LeafButtons::Cut) CutUpWhy = TEXT("a menu choice, still held");
			Held &= ~(LeafButtons::Cut | LeafButtons::Grip);
		}
		else bSwallowConfirm = false;
	}
	ButtonsPressed = Held & ~ButtonsHeld;
	ButtonsHeld = Held;
	// Game Off N2: the cut button beside a puffball bursts it (taken at the bird's next fixed step); that press cuts
	// nothing, and the held button starts no cut until it is let go.
	if (!bMenu && (ButtonsPressed & LeafButtons::Cut))
	{
		ABirdSystem* Bird = ABirdSystem::Get(this);
		// N2b: with the puff shot the press picks the puffball up instead (an ant with no piece; one pod at a time).
		if (Bird && (Bird->IsPuffShotOn() ? Bird->RequestPick(GetAnt()) : Bird->RequestBurst(GetAnt())))
		{
			bSwallowPuffballCut = true;
			ButtonsPressed &= ~LeafButtons::Cut;
		}
	}
	if (bSwallowPuffballCut)
	{
		if (Held & LeafButtons::Cut)
		{
			CutUpWhy = TEXT("it burst a puffball (held until let go)");
			Held &= ~LeafButtons::Cut;
		}
		else bSwallowPuffballCut = false;
	}
	// N2b, the puff shot: an ant holding a pod cuts nothing; the cut button aims while held and fires on release, along
	// the camera's view (tilted up by PuffAimLift). A menu or pause, or the pod gone (dropped, sent home), ends the aim
	// without a shot.
	{
		ABirdSystem* PuffBird = ABirdSystem::Get(this);
		AAntPawn* PodAnt = GetAnt();
		const bool bHasPod = PuffBird && PuffBird->IsPuffShotOn() && PuffBird->HasPod(PodAnt) && !PuffBird->IsPodFlying();
		const bool bCutDown = (Held & LeafButtons::Cut) != 0;
		const bool bCancelOn = PuffBird && PuffBird->Tuning.bPuffAimCancel;
		if (bPodAiming && (bMenu || !bHasPod))
		{
			bPodAiming = false;
			if (PuffBird)
			{
				PuffBird->SetAiming(PodAnt, false, bMenu ? TEXT("a menu or pause") : TEXT("no pod in hand"));
				// A paused world does not tick the ease: back to full speed now.
				if (bMenu) PuffBird->EndAimSlowNow(TEXT("a menu or pause"));
			}
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: aim cancelled (%s)"), bMenu ? TEXT("a menu or pause") : TEXT("no pod in hand"));
		}
		else if (bPodAiming && bCancelOn && (ButtonsPressed & LeafButtons::Cancel))
		{
			// F2: {Cancel} keeps the pod; the cut button, still held, aims again only after it is let go and pressed.
			bPodAiming = false;
			PuffBird->CancelAim(PodAnt, bUsingGamepad ? TEXT("the pad's B") : TEXT("right mouse"));
			ButtonsPressed &= ~(LeafButtons::Cancel | LeafButtons::Drop);
		}
		else if (bPodAiming && !bCutDown)
		{
			bPodAiming = false;
			const FVector Fwd = PlayerCameraManager ? PlayerCameraManager->GetCameraRotation().Vector() : AntCamera->GetViewForward();
			PuffBird->RequestFire(PodAnt, PuffBird->AimDirFor(Fwd));
			PuffBird->SetAiming(PodAnt, false, TEXT("fired"));
		}
		else if (!bPodAiming && bHasPod && !bMenu && (ButtonsPressed & LeafButtons::Cut))
		{
			bPodAiming = true;
			PuffBird->SetAiming(PodAnt, true);
		}
		// F2: while aiming, the pad's B is {Cancel}, not the drop (G drops nothing either).
		if (bPodAiming && bCancelOn) ButtonsPressed &= ~LeafButtons::Drop;
		if (bHasPod && !bMenu)
		{
			if (bCutDown) CutUpWhy = TEXT("it holds a puffball (the cut button aims)");
			Held &= ~LeafButtons::Cut;
			ButtonsPressed &= ~LeafButtons::Cut;
		}
	}

	int32 Nav = 0;
	if (bMenu)
	{
		// Menus: the stick or W/S moves the selection; the ant stands still.
		Nav = Move.Y > 0.5 ? -1 : (Move.Y < -0.5 ? 1 : 0);
		const int32 NavX = Move.X > 0.5 ? 1 : (Move.X < -0.5 ? -1 : 0);
		if (IsPaused() && PausePage == CreditsPage)
		{
			ScrollCredits(Move);
		}
		else if (IsPaused() && PausePage == ControlsPage)
		{
			// Nothing to choose: Back is the only button.
		}
		else if (IsPaused())
		{
			const int32 Rows = PausePage == 0 ? NumPauseRows : NumOptionRows;
			if (Nav != 0 && Nav != SpareInt)
			{
				PauseRow = (PauseRow + Nav + Rows) % Rows;
				LeafSound::Play(this, TEXT("ui_move"), 0.5f);
			}
			if (PausePage == 1 && NavX != 0 && NavX != PrevNavX && PauseRow < NumOptionRows - 1) ChangeOption(PauseRow, NavX);
		}
		else if (Nav != 0 && Nav != SpareInt && Director.IsValid())
		{
			Director->MenuNavigate(Nav);
		}
		SpareInt = Nav;
		PrevNavX = NavX;
		Move = FVector2D::ZeroVector;
		Held &= ~(LeafButtons::Sprint | LeafButtons::Follow | LeafButtons::Grip);
	}
	UpdateMenuCursor(bMenu, Mouse, Nav);
	if (bMenu && bCursorShown && WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		// The click picks what is under the cursor; it must not also count as the confirm button.
		ButtonsPressed &= ~LeafButtons::Cut;
		bSwallowClick = true;
		HandleMenuClick();
	}
	if (AAntPawn* Ant = GetAnt())
	{
		if (UAntMovementComponent* M = Ant->GetAntMovement())
		{
			M->SetMoveInput(Move, AntCamera->GetViewForward(), AntCamera->GetViewUp(), AntCamera->GetActorLocation());
			M->SetPlayerLooking(!bMenu && !Look.IsNearlyZero(0.01));
			M->SetSprintInput((Held & LeafButtons::Sprint) != 0);
		}
		// O7: the cut button's press and release in the log, with the reason a press or a hold does not count.
		const bool bCutNow = !bMenu && (Held & LeafButtons::Cut) != 0;
		if (bMenu && (Held & LeafButtons::Cut)) CutUpWhy = TEXT("a menu or pause is up");
		if (bCutNow && !bCutOut)
		{
			UE_LOG(LogLeafline, Log, TEXT("Cut button: down (%s; leaf in reach %d, state %s%s)"), bCutPress ? TEXT("pressed") : bDebugCut ? TEXT("pressed (Leaf.Hold)") : TEXT("held, counting again"),
				Ant->GetLeafInReach(), Ant->GetAntMovement() ? *UEnum::GetValueAsString(Ant->GetAntMovement()->GetState()) : TEXT("?"),
				Ant->IsCarrying() ? TEXT(", carrying") : TEXT(""));
		}
		else if (!bCutNow && bCutOut)
		{
			UE_LOG(LogLeafline, Log, TEXT("Cut button: up (%s)"), CutUpWhy ? CutUpWhy : TEXT("let go"));
		}
		else if (!bCutNow && bCutPress && !bMenu)
		{
			UE_LOG(LogLeafline, Log, TEXT("Cut press refused: %s"), CutUpWhy ? CutUpWhy : TEXT("pressed and let go before it counted"));
		}
		bCutOut = bCutNow;
		Ant->SetActionInput(bCutNow, (Held & LeafButtons::Follow) != 0, (Held & LeafButtons::Grip) != 0, CutUpWhy);
		// Shift to any ant: a scout walking home by itself goes on until the player moves it, grips, drops or cuts.
		if (!bMenu && Director.IsValid())
		{
			Director->UpdateWatchedInput(Ant, Move, (ButtonsPressed & LeafButtons::Grip) != 0, (ButtonsPressed & LeafButtons::Drop) != 0,
				(ButtonsPressed & LeafButtons::Cut) != 0);
		}
	}
	if (bInputVizKey && WasInputKeyJustPressed(EKeys::F3))
	{
		LeafDebug::bInputViz = !LeafDebug::bInputViz;
		UE_LOG(LogLeafline, Log, TEXT("Input view %s (F3)"), LeafDebug::bInputViz ? TEXT("on") : TEXT("off"));
	}
	UpdateWindMapButton(ButtonsPressed);
	if (ButtonsPressed) HandleButtons(ButtonsPressed);
	TickCutTestEnd(this);
}

bool ALeaflinePlayerController::ReadCutButton(UEnhancedPlayerInput* Input, bool bMenu, const TCHAR*& OutUpWhy, bool& bOutPress)
{
	const ADayDirector* D = Director.Get();
	const bool bPoll = !D || D->CleanCut.bCutPollButtons;
	const bool bFocusRule = !D || D->CleanCut.bCutEndOnFocusLoss;
	const bool bEngine = Input->GetActionValue(CutAction).Get<bool>();
	const bool bEngineWas = bCutEnginePrev;
	// A press seen this frame even if the button was let go in the same frame (a short tap, or one inside a hitch): it
	// counts for this frame, so the tap still reaches the ant as a press.
	bool bTap = false;
	for (int32 i = 0; i < 3; ++i) bTap |= WasInputKeyJustPressed(CutKeyAt(i));
	bOutPress = (bEngine && !bCutEnginePrev) || bTap;
	bCutEnginePrev = bEngine;
	const bool bCut = bEngine || bTap;
	if (!bEngine) bCutStuck = false;
	// Focus: without it (alt-tab) the button does not count, a cut in progress ends at the size held, and after focus
	// comes back the button counts only once let go.
	const bool bTestNoFocus = LeafDebug::CutTestNoFocusFrames > 0;
	if (bTestNoFocus) --LeafDebug::CutTestNoFocusFrames;
	const bool bFocus = (FApp::HasFocus() || LeafDebug::bCutTestActive) && !bTestNoFocus;
	if (bFocusRule && !bFocus)
	{
		// The device's button only (Leaf.Hold is not the device); the engine drops held keys as focus goes.
		if (bCut || bEngineWas) OutUpWhy = TEXT("the window lost focus");
		if (bCutOut && (bCut || bEngineWas)) bCutNeedsRelease = true;
		return false;
	}
	if (bCutNeedsRelease)
	{
		if (!bCut)
		{
			bCutNeedsRelease = false;
		}
		else
		{
			OutUpWhy = TEXT("held through a focus change or a pause: let go first");
			return false;
		}
	}
	// The device itself, every frame: the engine holding a button the device has up is a release it missed. Not on a
	// press frame (a tap inside one frame is already up again), not in menus.
	if (bPoll && !bMenu && bEngine && !bTap && PollCutDevice(this) == 0)
	{
		if (!bCutStuck)
		{
			bCutStuck = true;
			UE_LOG(LogLeafline, Warning, TEXT("Cut button: the device has it up but the engine still held it (a missed release); released"));
			for (int32 i = 0; i < 2; ++i)
			{
				if (IsInputKeyDown(CutKeyAt(i))) SendKey(this, CutKeyAt(i), IE_Released);
			}
		}
		OutUpWhy = TEXT("the button is up on the device (the engine missed the release)");
		return false;
	}
	return bCut;
}

bool ALeaflinePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Prompts follow the device in use: a pad button or a clear stick or trigger push switches to pad icons; a key, a
	// mouse button or a real mouse movement switches back.
	const FKey& Key = Params.Key;
	// The wheel arrives as a press and release per notch; count them for the credits page's scroll.
	if (Params.Event == IE_Pressed && (Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown) && IsPaused() && PausePage == CreditsPage)
	{
		CreditsWheel += Key == EKeys::MouseScrollDown ? 1 : -1;
	}
	if (Key.IsGamepadKey())
	{
		if (Params.Event == IE_Pressed || (Key.IsAnalog() && FMath::Abs(Params.AmountDepressed) > 0.35f)) bUsingGamepad = true;
	}
	else if (Key == EKeys::MouseX || Key == EKeys::MouseY)
	{
		if (FMath::Abs(Params.AmountDepressed) > 3.f) bUsingGamepad = false;
	}
	else if (Params.Event == IE_Pressed && !Params.bIsTouchEvent)
	{
		bUsingGamepad = false;
	}
	return Super::InputKey(Params);
}

void ALeaflinePlayerController::UpdateWindMapButton(uint32 Pressed)
{
	if (!Director.IsValid()) Director = ADayDirector::Get(this);
	ADayDirector* D = Director.Get();
	const bool bPlay = D && !IsPaused() && !D->IsMenuPhase() && !D->IsHarvest();
	if (!bPlay)
	{
		CycleDownAt = -1.0;
		ShowWindMap(false);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Pressed & LeafButtons::Cycle) CycleDownAt = Now;
	if (CycleDownAt < 0.0) return;
	if (ButtonsHeld & LeafButtons::Cycle)
	{
		if (!bWindMapShown && Now - CycleDownAt >= WindMapHoldSeconds) ShowWindMap(true);
		return;
	}
	// Let go: a short tap switches workers; after a hold it only hides the map.
	if (!bWindMapShown) D->CycleWorker();
	ShowWindMap(false);
	CycleDownAt = -1.0;
}

void ALeaflinePlayerController::ShowWindMap(bool bShow)
{
	if (bShow == bWindMapShown) return;
	bWindMapShown = bShow;
	if (AExposureOverlay* Overlay = AExposureOverlay::Get(GetWorld())) Overlay->SetShown(bShow);
	UE_LOG(LogLeafline, Log, TEXT("Wind map %s"), bShow ? TEXT("shown (Tab held)") : TEXT("hidden"));
}

void ALeaflinePlayerController::UpdateMenuCursor(bool bMenu, const FVector2D& MouseDelta, int32 Nav)
{
	if (!bMenu || Nav != 0) bMenuCursor = false;
	else if (MouseDelta.SizeSquared() > 1.0) bMenuCursor = true;

	const bool bWant = bMenu && bMenuCursor && !(AntCamera && AntCamera->IsCinematic());
	if (bWant != bCursorShown)
	{
		bCursorShown = bWant;
		bShowMouseCursor = bWant;
		if (bWant)
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			SetInputMode(Mode);
		}
		else
		{
			SetInputMode(FInputModeGameOnly());
		}
		LastCursor = FVector2D(-1.0, -1.0);
	}
	HoverItem = INDEX_NONE;
	float X = 0.f, Y = 0.f;
	if (!bCursorShown || !GetMousePosition(X, Y)) return;
	const FVector2D Cursor(X, Y);
	const ALeaflineHUD* Hud = Cast<ALeaflineHUD>(GetHUD());
	HoverItem = Hud ? Hud->MenuItemAt(Cursor) : INDEX_NONE;
	// Only a moving cursor takes the selection, so a resting mouse does not fight W/S.
	if (Cursor != LastCursor && IsPaused())
	{
		if (PausePage == 0)
		{
			if (HoverItem == ALeaflineHUD::MenuResume) PauseRow = PauseRowResume;
			else if (HoverItem == ALeaflineHUD::MenuControls) PauseRow = PauseRowControls;
			else if (HoverItem == ALeaflineHUD::MenuOptions) PauseRow = PauseRowOptions;
			else if (HoverItem == ALeaflineHUD::MenuCredits) PauseRow = PauseRowCredits;
			else if (HoverItem == ALeaflineHUD::MenuQuit) PauseRow = PauseRowQuit;
		}
		else if (HoverItem >= ALeaflineHUD::MenuOptRow && HoverItem < ALeaflineHUD::MenuOptRow + NumOptionRows)
		{
			PauseRow = HoverItem - ALeaflineHUD::MenuOptRow;
		}
	}
	else if (Cursor != LastCursor && HoverItem >= 0 && HoverItem <= LeaflineUpgrades::Count && Director.IsValid())
	{
		Director->SetNestSelection(HoverItem);
	}
	LastCursor = Cursor;
}

void ALeaflinePlayerController::HandleMenuClick()
{
	if (IsPaused())
	{
		if (HoverItem == ALeaflineHUD::MenuResume) SetPause(false);
		else if (HoverItem == ALeaflineHUD::MenuQuit) ConsoleCommand(TEXT("quit"));
		else if (HoverItem == ALeaflineHUD::MenuOptions)
		{
			PausePage = 1;
			PauseRow = 0;
		}
		else if (HoverItem == ALeaflineHUD::MenuCredits) OpenCredits();
		else if (HoverItem == ALeaflineHUD::MenuControls) OpenControls();
		else if (HoverItem == ALeaflineHUD::MenuPageBack) CloseSubPage();
		else if (HoverItem >= ALeaflineHUD::MenuOptMinus && HoverItem < ALeaflineHUD::MenuOptMinus + NumOptionRows) ChangeOption(HoverItem - ALeaflineHUD::MenuOptMinus, -1);
		else if (HoverItem >= ALeaflineHUD::MenuOptPlus && HoverItem < ALeaflineHUD::MenuOptPlus + NumOptionRows) ChangeOption(HoverItem - ALeaflineHUD::MenuOptPlus, 1);
		else if (HoverItem >= ALeaflineHUD::MenuOptRow && HoverItem < ALeaflineHUD::MenuOptRow + NumOptionRows)
		{
			PauseRow = HoverItem - ALeaflineHUD::MenuOptRow;
			ActivatePauseRow();
		}
		return;
	}
	ADayDirector* D = Director.Get();
	if (!D || !D->IsMenuPhase()) return;
	if (D->GetPhase() == EDayPhase::Title && HoverItem == ALeaflineHUD::MenuCredits)
	{
		LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
		OpenCredits();
		return;
	}
	if (D->GetPhase() == EDayPhase::Nest)
	{
		// Only a click on a row buys or starts; a stray click beside the list does nothing.
		if (HoverItem >= 0 && HoverItem <= LeaflineUpgrades::Count)
		{
			D->SetNestSelection(HoverItem);
			D->MenuConfirm();
		}
		return;
	}
	D->MenuConfirm(); // title, recap and end card: a click anywhere continues
}

void ALeaflinePlayerController::DebugShowPauseMenu(int32 Page, int32 Row)
{
	if (Page == CreditsPage)
	{
		OpenCredits(float(Row));
		return;
	}
	if (Page == ControlsPage)
	{
		if (!IsPaused()) SetPause(true);
		OpenControls();
		return;
	}
	if (!IsPaused()) SetPause(true);
	PausePage = FMath::Clamp(Page, 0, 1);
	PauseRow = FMath::Clamp(Row, 0, (PausePage == 0 ? NumPauseRows : NumOptionRows) - 1);
}

void ALeaflinePlayerController::OpenCredits(float Scroll)
{
	if (!Director.IsValid()) Director = ADayDirector::Get(this);
	// Opened again while showing (Leaf.PauseMenu 2 with another scroll): keep where Back goes.
	const bool bFromTitle = IsPaused() ? (PausePage == CreditsPage && bCreditsFromTitle)
		: (Director.IsValid() && Director->GetPhase() == EDayPhase::Title);
	if (!IsPaused() && !SetPause(true)) return;
	bCreditsFromTitle = bFromTitle;
	PausePage = CreditsPage;
	PauseRow = 0;
	CreditsWheel = 0;
	LeafCredits::Reload(); // so edits to credits.txt show without a restart
	if (ALeaflineHUD* Hud = Cast<ALeaflineHUD>(GetHUD())) Hud->ResetCreditsScroll(Scroll);
	UE_LOG(LogLeafline, Log, TEXT("Credits opened from the %s"), bFromTitle ? TEXT("title screen") : TEXT("pause menu"));
}

void ALeaflinePlayerController::CloseCredits()
{
	PausePage = 0;
	if (bCreditsFromTitle)
	{
		bCreditsFromTitle = false;
		PauseRow = 0;
		SetPause(false);
		UE_LOG(LogLeafline, Log, TEXT("Credits closed: back to the title screen"));
		return;
	}
	PauseRow = PauseRowCredits;
	UE_LOG(LogLeafline, Log, TEXT("Credits closed: back to the pause menu"));
}

void ALeaflinePlayerController::OpenControls()
{
	PausePage = ControlsPage;
	PauseRow = 0;
	UE_LOG(LogLeafline, Log, TEXT("Controls page opened (%s prompts)"), bUsingGamepad ? TEXT("pad") : TEXT("keyboard and mouse"));
}

void ALeaflinePlayerController::CloseSubPage()
{
	if (PausePage == CreditsPage)
	{
		CloseCredits();
		return;
	}
	const bool bControls = PausePage == ControlsPage;
	PausePage = 0;
	PauseRow = bControls ? PauseRowControls : PauseRowOptions;
	if (bControls) UE_LOG(LogLeafline, Log, TEXT("Controls page closed: back to the pause menu"));
}

void ALeaflinePlayerController::ScrollCredits(const FVector2D& Move)
{
	ALeaflineHUD* Hud = Cast<ALeaflineHUD>(GetHUD());
	if (!Hud) return;
	// Up on the stick, W or the up arrow goes up the page, towards the start.
	float Dir = -float(Move.Y);
	if (IsInputKeyDown(EKeys::Down) || IsInputKeyDown(EKeys::Gamepad_DPad_Down)) Dir += 1.f;
	if (IsInputKeyDown(EKeys::Up) || IsInputKeyDown(EKeys::Gamepad_DPad_Up)) Dir -= 1.f;
	Dir = FMath::Clamp(Dir, -1.f, 1.f);
	constexpr float Speed = 600.f;    // design pixels per second at full tilt
	constexpr float WheelStep = 96.f; // design pixels per wheel notch: three rows
	const float Delta = Dir * Speed * FApp::GetDeltaTime() + CreditsWheel * WheelStep;
	CreditsWheel = 0;
	if (Delta != 0.f) Hud->ScrollCredits(Delta);
}

void ALeaflinePlayerController::ActivatePauseRow()
{
	LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
	bSwallowConfirm = true;
	if (PausePage == 0)
	{
		if (PauseRow == PauseRowResume) SetPause(false);
		else if (PauseRow == PauseRowControls) OpenControls();
		else if (PauseRow == PauseRowOptions)
		{
			PausePage = 1;
			PauseRow = 0;
		}
		else if (PauseRow == PauseRowCredits) OpenCredits();
		else ConsoleCommand(TEXT("quit"));
		return;
	}
	if (PausePage == CreditsPage || PausePage == ControlsPage || PauseRow >= NumOptionRows - 1)
	{
		CloseSubPage();
		return;
	}
	ChangeOption(PauseRow, 1);
}

namespace
{
	const TCHAR* OptionsSection = TEXT("Leafline.Options");
	int32 QualityLevel()
	{
		const UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		const int32 Q = S ? S->GetOverallScalabilityLevel() : 3;
		return Q < 0 ? 3 : FMath::Min(Q, 3); // custom or cinematic reads as Epic
	}
}

FString ALeaflinePlayerController::GetOptionValueText(int32 Row) const
{
	switch (Row)
	{
	case 0: return FString::Printf(TEXT("%.2f"), MouseSensitivity);
	case 1: return bInvertPitch ? TEXT("On") : TEXT("Off");
	case 2: return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(MasterVolume * 100.f));
	case 3:
	{
		static const TCHAR* Names[4] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
		return Names[QualityLevel()];
	}
	case 4: return EdgeWarnings <= 0.f ? FString(TEXT("Off")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(EdgeWarnings * 100.f));
	default: return FString();
	}
}

void ALeaflinePlayerController::ChangeOption(int32 Row, int32 Dir)
{
	switch (Row)
	{
	case 0:
		MouseSensitivity = FMath::Clamp(FMath::RoundToFloat((MouseSensitivity + 0.05f * Dir) / 0.05f) * 0.05f, 0.05f, 1.f);
		break;
	case 1:
		bInvertPitch = !bInvertPitch;
		break;
	case 2:
		MasterVolume = FMath::Clamp(FMath::RoundToFloat((MasterVolume + 0.1f * Dir) * 10.f) / 10.f, 0.f, 1.f);
		if (UWorld* World = GetWorld())
		{
			if (FAudioDeviceHandle Device = World->GetAudioDevice()) Device->SetTransientPrimaryVolume(MasterVolume);
		}
		break;
	case 3:
		if (UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			// Low turns off Lumen and most shadows, for weaker machines.
			S->SetOverallScalabilityLevel((QualityLevel() + Dir + 4) % 4);
			S->ApplySettings(false);
		}
		break;
	case 4:
		// Screen-edge warnings (P3, UI/EdgeVignette.*): off, 25 % ... 100 %.
		EdgeWarnings = FMath::Clamp(FMath::RoundToFloat((EdgeWarnings + 0.25f * Dir) * 4.f) / 4.f, 0.f, 1.f);
		break;
	default:
		return;
	}
	LeafSound::Play(this, TEXT("ui_move"), 0.5f);
	UE_LOG(LogLeafline, Log, TEXT("Options: row %d set to %s"), Row, *GetOptionValueText(Row));
	SaveOptions();
}

void ALeaflinePlayerController::LoadOptions()
{
	if (!GConfig) return;
	float F = 0.f;
	bool B = false;
	if (GConfig->GetFloat(OptionsSection, TEXT("MouseSensitivity"), F, GGameUserSettingsIni)) MouseSensitivity = FMath::Clamp(F, 0.05f, 1.f);
	if (GConfig->GetBool(OptionsSection, TEXT("InvertPitch"), B, GGameUserSettingsIni)) bInvertPitch = B;
	if (GConfig->GetFloat(OptionsSection, TEXT("Volume"), F, GGameUserSettingsIni)) MasterVolume = FMath::Clamp(F, 0.f, 1.f);
	if (GConfig->GetFloat(OptionsSection, TEXT("EdgeWarnings"), F, GGameUserSettingsIni)) EdgeWarnings = FMath::Clamp(F, 0.f, 1.f);
	if (UWorld* World = GetWorld())
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice()) Device->SetTransientPrimaryVolume(MasterVolume);
	}
}

void ALeaflinePlayerController::SaveOptions() const
{
	if (GConfig)
	{
		GConfig->SetFloat(OptionsSection, TEXT("MouseSensitivity"), MouseSensitivity, GGameUserSettingsIni);
		GConfig->SetBool(OptionsSection, TEXT("InvertPitch"), bInvertPitch, GGameUserSettingsIni);
		GConfig->SetFloat(OptionsSection, TEXT("Volume"), MasterVolume, GGameUserSettingsIni);
		GConfig->SetFloat(OptionsSection, TEXT("EdgeWarnings"), EdgeWarnings, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	if (UGameUserSettings* S = GEngine ? GEngine->GetGameUserSettings() : nullptr) S->SaveSettings();
}

void ALeaflinePlayerController::HandleButtons(uint32 Pressed)
{
	if (Pressed & LeafButtons::Pause)
	{
		SetPause(!IsPaused());
		PausePage = 0;
		PauseRow = 0;
		bCreditsFromTitle = false;
		return;
	}
	if (IsPaused())
	{
		if (Pressed & LeafButtons::SendHome)
		{
			if (PausePage == 0) ConsoleCommand(TEXT("quit"));
			else CloseSubPage();
		}
		else if (Pressed & (LeafButtons::Cut | LeafButtons::Grip))
		{
			ActivatePauseRow();
		}
		return;
	}
	if (!Director.IsValid()) Director = ADayDirector::Get(this);
	ADayDirector* D = Director.Get();
	if (!D) return;
	if (D->IsMenuPhase())
	{
		// Back does nothing else on the title screen: there it opens the credits.
		if (D->GetPhase() == EDayPhase::Title && (Pressed & LeafButtons::SendHome))
		{
			LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
			OpenCredits();
			return;
		}
		if (Pressed & (LeafButtons::Cut | LeafButtons::Grip)) D->MenuConfirm();
		if (Pressed & LeafButtons::SendHome) D->MenuBack();
		return;
	}
	if (D->IsHarvest())
	{
		// The harvest plays by itself: confirm skips it, cycle hops between the nest and the lines' patches.
		if (Pressed & (LeafButtons::Cut | LeafButtons::Grip)) D->SkipHarvest();
		if (Pressed & LeafButtons::Cycle) D->CycleHarvestView();
		return;
	}
	if (Pressed & LeafButtons::SendHome) D->SendHome(GetAnt());
	if (Pressed & LeafButtons::Drop)
	{
		// N2b: an ant holding a pod puts it down instead.
		if (ABirdSystem* Bird = ABirdSystem::Get(this))
		{
			if (!Bird->RequestDropPod(GetAnt())) Bird->DropPiece(GetAnt());
		}
	}
	// Cycle (Tab / LB) during play is UpdateWindMapButton's: a tap switches workers on release, a hold shows the wind map.
}
