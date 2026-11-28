// O3 (owner feedback, 28 Nov: "no idea where puffballs are supposed to be"): the puffball pointer. While the bird is out,
// a cream puffball icon at the screen edge points to the nearest whole puffball with its distance ("14 m"); when the
// puffball is on screen the icon sits on it. Switch: Leaf.Tune bird bPuffballPointer. Display only.
// DrawEdgePointer is the self-contained part (icon, world target, distance label, stack slot), so other pointers (the
// fly swarms') can share it and stack on the same edge.
#include "UI/LeaflineHUD.h"
#include "UI/PromptIcons.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/BirdSystem.h"
#include "World/DayDirector.h"
#include "Colony/NestActor.h"
#include "Tree/TreeActor.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	/** Cream like the puffball's map ring, brighter for the HUD. */
	const FLinearColor PuffPointerColor(0.95f, 0.88f, 0.68f, 1.f);
	/** Logged once per day and whenever the pointer's target or its on/off-screen state changes (display only). */
	int32 GPointerDay = -1;
	FVector GPointerTarget = FVector::ZeroVector;
	int32 GPointerOnScreen = -1;
}

namespace
{
	/** U1 round 2 (Codex's review): a dark disc behind a pointer's icon, so the cream icon stands out on pale bark. */
	void DrawBackingDisc(UCanvas* Canvas, float CX, float CY, float R, float Alpha)
	{
		if (!Canvas || Alpha <= 0.f) return;
		const int32 N = 24;
		for (int32 k = 0; k < N; ++k)
		{
			const float A0 = 2.f * PI * k / N, A1 = 2.f * PI * (k + 1) / N;
			FCanvasTriangleItem Tri(FVector2D(CX, CY), FVector2D(CX + R * FMath::Cos(A0), CY + R * FMath::Sin(A0)),
				FVector2D(CX + R * FMath::Cos(A1), CY + R * FMath::Sin(A1)), Canvas->DefaultTexture->GetResource());
			Tri.SetColor(FLinearColor(0.02f, 0.03f, 0.025f, 0.6f * Alpha));
			Tri.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tri);
		}
	}
}

bool ALeaflineHUD::DrawEdgePointer(const TCHAR* IconName, const FVector& Target, float DistanceCm, const FLinearColor& Color, int32 Slot, float Scale, bool* bOutOnScreen, bool bForceEdge)
{
	const APlayerController* PC = GetOwningPlayerController();
	if (!Canvas || !PC || !PC->PlayerCameraManager) return false;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FRotationMatrix RM(PC->PlayerCameraManager->GetCameraRotation());
	const FVector Fwd = RM.GetUnitAxis(EAxis::X), Right = RM.GetUnitAxis(EAxis::Y), Up = RM.GetUnitAxis(EAxis::Z);
	const FVector D = Target - Cam;
	const double LX = FVector::DotProduct(D, Fwd), LY = FVector::DotProduct(D, Right), LZ = FVector::DotProduct(D, Up);
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	// Kept clear of the panels: the day and wind panels at the top corners, the hints at the top centre, the prompt at the
	// bottom.
	const float ML = 70.f * Scale, MR = W - 70.f * Scale, MT = 240.f * Scale, MB = H - 120.f * Scale;
	const float Icon = 42.f * Scale;
	FVector2D P;
	bool bOn = false;
	if (LX > 10.0)
	{
		const FVector S = Canvas->Project(Target);
		P = FVector2D(S.X, S.Y);
		// bForceEdge: the target is in view but hidden (the nest behind the trunk): at the edge, in its direction.
		bOn = !bForceEdge && P.X >= ML && P.X <= MR && P.Y >= MT && P.Y <= MB;
	}
	// DistanceCm < 0 (the nest pointer): no distance, and on screen the icon sits on the target itself.
	const bool bNoLabel = DistanceCm < 0.f;
	const FString Label = DistanceCm < 150.f ? TEXT("1 m") : FString::Printf(TEXT("%d m"), FMath::RoundToInt(DistanceCm / 100.f));
	UFont* Font = GEngine->GetMediumFont();
	if (bOn)
	{
		// On the target: the icon just below it (the motes rise above it), the distance beside; fainter when near.
		const float A = bNoLabel ? Color.A : Color.A * FMath::Lerp(0.55f, 1.f, FMath::Clamp((DistanceCm - 150.f) / 300.f, 0.f, 1.f));
		const float CY = bNoLabel ? P.Y - 0.6f * Icon : P.Y + 0.9f * Icon + Slot * (Icon + 6.f * Scale);
		DrawBackingDisc(Canvas, P.X, CY, 0.62f * Icon, A);
		if (!DrawIcon(IconName, P.X, CY, Icon, FLinearColor(Color.R, Color.G, Color.B, A)))
		{
			DrawRect(FLinearColor(Color.R, Color.G, Color.B, A), P.X - 0.3f * Icon, CY - 0.3f * Icon, 0.6f * Icon, 0.6f * Icon);
		}
		if (!bNoLabel) DrawTextPanel(Label, P.X + Icon * 1.5f, CY - 0.5f * MeasureText(Label, Font, SecondaryText(Scale)).Y, FLinearColor(Color.R, Color.G, Color.B, A),
			SecondaryText(Scale), Scale, 0.75f * A);
	}
	else
	{
		// At the screen edge, in the target's direction (seen from the camera; behind it, the side it lies on).
		FVector2D Dir((float)LY, (float)-LZ);
		if (Dir.IsNearlyZero()) Dir = FVector2D(0.f, 1.f);
		Dir.Normalize();
		const FVector2D C(0.5f * (ML + MR), 0.5f * (MT + MB));
		const float HX = 0.5f * (MR - ML), HY = 0.5f * (MB - MT);
		const float K = FMath::Min(FMath::Abs(Dir.X) > 1e-4f ? HX / FMath::Abs(Dir.X) : 1e9f, FMath::Abs(Dir.Y) > 1e-4f ? HY / FMath::Abs(Dir.Y) : 1e9f);
		P = C + Dir * K;
		if (P.Y < 350.f * Scale && FMath::Abs(P.X - 0.5f * W) < 440.f * Scale) P.Y = 350.f * Scale;
		// Slots stack along the edge, toward the screen centre.
		const FVector2D Along = FMath::Abs(Dir.X) * HY > FMath::Abs(Dir.Y) * HX ? FVector2D(0.f, P.Y > C.Y ? -1.f : 1.f) : FVector2D(P.X > C.X ? -1.f : 1.f, 0.f);
		P += Along * (Slot * (Icon + 26.f * Scale));
		DrawBackingDisc(Canvas, P.X, P.Y, 0.62f * Icon, Color.A);
		if (!DrawIcon(IconName, P.X, P.Y, Icon, Color))
		{
			DrawRect(Color, P.X - 0.3f * Icon, P.Y - 0.3f * Icon, 0.6f * Icon, 0.6f * Icon);
		}
		// A small arrowhead outside the icon, pointing off screen.
		const FVector2D Tip = P + Dir * (0.95f * Icon), Side(-Dir.Y, Dir.X);
		const FVector2D B0 = Tip - Dir * (0.32f * Icon) + Side * (0.26f * Icon), B1 = Tip - Dir * (0.32f * Icon) - Side * (0.26f * Icon);
		FCanvasTriangleItem Tri(Tip, B0, B1, Canvas->DefaultTexture->GetResource());
		Tri.SetColor(Color);
		Tri.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tri);
		// The distance on the screen side of the icon.
		const FVector2D LP = P - Dir * (1.15f * Icon);
		if (!bNoLabel) DrawTextPanel(Label, LP.X, LP.Y - 0.5f * MeasureText(Label, Font, SecondaryText(Scale)).Y, Color, SecondaryText(Scale), Scale, 0.75f * Color.A);
	}
	if (bOutOnScreen) *bOutOnScreen = bOn;
	return true;
}

void ALeaflineHUD::DrawPuffballPointer(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	if (!Bird || !M || !D || D->GetPhase() != EDayPhase::Shift || !Bird->ShouldPointToPuffball()) return;
	FVector Top;
	float Dist = 0.f;
	if (!Bird->GetNearestWholePuffball(M->GetSurfacePosition(), Top, Dist)) return;
	bool bOn = false;
	if (!DrawEdgePointer(TEXT("Icon_Puffball"), Top, Dist, PuffPointerColor, 0, Scale, &bOn)) return;
	if (GPointerDay != D->GetDay() || !GPointerTarget.Equals(Top, 1.0) || GPointerOnScreen != (bOn ? 1 : 0))
	{
		GPointerDay = D->GetDay();
		GPointerTarget = Top;
		GPointerOnScreen = bOn ? 1 : 0;
		UE_LOG(LogLeafline, Log, TEXT("Puffball pointer: the puffball at %s, %.1f m away, %s"), *Top.ToCompactString(), Dist / 100.f,
			bOn ? TEXT("on screen (the icon on it)") : TEXT("off screen (the icon at the edge)"));
	}
}

namespace
{
	/** The nest pointer's colour: the pale dug soil of the mound's rim, brighter for the HUD. */
	const FLinearColor NestPointerColor(0.93f, 0.86f, 0.72f, 0.95f);
	/** Shown last frame (-1 not drawn, 0 at the edge, 1 on the nest), when the nest came on screen (real seconds). */
	int32 GNestPointerState = -1;
	float GNestOnScreenSince = -1.f;
	/** Whether the wood hides the entrance from the camera, re-read every 0.1 s (real seconds of the last read). */
	bool GNestHidden = false;
	float GNestHiddenAt = -1.f;
}

void ALeaflineHUD::DrawNestPointer(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	const ANestActor* Nest = D ? D->GetNest() : nullptr;
	int32 State = -1;
	float Alpha = 1.f;
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	FVector Target = FVector::ZeroVector;
	float Dist = 0.f;
	bool bShow = M && Nest && D->Tuning.bNestPointer && D->GetPhase() == EDayPhase::Shift && !D->IsHarvest();
	// Only on the way home: a leaf piece carried, or walking home after a fall. Never an empty ant going out.
	const int32 Worker = Ant ? Ant->GetWorkerIndex() : INDEX_NONE;
	const bool bBlownOff = M && (M->GetState() == EAntState::WalkingHome
		|| (Worker >= 0 && Worker < D->NumWorkers() && D->GetWorkerState(Worker) == EWorkerState::BlownOff));
	bShow = bShow && (Ant->IsCarrying() || bBlownOff);
	if (bShow)
	{
		Target = Nest->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector P = M->GetSurfacePosition();
		Dist = (float)FVector::Dist(P, Target);
		// On the ground (no branch) or a root counts whatever the distance; otherwise within range.
		bool bLow = M->GetCurrentBranch() == INDEX_NONE;
		if (!bLow)
		{
			const ATreeActor* Tree = ATreeActor::Get(this);
			const TArray<FTreeBranch>* Br = Tree ? &Tree->GetSkeleton().Branches : nullptr;
			bLow = Br && Br->IsValidIndex(M->GetCurrentBranch()) && (*Br)[M->GetCurrentBranch()].Level < 0;
		}
		bShow = bLow || Dist <= FMath::Max(D->Tuning.NestPointerRange, 0.f);
	}
	if (bShow)
	{
		// With the nest on screen last frame: full for NestPointerOnScreenSeconds, then fading out.
		if (GNestPointerState == 1 && GNestOnScreenSince >= 0.f)
		{
			const float T = Now - GNestOnScreenSince - FMath::Max(D->Tuning.NestPointerOnScreenSeconds, 0.f);
			Alpha = T <= 0.f ? 1.f : 1.f - FMath::Clamp(T / FMath::Max(D->Tuning.NestPointerFadeSeconds, 0.01f), 0.f, 1.f);
		}
		// Hidden behind the trunk or a root: the entrance is in view but not seen, so the icon stays at the edge (the tree's
		// own field, sampled every 50 cm from the camera to the entrance; the camera's own end is skipped).
		const APlayerController* PC = GetOwningPlayerController();
		const ATreeActor* FieldTree = ATreeActor::Get(this);
		if (PC && PC->PlayerCameraManager && FieldTree && (Now - GNestHiddenAt > 0.1f || Now < GNestHiddenAt))
		{
			GNestHiddenAt = Now;
			GNestHidden = false;
			const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
			const FVector To = Target + FVector(0.f, 0.f, 10.f);
			const double Len = FVector::Dist(Cam, To);
			const int32 Steps = FMath::Clamp(FMath::CeilToInt(Len / 50.0), 1, 200);
			for (int32 k = 1; k < Steps && !GNestHidden; ++k)
			{
				const double U = double(k) / Steps;
				if (U * Len < 60.0 || (1.0 - U) * Len < 60.0) continue;
				GNestHidden = FieldTree->GetField().TreeDistanceMT(FMath::Lerp(Cam, To, U)) < -2.0;
			}
		}
		bool bOn = false;
		FLinearColor C = NestPointerColor;
		C.A *= GNestHidden ? 1.f : Alpha;
		if (DrawEdgePointer(TEXT("Icon_Nest"), Target, -1.f, C, 2, Scale, &bOn, GNestHidden)) State = bOn ? 1 : 0;
		if (State == 1 && GNestPointerState != 1) GNestOnScreenSince = Now;
	}
	if (State != GNestPointerState)
	{
		if (State != 1) GNestOnScreenSince = -1.f;
		UE_LOG(LogLeafline, Log, TEXT("Nest pointer: %s (%.1f m from the nest)"),
			State < 0 ? TEXT("off") : State == 1 ? TEXT("the nest on screen (the icon on the entrance, then fading)") : TEXT("at the screen edge"), Dist / 100.f);
		GNestPointerState = State;
	}
}
