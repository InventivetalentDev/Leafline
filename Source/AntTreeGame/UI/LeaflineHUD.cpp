#include "UI/LeaflineHUD.h"
#include "AntTreeGame.h" // LogLeafline (a non-unity compile of this file needs it)
#include "UI/PromptIcons.h"
#include "UI/Credits.h"
#include "UI/EdgeVignette.h"
#include "UI/FungusChamber.h"
#include "UI/KnotWords.h"
#include "UI/NestArt.h"
#include "Colony/NestActor.h"
#include "UI/HudTimeline.h"
#include "UI/HintQueue.h"
#include "Misc/App.h"
#include "CoreGlobals.h"
#include "Debug/LeafDebug.h"
#include "Engine/Texture2D.h"
#include "Game/LeaflinePlayerController.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/DayDirector.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/LeaflineGameInstance.h"
#include "World/WindSystem.h"
#include "World/ExposureBands.h"
#include "World/BirdSystem.h"
#include "World/FlySystem.h"
#include "Tree/TreeActor.h"
#include "Colony/TrailNetwork.h"
#include "Colony/LineSystem.h"
#include "Game/Upgrades.h"
#include "CanvasItem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Ant/AntCamera.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	// All lengths are 1080p design pixels. Colours retain their existing gameplay meanings.
	struct FHUDStyle
	{
		float SecondaryHeight = 20.f; // 1.85% of screen height
		float PrimaryHeight = 30.f;   // 2.78% of screen height
		float NameHeight = 24.f;      // a nest row's upgrade name and its start-day row
		float DetailHeight = 18.f;    // a nest row's description
		float HeroHeight = 40.f;      // the recap's leaf hauled
		float MeterBlock = 128.f;     // DrawColonyMeter with its "new tree" labels, and the gap after it
		float MeterBlockShort = 96.f; // the same without them (one tree off)
		float Edge = 32.f;
		float Padding = 16.f;
		float Gap = 12.f;
		float Row = 32.f;
		float Bar = 10.f;
		float Stroke = 2.f;
		float CardWidth = 1120.f;
		float MenuRow = 64.f;
		FLinearColor Panel = FLinearColor(0.02f, 0.03f, 0.025f, 0.72f);
		FLinearColor Track = FLinearColor(0.f, 0.f, 0.f, 0.5f);
		FLinearColor Muted = FLinearColor(0.8f, 0.8f, 0.75f);
		FLinearColor Detail = FLinearColor(0.66f, 0.68f, 0.62f);      // descriptions and recap detail rows, under the main line
		FLinearColor Unaffordable = FLinearColor(0.66f, 0.68f, 0.62f, 0.5f);
		FLinearColor PipEmpty = FLinearColor(0.f, 0.f, 0.f, 0.45f);
		FLinearColor PipEdge = FLinearColor(0.8f, 0.8f, 0.75f, 0.35f);
		FLinearColor Leaf = FLinearColor(0.4f, 0.75f, 0.3f, 0.95f);
		FLinearColor Rich = FLinearColor(0.95f, 0.9f, 0.5f);
		FLinearColor Delivery = FLinearColor(0.7f, 0.98f, 0.5f);
		// ExposureOverlay converts these exact HUD hues to linear emissive. Keep the bands too.
		float ShelteredBelow = LeafExposure::ShelteredBelow; // World/ExposureBands.h, shared with the bird
		float PartlyBelow = LeafExposure::PartlyBelow;
		FLinearColor Sheltered = FLinearColor(0.6f, 0.95f, 0.5f);
		FLinearColor Partly = FLinearColor(1.f, 0.8f, 0.35f);
		FLinearColor Warning = FLinearColor(1.f, 0.72f, 0.2f);
		FLinearColor CutSafe = FLinearColor(0.45f, 0.9f, 0.4f);
		FLinearColor CutDanger = FLinearColor(0.95f, 0.25f, 0.2f);
		FLinearColor Home = FLinearColor(0.55f, 0.6f, 0.55f);
		FLinearColor Selection = FLinearColor(0.3f, 0.55f, 0.6f, 0.45f);
		// Text, accent, stamina and exposed/blown-off colours use the HUD's existing editable properties.
	};
	const FHUDStyle Style;

	/**
	 * The engine font rasterised at the size it is shown. Canvas text drawn with a TextScale is rasterised at the font's
	 * own size and stretched, which blurs it on large screens.
	 */
	FSlateFontInfo CrispFont(const UFont* Font, float TextScale)
	{
		FSlateFontInfo Info = Font->GetLegacySlateFontInfo();
		Info.Size = FMath::Max(1.f, FMath::RoundToFloat(Info.Size * TextScale));
		return Info;
	}

	FVector2D MeasureCrisp(const FString& Text, const UFont* Font, float TextScale)
	{
		if (!Font || !FSlateApplication::IsInitialized()) return FVector2D::ZeroVector;
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, CrispFont(Font, TextScale));
	}

	float ScaleForHeight(float Height)
	{
		UFont* Font = GEngine->GetMediumFont();
		const float Base = MeasureCrisp(TEXT("Ag"), Font, 1.f).Y;
		const float FontSize = FMath::Max(float(Font->GetLegacySlateFontInfo().Size), 1.f);
		return FMath::CeilToInt(Height * FontSize / FMath::Max(Base, 1.f)) / FontSize;
	}

	void DrawCrisp(UCanvas* Canvas, const FString& Text, const FLinearColor& Color, float X, float Y, const UFont* Font, float TextScale)
	{
		if (!Canvas || !Font) return;
		FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), CrispFont(Font, TextScale), Color);
		Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.5f * Color.A), FVector2D(1.f, 1.f));
		Canvas->DrawItem(Item);
	}
}

int32 ALeaflineHUD::MenuItemAt(const FVector2D& P) const
{
	for (const FMenuHit& H : MenuHits)
	{
		if (H.Box.IsInside(P)) return H.Id;
	}
	return INDEX_NONE;
}

bool ALeaflineHUD::IsHovered(int32 Id) const
{
	const APlayerController* PC = GetOwningPlayerController();
	float X = 0.f, Y = 0.f;
	return PC && PC->bShowMouseCursor && PC->GetMousePosition(X, Y) && MenuItemAt(FVector2D(X, Y)) == Id;
}

namespace
{
	/** -1 follows bShowBuildLine; 0 or 1 from Leaf.BuildLine overrides it. */
	int32 GBuildLineOverride = -1;

	/** Leaf.HudIcons: the icon versions of the wind panel and the carry read-out (off: the text HUD exactly as before). */
	bool GHudIcons = true;

	/** D, the hint queue (FDayTuning::bHintQueue): whether it was on last frame (a change resets it), and the route hints
	 *  due from the cut arc (amber once per save, tint twice; marked seen when shown) with the tint's queue id. */
	bool GQueueWasOn = false;
	bool GAmberDue = false;
	bool GTintDue = false;
	bool GTintMarked = false;
	FString GTintId;
	/** W1: the prize hint is due (the arc passed the mark with bHandCarry on; once per save, marked seen when shown). */
	bool GPrizeDue = false;
	const TCHAR* const PrizeHintText = TEXT("Past the mark the piece is a prize: worth double, but a gust will take it unless you carry it and grip.");
	/** R1's tint hint (the overseer's rewording for W1, 29 Nov: the red stretches are where a prize carrier grips). */
	const TCHAR* const TintHintText = TEXT("The red stretches of your trail are where you'll need to grip.");
	/** bPrizeCarryPrompts' Grip! line: a gust warning or gust is on (a change starts a new gust), the gusts counted, and
	 *  whether this gust's first showing and its first check of a laden controlled ant have been logged. Display only. */
	bool GGripGustOn = false;
	int32 GGripGust = 0;
	bool GGripShownLogged = false;
	bool GGripCheckLogged = false;
	/** W1: the prize's pale colour on the HUD (the rim on the piece in the world is the same cream). */
	const FLinearColor PrizePale(1.f, 0.95f, 0.78f, 1.f);
	/** W1: "x2" (or "x1.5") for the prize multiplier; "double" in words when it is 2. */
	FString PrizeTag(float Mul) { return FMath::IsNearlyEqual(Mul, FMath::RoundToFloat(Mul)) ? FString::Printf(TEXT("×%.0f"), Mul) : FString::Printf(TEXT("×%.1f"), Mul); }
	FString PrizeWorth(float Mul) { return FMath::IsNearlyEqual(Mul, 2.f) ? FString(TEXT("worth double")) : FString::Printf(TEXT("worth %s"), *PrizeTag(Mul)); }
	/** The large shift prompt drew last frame (the patch read-out stays out of its way). */
	bool GShiftBigDrawn = false;

	/** P3: the grip prompt for an empty ant while a gust pushes it: on above FWindTuning::EmptyPushPrompt (cm/s of drift),
	 *  off under half of it, so it does not flicker as the drift eases. */
	bool GEmptyPushPromptOn = false;
	bool EmptyPushPrompt(const AAntPawn* Ant, const AWindSystem* Wind, EAntState S)
	{
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		if (!M || !Wind || Ant->IsCarrying() || Ant->IsCutting() || S != EAntState::Walking)
		{
			GEmptyPushPromptOn = false;
			return false;
		}
		const float Drift = (float)M->GetWindPush().Size();
		const float On = FMath::Max(Wind->Tuning.EmptyPushPrompt, 1.f);
		GEmptyPushPromptOn = GEmptyPushPromptOn ? Drift > 0.5f * On : Drift > On;
		return GEmptyPushPromptOn;
	}

	/** O2: the flies' rows in the wind panel (AFlySystem::GetRows), word-wrapped at their commas to the panel's width.
	 *  The first line of each row carries the trail's colour swatch; no trail numbers (the owner, 28 Nov). */
	struct FFlyRowLine
	{
		FString Text;
		FLinearColor Color = FLinearColor::White;
		FLinearColor Swatch = FLinearColor::Transparent;
	};
	void BuildFlyRowLines(const AFlySystem* Flies, const ALineSystem* LS, const AAntPawn* Ant, TFunctionRef<float(const FString&)> Measure,
		float Width, TArray<FFlyRowLine>& Out)
	{
		Out.Reset();
		if (!Flies || !LS || !Ant) return;
		TArray<FFlyRow> Rows;
		Flies->GetRows(Ant, Rows);
		for (const FFlyRow& R : Rows)
		{
			TArray<FString> Parts;
			AFlySystem::GetRowText(R).ParseIntoArray(Parts, TEXT(", "));
			// O2b: a swarm on one of yesterday's trails: they are faint and have no colour, so a plain grey swatch.
			const FLinearColor Col = R.bOld ? FLinearColor(0.85f, 0.85f, 0.82f) : LS->GetLineColor(R.Number, 0.3f);
			const FLinearColor Sw = R.bOld ? FLinearColor(0.55f, 0.55f, 0.52f) : LS->GetLineColor(R.Number, 0.f);
			FString Line;
			bool bFirst = true;
			for (const FString& Part : Parts)
			{
				const FString Try = Line.IsEmpty() ? Part : Line + TEXT(", ") + Part;
				if (!Line.IsEmpty() && Measure(Try + TEXT(",")) > Width)
				{
					Out.Add({ Line + TEXT(","), Col, bFirst ? Sw : FLinearColor::Transparent });
					bFirst = false;
					Line = Part;
				}
				else Line = Try;
			}
			if (!Line.IsEmpty()) Out.Add({ Line, Col, bFirst ? Sw : FLinearColor::Transparent });
		}
	}

	/** O2: the player's own laden ant has a swarm ahead on its way home (AFlySystem::GetOwnAntSecondsToSwarm). Display
	 *  only; logged once each time it comes on. Empty when none. */
	bool GOwnFliesPromptOn = false;
	FString OwnFliesPrompt(const UObject* Context, const AAntPawn* Ant, const ADayDirector* D)
	{
		const AFlySystem* Flies = D && D->GetPhase() == EDayPhase::Shift ? AFlySystem::Get(Context) : nullptr;
		const float T = Flies ? Flies->GetOwnAntSecondsToSwarm(Ant) : -1.f;
		if (T < 0.f)
		{
			GOwnFliesPromptOn = false;
			return FString();
		}
		if (!GOwnFliesPromptOn)
		{
			GOwnFliesPromptOn = true;
			UE_LOG(LogLeafline, Log, TEXT("Prompt: flies ahead on the trail of worker %d (yours), %.1f s ahead%s"), Ant->GetWorkerIndex(), T,
				Flies->AreSwarmsDown() ? TEXT(", down in the gust") : TEXT(""));
		}
		return Flies->AreSwarmsDown() ? TEXT("Flies ahead on this trail, down in the gust.   Walk past them now")
			: TEXT("Flies ahead on this trail.   Walk at them and they scatter");
	}

	FAutoConsoleCommand CmdHudIcons(
		TEXT("Leaf.HudIcons"),
		TEXT("Leaf.HudIcons [0|1]: animated icons in the wind panel and the carry read-out (1, default) or the text HUD as before (0); no argument toggles."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			GHudIcons = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !GHudIcons;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.HudIcons %d"), GHudIcons ? 1 : 0);
		}));

	FAutoConsoleCommand CmdBuildLine(
		TEXT("Leaf.BuildLine"),
		TEXT("Leaf.BuildLine [0|1]: show or hide the faint build and position line in the bottom-left corner; no argument toggles."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			GBuildLineOverride = Args.Num() > 0 ? (FCString::Atoi(*Args[0]) != 0 ? 1 : 0) : (GBuildLineOverride == 0 ? 1 : 0);
		}));

	/** Content/Leafline/UIRaw/buildinfo.txt, written by Tools/write_buildinfo.sh before packaging (commit and time). */
	const FString& BuildInfo()
	{
		static FString Info;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			FString Text;
			const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/UIRaw/buildinfo.txt"));
			if (FFileHelper::LoadFileToString(Text, *Path)) Info = Text.TrimStartAndEnd();
			if (Info.IsEmpty()) Info = TEXT("dev build");
		}
		return Info;
	}
}

void ALeaflineHUD::DrawBuildLine(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	const bool bShow = GBuildLineOverride >= 0 ? GBuildLineOverride == 1 : bShowBuildLine;
	if (!bShow || !Canvas) return;
	FString Line = BuildInfo();
	if (D) Line += FString::Printf(TEXT("  |  %s, seed %d, day %d"), *D->GetTreeName(), D->GetSeed(), D->GetDay());
	const ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	const AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
	if (Ant && Ant->GetAntMovement() && Cam)
	{
		const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
		const FVector F = Cam->GetRefForward();
		const float Heading = FMath::RadiansToDegrees(FMath::Atan2(F.Y, F.X));
		Line += FString::Printf(TEXT("  |  Leaf.Goto %.0f %.0f %.0f %.0f %.0f"), P.X, P.Y, P.Z, Heading, Cam->GetPitch());
	}
	UFont* Font = GEngine->GetSmallFont();
	DrawCrisp(Canvas, Line, FLinearColor(1.f, 1.f, 1.f, 0.4f), 12.f * Scale, Canvas->ClipY - 26.f * Scale, Font, SecondaryText(Scale) * 0.75f);
}

namespace
{
	/** U1 round 2: the bottom prompt line's text this frame and last frame (the wind panel draws before the prompt). */
	FString GPromptThisFrame, GPromptLastFrame;
	/** U1 round 2: panel icons are never drawn under 24 screen px (FDayTuning::bLeanPanels). */
	float PanelIconSize(float DesignPx, float Scale, bool bFloor) { return bFloor ? FMath::Max(DesignPx * Scale, 24.f) : DesignPx * Scale; }

	/** F7 (FDayTuning::bPromptSizeMatch): the bottom prompts' text scale. Off: OldHeight (the hero size for the large
	 *  prompts, the panel line size for the rest); on: PromptHeight for all, urgent ones UrgentPromptScale times that. */
	float PromptTextScale(const ADayDirector* D, float OldHeight, float Scale, bool bUrgent = false)
	{
		if (!D || !D->Tuning.bPromptSizeMatch) return ScaleForHeight(OldHeight * Scale);
		return ScaleForHeight(D->Tuning.PromptHeight * (bUrgent ? D->Tuning.UrgentPromptScale : 1.f) * Scale);
	}

	/** F7 shots (Leaf.PromptShot): 0 off, 1 the usual prompt line, 2 the large prompt, 3 the urgent "Grip!" hint, with this
	 *  text in place of the real one; the size and place come from the same draw calls as the real prompts. */
	int32 GPromptShotKind = 0;
	FString GPromptShotText;
	FAutoConsoleCommand CmdPromptShot(
		TEXT("Leaf.PromptShot"),
		TEXT("Leaf.PromptShot <off|line|big|grip> [text]: for screenshots, draw this text as the usual prompt line, the large prompt or the urgent Grip! hint (tokens like {Cycle} allowed; off: the real prompts)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString K = Args.Num() > 0 ? Args[0] : TEXT("off");
			GPromptShotKind = K == TEXT("line") ? 1 : K == TEXT("big") ? 2 : K == TEXT("grip") ? 3 : 0;
			GPromptShotText = FString::Join(TArray<FString>(Args.GetData() + FMath::Min(1, Args.Num()), FMath::Max(Args.Num() - 1, 0)), TEXT(" "));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PromptShot %s: %s"), *K, *GPromptShotText);
		}));
}

void ALeaflineHUD::DrawHUD()
{
	MenuHits.Reset();
	LeafHudLog::BeginFrame();
	GPromptLastFrame = GPromptThisFrame;
	GPromptThisFrame.Reset();
	if (bHideAll || !Canvas) return;
	Super::DrawHUD();

	const float Scale = Canvas->ClipY / 1080.f;
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	const AAntPawn* Ant = Cast<AAntPawn>(GetOwningPawn());
	const ADayDirector* D = ADayDirector::Get(this);
	DrawBuildLine(Ant, D, Scale);

	if (GetOwningPlayerController() && GetOwningPlayerController()->IsPaused())
	{
		LeafHudLog::Note(TEXT("screen"), TEXT("Pause"));
		DrawPause(Scale);
		return;
	}
	if (D)
	{
		static const TCHAR* ScreenNames[] = { TEXT("Title"), TEXT("Recap"), TEXT("EndCard"), TEXT("Nest"), TEXT("Move") };
		const EDayPhase Ph = D->GetPhase();
		const int32 Si = Ph == EDayPhase::Title ? 0 : Ph == EDayPhase::Recap ? 1 : Ph == EDayPhase::EndCard ? 2 : Ph == EDayPhase::Nest ? 3 : Ph == EDayPhase::Move ? 4 : -1;
		if (Si >= 0) LeafHudLog::Note(TEXT("screen"), ScreenNames[Si]);
		if (D->IsHarvest()) LeafHudLog::Note(TEXT("screen"), TEXT("Harvest"));
		switch (D->GetPhase())
		{
		case EDayPhase::Title: DrawTitle(D, Scale); return;
		case EDayPhase::Recap: DrawRecap(D, Scale); return;
		case EDayPhase::EndCard: DrawEndCard(D, Scale); return;
		case EDayPhase::Nest: DrawNest(D, Scale); return;
		case EDayPhase::Move: DrawMoveCard(D, Scale); return;
		default: break;
		}
	}
	bWasRecap = false;
	// Input view (F3 / Leaf.InputViz): the rule in charge and labels at the ends of the W/A/S/D paths.
	if (LeafDebug::bInputViz && LeafDebug::InputVizLines.Num() > 0)
	{
		UFont* VizFont = GEngine->GetMediumFont();
		float VY = Canvas->ClipY * 0.36f;
		for (int32 i = 0; i < LeafDebug::InputVizLines.Num(); ++i)
		{
			const FLinearColor C = i == 0 ? FLinearColor(LeafDebug::InputVizColor) : TextColor;
			DrawCrisp(Canvas, LeafDebug::InputVizLines[i], C, 30.f * Scale, VY, VizFont, i == 0 ? PrimaryText(Scale) : SecondaryText(Scale));
			VY += (i == 0 ? Style.PrimaryHeight + Style.Gap : Style.Row) * Scale;
		}
		if (const APlayerController* VPC = GetOwningPlayerController())
		{
			for (const LeafDebug::FInputVizLabel& L : LeafDebug::InputVizLabels)
			{
				FVector2D SP;
				if (VPC->ProjectWorldLocationToScreen(L.Pos, SP)) DrawCrisp(Canvas, L.Text, FLinearColor(L.Color), SP.X - 6.f * Scale, SP.Y - 12.f * Scale, VizFont, SecondaryText(Scale));
			}
		}
	}
	const ALineSystem* Lines = D ? D->GetLineSystem() : nullptr;
	if (D && D->IsHarvest())
	{
		// The harvest plays from the nest: no ant to prompt for, so only the colony's numbers.
		DrawDayInfo(D, Scale);
		DrawColonyCounter(D, Scale, Dt);
		DrawLineRows(D, Lines, Scale);
		DrawDeliveryPops(Lines, Scale);
		if (Lines && (Lines->IsActive() || D->IsHomeOnlyHarvest())) DrawHarvest(D, Lines, Scale);
		return;
	}
	// Screen-edge warnings for the wind and the bird (P3, UI/EdgeVignette.*), under every panel. They read the panel's own
	// exposure sample (taken here first this frame), so the wind's is nothing wherever the panel says sheltered.
	{
		const ALeaflinePlayerController* VPC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
		SampleExposure(Ant ? Ant->GetAntMovement() : nullptr, D ? D->GetWind() : nullptr);
		LeafVignette::Draw(Canvas, VPC, Ant, D, VPC ? VPC->GetEdgeWarnings() : 1.f, ExposureShown);
	}
	if (D) DrawDayInfo(D, Scale);
	if (D) DrawColonyCounter(D, Scale, Dt);
	if (D) DrawLineRows(D, Lines, Scale);
	// First-day goals, instead of a tutorial.
	// The climb goal shows on the first day of each tree (day 1 only with one tree off); the riding goal on day 1 only.
	const bool bTreeFirstDay = D && (D->IsOneTree() ? D->GetDayOnTree() == 1 : D->GetDay() == 1);
	bool bGoalShown = false;
	if (D && Ant && (bTreeFirstDay || D->GetDay() == 1) && D->GetPhase() == EDayPhase::Shift)
	{
		const UAntMovementComponent* M = Ant->GetAntMovement();
		FString Goal;
		// Leaves grow on boughs and twigs above LowestLeafyHeight, and the first limbs start at LimbStartHeight.
		const float LeavesFrom = D->GetLowestLeafyHeight();
		// Approved (overseer, 28 Nov): the climb goal holds until the ant is level with the first leafy branch, then the
		// branch goal for the rest of the first worker's walk until its first cut (one queue slot: the text just changes).
		const bool bLow = M && M->GetSurfacePosition().Z < LeavesFrom;
		if (bTreeFirstDay && Ant->GetWorkerIndex() == 0 && D->GetStats().Fragments == 0 && !Ant->IsCarrying() && M && M->GetState() == EAntState::Walking)
		{
			Goal = bLow ? FString::Printf(TEXT("Climb the trunk: the leaves start about %d m up"), FMath::RoundToInt(LeavesFrom / 100.f))
				: FString(TEXT("Walk out along a branch. A leaf you can cut gets an outline."));
		}
		// Only near the nest (overseer, 28 Nov): at the top of the trail it would tell the ant to ride up what it just rode.
		else if (D->GetDay() == 1 && Ant->GetWorkerIndex() == 1 && !Ant->IsCarrying() && M && M->GetState() == EAntState::Walking
			&& D->IsNearNest(M->GetSurfacePosition()))
		{
			// A new colony has recruits from day 1: they set out along the first trail while this goal shows.
			const bool bRecruitsOut = D->AreRecruitsOn() && Lines && (Lines->NumOut() > 0 || Lines->TripsLeft() > 0);
			Goal = bRecruitsOut
				? TEXT("Your first worker walks home on its own, and recruits follow its trail to fetch pieces. Hold {Follow} on the blue-green trail to ride it up")
				: TEXT("Your first worker walks home on its own. Hold {Follow} on the blue-green trail to ride it up");
		}
		if (!Goal.IsEmpty() && D->Tuning.bHintQueue)
		{
			// The queue: a goal is held while true and waits its turn (bGoalShown stays false: it blocks nothing itself).
			if (LeafHintQueue::Offer(Ant->GetWorkerIndex() == 0 ? TEXT("goal-climb") : TEXT("goal-ride"), LeafHintQueue::EKind::Goal, 0.f))
			{
				DrawTextPanel(Goal, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 1.f, 700.f);
				LeafHudLog::Note(TEXT("goal"), Goal);
			}
		}
		else if (!Goal.IsEmpty())
		{
			DrawTextPanel(Goal, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 1.f, 700.f);
			LeafHudLog::Note(TEXT("goal"), Goal);
			bGoalShown = true;
		}
	}
	const bool bQueue = D && D->Tuning.bHintQueue;
	if (bQueue != GQueueWasOn)
	{
		GQueueWasOn = bQueue;
		LeafHintQueue::Reset();
		UE_LOG(LogLeafline, Log, TEXT("Queue: hint queue %s"), bQueue ? TEXT("on") : TEXT("off"));
	}
	// The bird's three hints (overseer, 28 Nov), each once a game session, at the moment it is true (display only).
	bool bBirdHint = false;
	bool bFliesHint = false;
	if (D && Ant && D->GetPhase() == EDayPhase::Shift)
	{
		const ABirdSystem* Bird = ABirdSystem::Get(this);
		bBirdHint = DrawBirdHints(Bird, Ant, D, Scale, bGoalShown);
		// The first fly day (of the session): what the flies do and the answer, while a swarm is on a trail (below the
		// bird's hint when both show).
		const AFlySystem* Flies = AFlySystem::Get(this);
		// O2: the fly pointer, at the screen edge toward the nearest swarm, or on it when it is on screen (stack slot 1: the
		// puffball pointer, O3, takes slot 0 when both point to the same edge; main joins them at the merge).
		FVector FlyAt;
		float FlyMetres = 0.f;
		if (Flies && Flies->GetPointerTarget(Ant, FlyAt, FlyMetres))
		{
			DrawEdgePointer(TEXT("Icon_Fly"), FlyAt, FlyMetres * 100.f, FLinearColor(0.95f, 0.95f, 0.9f, 0.95f), 1, Scale);
		}
		// O8 (bHarmHints, overseer 28 Nov): what flies do and the answer, in the fewest words; the gust line is its own hint.
		const FString FliesText = Flies && Flies->Tuning.bHarmHints
			? TEXT("Flies pester ants until they drop their piece. Walk your own ant at them and they scatter.")
			: Flies && Flies->Tuning.bClingInGust
			? TEXT("Flies wait where the air is still. A gust pins them to the bark; walk past then, or walk your own ant at them.")
			: TEXT("Flies wait where the air is still. They pester ants until they drop their piece. Walk your ant at them and they scatter.");
		const TCHAR* GustText = TEXT("A gust pins the flies to the bark. That is the moment to pass.");
		static bool bGustHintLogged = false;
		if (bQueue)
		{
			// The queue: a warning, for FliesHintSeconds once each hint day, while a swarm is out.
			if (Flies && Flies->ShouldShowHint() && LeafHintQueue::Offer(FString::Printf(TEXT("flies-d%d"), D->GetDay()), LeafHintQueue::EKind::Warn, D->Tuning.FliesHintSeconds))
			{
				bFliesHint = true;
				LeafHudLog::Note(TEXT("flies"), TEXT("Flies wait where the air is still..."));
				DrawTextPanel(FliesText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
			}
			// O8: the gust hint, once a session, while the swarms are down in a gust and one has been in sight.
			else if (Flies && Flies->ShouldShowGustHint() && LeafHintQueue::Offer(TEXT("flies-gust"), LeafHintQueue::EKind::Warn, D->Tuning.FliesHintSeconds))
			{
				bFliesHint = true;
				if (!bGustHintLogged)
				{
					bGustHintLogged = true;
					UE_LOG(LogLeafline, Log, TEXT("Flies gust hint shown (day %d)"), D->GetDay());
				}
				LeafHudLog::Note(TEXT("flies-gust"), GustText);
				DrawTextPanel(GustText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
			}
		}
		else if (Flies && Flies->ShouldShowHint() && !bGoalShown)
		{
			bFliesHint = true;
			LeafHudLog::Note(TEXT("flies"), TEXT("Flies wait where the air is still..."));
			DrawTextPanel(FliesText, Canvas->ClipX * 0.5f, (bBirdHint ? 290.f : 160.f) * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
		}
		else if (Flies && Flies->ShouldShowGustHint() && !bGoalShown)
		{
			// O8, without the queue: the gust hint for FliesHintSeconds (real time), once a session.
			static double GustHintUntil = -1.0;
			const double NowS = FPlatformTime::Seconds();
			if (GustHintUntil < 0.0) GustHintUntil = NowS + D->Tuning.FliesHintSeconds;
			if (NowS < GustHintUntil)
			{
				bFliesHint = true;
				if (!bGustHintLogged)
				{
					bGustHintLogged = true;
					UE_LOG(LogLeafline, Log, TEXT("Flies gust hint shown (day %d)"), D->GetDay());
				}
				LeafHudLog::Note(TEXT("flies-gust"), GustText);
				DrawTextPanel(GustText, Canvas->ClipX * 0.5f, (bBirdHint ? 290.f : 160.f) * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
			}
		}
		// Puffballs (N2): one line at the start of each puffball day (a bird day with the level bought), 9 s from when no
		// goal has the spot, below the bird's and the flies' hints when they show. Display only.
		static int32 PuffHintDay = -1;
		static float PuffHintUntil = 0.f;
		if (bQueue)
		{
			// The queue: a tip, 9 s once each puffball day, while a puffball is whole and the bird has not left.
			if (Bird && Bird->ShouldShowPuffballHint() && LeafHintQueue::Offer(FString::Printf(TEXT("puffball-d%d"), D->GetDay()), LeafHintQueue::EKind::Tip, 9.f))
			{
				if (PuffHintDay != D->GetDay())
				{
					PuffHintDay = D->GetDay();
					UE_LOG(LogLeafline, Log, TEXT("Puffball hint shown (day %d, %d puffballs)"), D->GetDay(), Bird->NumPuffballs());
				}
				LeafHudLog::Note(TEXT("puffball"), TEXT("Puffballs ... Burst one to send the bird away."));
				DrawTextPanel(Bird->IsPuffShotOn() ? TEXT("Puffballs grow near your trails. Pick one and fire it at the bird.")
					: Bird->ArePuffballsNearWork() ? TEXT("Puffballs grew on the branches near your trails. Burst one to send the bird away.")
					: TEXT("Puffballs are out on the uncut branches. Burst one to send the bird away."), Canvas->ClipX * 0.5f,
					160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
			}
		}
		else if (Bird && Bird->ShouldShowPuffballHint() && !bGoalShown)
		{
			const float NowP = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
			if (PuffHintDay != D->GetDay())
			{
				PuffHintDay = D->GetDay();
				PuffHintUntil = NowP + 9.f;
				UE_LOG(LogLeafline, Log, TEXT("Puffball hint shown (day %d, %d puffballs)"), D->GetDay(), Bird->NumPuffballs());
			}
			if (NowP < PuffHintUntil)
			{
				const int32 Above = (bBirdHint ? 1 : 0) + (bFliesHint ? 1 : 0);
				LeafHudLog::Note(TEXT("puffball"), TEXT("Puffballs ... Burst one to send the bird away."));
				DrawTextPanel(Bird->IsPuffShotOn() ? TEXT("Puffballs grow near your trails. Pick one and fire it at the bird.")
					: Bird->ArePuffballsNearWork() ? TEXT("Puffballs grew on the branches near your trails. Burst one to send the bird away.")
					: TEXT("Puffballs are out on the uncut branches. Burst one to send the bird away."), Canvas->ClipX * 0.5f,
					(160.f + 130.f * Above) * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
			}
		}
	}
	// Shelter knots: once a session, when a gust warning starts with a knot within 8 m of the ant.
	if (D && Ant && D->GetPhase() == EDayPhase::Shift) DrawKnotHint(Ant, D, Scale, bGoalShown || bBirdHint || bFliesHint);
	// The queue: R1's amber and tint hints are tips, due from the cut arc while the piece is being cut or carried, and
	// marked seen (amber once per save, tint twice) only when they show.
	if (bQueue)
	{
		ULeaflineGameInstance* HintGI = Cast<ULeaflineGameInstance>(GetGameInstance());
		const bool bPiece = Ant && D && D->GetPhase() == EDayPhase::Shift && (Ant->IsCutting() || Ant->IsCarrying());
		if (GAmberDue && (!bPiece || LeafHintQueue::IsDone(TEXT("amber")) || !HintGI)) GAmberDue = false;
		if (GAmberDue && LeafHintQueue::Offer(TEXT("amber"), LeafHintQueue::EKind::Tip, 7.f))
		{
			if (!HintGI->HasSeenAmberHint()) HintGI->MarkAmberHintSeen();
			LeafHudLog::Note(TEXT("amber"), TEXT("Your trail keeps out of the wind, so this bigger piece gets home."));
			DrawTextPanel(TEXT("Your trail keeps out of the wind, so this bigger piece gets home."), Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
				SecondaryText(Scale), Scale, 0.75f, 700.f);
		}
		if (GPrizeDue && (!bPiece || LeafHintQueue::IsDone(TEXT("prize")) || !HintGI)) GPrizeDue = false;
		if (GPrizeDue && LeafHintQueue::Offer(TEXT("prize"), LeafHintQueue::EKind::Tip, 7.f))
		{
			if (!HintGI->HasSeenPrizeHint()) HintGI->MarkPrizeHintSeen();
			LeafHudLog::Note(TEXT("prize"), PrizeHintText);
			DrawTextPanel(PrizeHintText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
		}
		if (GTintDue && (!bPiece || LeafHintQueue::IsDone(GTintId) || !HintGI)) GTintDue = false;
		if (GTintDue && LeafHintQueue::Offer(GTintId, LeafHintQueue::EKind::Tip, 7.f))
		{
			if (!GTintMarked)
			{
				GTintMarked = true;
				HintGI->MarkRouteTintHint();
			}
			LeafHudLog::Note(TEXT("tint"), TintHintText);
			DrawTextPanel(TintHintText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
				SecondaryText(Scale), Scale, 0.75f, 700.f);
		}
	}
	// R1's amber hint: set by the cut arc the first time it reads amber (once per save), drawn like the knot hint.
	if (!bQueue && GetWorld() && GetWorld()->GetRealTimeSeconds() < AmberHintUntil && !bGoalShown && !bBirdHint && !bFliesHint)
	{
		LeafHudLog::Note(TEXT("amber"), TEXT("Your trail keeps out of the wind, so this bigger piece gets home."));
		DrawTextPanel(TEXT("Your trail keeps out of the wind, so this bigger piece gets home."), Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
			SecondaryText(Scale), Scale, 0.75f, 700.f);
	}
	// W1's prize hint without the queue: drawn like the amber hint.
	if (!bQueue && GetWorld() && GetWorld()->GetRealTimeSeconds() < PrizeHintUntil && !bGoalShown && !bBirdHint && !bFliesHint)
	{
		LeafHudLog::Note(TEXT("prize"), PrizeHintText);
		DrawTextPanel(PrizeHintText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
	}
	// R1's tint hint: set by the cut arc the first two times a red cut shows a tint (per save), drawn like the amber hint.
	if (!Ant || !Ant->IsCutting()) bTintHintCounted = false;
	if (!bQueue && GetWorld() && GetWorld()->GetRealTimeSeconds() < TintHintUntil && !bGoalShown && !bBirdHint && !bFliesHint)
	{
		LeafHudLog::Note(TEXT("tint"), TintHintText);
		DrawTextPanel(TintHintText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
			SecondaryText(Scale), Scale, 0.75f, 700.f);
	}
	// W1 follow-up: a prize carrier on red bark in a gust warning: "Grip!", the queue's first danger line (drawn last, so
	// without the queue it is on top of any other hint).
	DrawPrizeGripHint(Ant, D, Scale);
	if (Ant)
	{
		DrawStamina(Ant, Scale, Dt);
		DrawCutArc(Ant, Scale);
		DrawLeafTarget(Ant, Scale);
		DrawPuffballPointer(Ant, D, Scale);
		DrawPuffAim(Ant, Scale);
		DrawNestPointer(Ant, D, Scale);
		DrawCutLine(Ant, Scale);
		DrawPatchPreview(Ant, Lines, Scale);
	}
	DrawDeliveryPops(Lines, Scale);
	DrawPrompt(Ant, D, Scale);
	if (D) DrawShiftBanner(D, Scale, Dt);
	if (bQueue)
	{
		LeafHintQueue::FGaps Gaps;
		Gaps.Reach = D->Tuning.HintGapReach;
		Gaps.Goal = D->Tuning.HintGapGoal;
		Gaps.Tip = D->Tuning.HintGapTip;
		LeafHintQueue::Arbitrate(BannerTime > 0.f, Gaps);
	}
}

namespace
{
	/** The knot hint has shown this game session (display only, like the bird's first-day hint). */
	bool GKnotHintShown = false;
	/** The bird's hints (a: it is out, b: how to answer a dive, c: where it watches) shown this game session, which one is
	 *  up, and until when (real seconds). Display only. */
	bool GBirdHintShown[3] = { false, false, false };
	int32 GBirdHint = -1;
	float GBirdHintUntil = 0.f;
	/** The day hint a showed (hint c waits for a later day). */
	int32 GBirdHintADay = -1;
	/** The hint queue (FDayTuning::bHintQueue): the bird's hints due and since when (real seconds); the knot hint due. */
	bool GBirdHintDue[3] = { false, false, false };
	float GBirdHintDueAt[3] = { 0.f, 0.f, 0.f };
	bool GKnotHintDue = false;
	/** F6 (FDayTuning::bKnotFirstSight): the gust knot hint offers itself only while a knot is in view; the last real time
	 *  one was, and the last state logged (so each change is logged once). */
	float GKnotHintInViewAt = -100.f;
	int32 GKnotHintViewLogged = -2; // -2 nothing yet, -1 none in view, else the knot
	FString GKnotHintWhyLogged;
	float GKnotHintWhyAt = -100.f;
	int32 GKnotHintKnot = INDEX_NONE;
	/** F6, the first-sight hint: seconds a knot has been in view (calm, no dive, the ant outside knots), the last real time
	 *  one was, the frame clock, whether the hint is due, and the knot that made it due. */
	float GSightHeld = 0.f;
	float GSightInViewAt = -100.f;
	float GSightClock = -1.f;
	bool GSightDue = false;
	int32 GSightKnot = INDEX_NONE;
	double GSightCm = -1.0;
	bool GSightOver = false;
	/** F6: the on-screen test, run ten times a second (it marches the field), and when it last ran (real seconds). */
	LeafKnotSight::FResult GSightCache;
	float GSightCacheAt = -100.f;
	/** F6 without the queue: shown until this real time. */
	float GSightUntil = -1.f;
	const TCHAR* const SightId = TEXT("knot-sight");

	/** The bird's hint text (a: it is out, b: how to answer a dive, c: where it watches). */
	FString BirdHintText(int32 Kind, const ABirdSystem* Bird)
	{
		if (Kind == 0) return TEXT("A bird is out today. It dives from above at ants carrying pieces in the open.");
		if (Kind == 2) return TEXT("It watches where the colony cut yesterday.");
		const bool bBait = Bird && Bird->IsBaitOn(), bCover = Bird && Bird->Tuning.bDiveFromAbove;
		return bCover && bBait ? TEXT("{Grip} Grip, get under a branch, or {Drop} drop your piece to draw it away.")
			: bCover ? TEXT("{Grip} Grip, or get under a branch.")
			: bBait ? TEXT("{Grip} Grip, or {Drop} drop your piece to draw it away.")
			: TEXT("{Grip} Grip when it dives.");
	}

	/** The HUD bird line while it circles over old lines, for the controlled ant (ABirdSystem::GetHuntBandFor). The short
	 *  form at every resolution (28 Nov, overseer). */
	const TCHAR* BirdBandWords(int32 Band)
	{
		if (Band == 0) return TEXT("watching this branch");
		return Band == 1 ? TEXT("watching below you") : Band == 2 ? TEXT("watching around you") : TEXT("watching above you");
	}

	/** O4: whether the shift tag beside the worker pips showed last frame (its changes are logged). */
	bool GShiftTagShown = false;
	/** O4: the large shift prompt (once per save): the ant it shows for, and until when (real seconds). */
	TWeakObjectPtr<const AAntPawn> GShiftBigAnt;
	float GShiftBigUntil = -1.f;
}

void ALeaflineHUD::DrawShiftTag(const ADayDirector* D, float PanelRight, float Y, float Scale)
{
	// The cycle key's icon and "shift", in its own small tag right of the day panel, while the key would switch ants.
	const bool bShow = D && D->Tuning.bShiftHints && D->CanCycleWorker();
	if (bShow != GShiftTagShown)
	{
		GShiftTagShown = bShow;
		UE_LOG(LogLeafline, Log, TEXT("Shift icon %s beside the worker pips"), bShow ? TEXT("shown") : TEXT("hidden"));
	}
	if (!bShow) return;
	LeafHudLog::Note(TEXT("shift-tag"), TEXT("{Cycle} shift"));
	UFont* Font = GEngine->GetMediumFont();
	if (D->Tuning.bLeanPanels)
	{
		// U1 round 2: Codex's shift mark (two ants and a curved arrow) between the key and the word; under 24 screen px the
		// chunkier Icon_Shift_Small. The gap in the text is spaces as wide as the mark.
		// As tall as the key's glyph beside it (about 19 px at 720p, 28 at 1080p).
		const float Mark = float(MeasureText(TEXT("{Cycle}"), Font, SecondaryText(Scale)).Y);
		const FString Prefix = TEXT("{Cycle} ");
		const float SpaceW = FMath::Max(float(MeasureText(TEXT("a a"), Font, SecondaryText(Scale)).X - MeasureText(TEXT("aa"), Font, SecondaryText(Scale)).X), 1.f);
		const int32 Spaces = FMath::CeilToInt((Mark + 6.f * Scale) / SpaceW);
		const FString Text = Prefix + FString::ChrN(Spaces, TEXT(' ')) + TEXT("shift");
		const float TW = MeasureText(Text, Font, SecondaryText(Scale)).X;
		const float CX = PanelRight + (2.f * Style.Padding + 8.f) * Scale + 0.5f * TW;
		DrawTextPanel(Text, CX, Y, TextColor, SecondaryText(Scale), Scale);
		const float MarkX = CX - 0.5f * TW + MeasureText(Prefix, Font, SecondaryText(Scale)).X + 0.5f * Spaces * SpaceW;
		const float MarkY = Y + 0.5f * MeasureText(Text, Font, SecondaryText(Scale)).Y;
		DrawIcon(Mark < 24.f ? TEXT("Icon_Shift_Small") : TEXT("Icon_Shift"), MarkX, MarkY, Mark, TextColor);
		return;
	}
	const FString Text = TEXT("{Cycle}  shift");
	const float TW = MeasureText(Text, Font, SecondaryText(Scale)).X;
	DrawTextPanel(Text, PanelRight + (2.f * Style.Padding + 8.f) * Scale + 0.5f * TW, Y, TextColor, SecondaryText(Scale), Scale);
}

bool ALeaflineHUD::DrawBirdHints(const ABirdSystem* Bird, const AAntPawn* Ant, const ADayDirector* D, float Scale, bool bBlocked)
{
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	if (D && D->Tuning.bHintQueue)
	{
		// The queue: each hint is due at the same moment as before (a goal no longer holds a or c back) and waits its turn;
		// b (what to do in the dive) is danger, a a warning, c a tip. b stays due 8 s (the dive); a and c while the bird is out. A b that never showed can
		// come again at the next dive.
		if (Bird && Bird->IsPresent() && !Bird->IsGoneForDay())
		{
			const bool bCircling = Bird->GetState() == EBirdState::Circling;
			auto Due = [&](int32 Kind, const TCHAR* Why)
			{
				GBirdHintShown[Kind] = true;
				GBirdHintDue[Kind] = true;
				GBirdHintDueAt[Kind] = Now;
				if (Kind == 0 && D) GBirdHintADay = D->GetDay();
				UE_LOG(LogLeafline, Log, TEXT("Bird hint %c due (%s)"), TCHAR('a' + Kind), Why);
			};
			if (!GBirdHintShown[1] && (Bird->IsDivingAt(Ant) || D->GetBirdPromptWorker() != INDEX_NONE))
				Due(1, Bird->IsDivingAt(Ant) ? TEXT("a dive at the player's ant") : TEXT("the shift prompt"));
			else if (!GBirdHintShown[0] && Bird->IsHintDay() && bCircling)
				Due(0, TEXT("the first bird day, circling"));
			else if (!GBirdHintShown[2] && GBirdHintShown[0] && D->GetDay() > GBirdHintADay && Bird->WatchesYesterday() && bCircling)
				Due(2, TEXT("watching yesterday's lines, circling"));
		}
		static const TCHAR* Ids[3] = { TEXT("bird-a"), TEXT("bird-b"), TEXT("bird-c") };
		static const float Secs[3] = { 9.f, 7.f, 8.f };
		bool bDrawn = false;
		for (int32 k = 0; k < 3; ++k)
		{
			if (!GBirdHintDue[k]) continue;
			// Once on screen a hint runs its time (as before), unless a puffball sent the bird off.
			const bool bOut = LeafHintQueue::HasShown(Ids[k]) ? !(Bird && Bird->IsGoneForDay())
				: Bird && Bird->IsPresent() && !Bird->IsGoneForDay() && (k != 1 || Now - GBirdHintDueAt[1] < 8.f);
			if (!bOut || LeafHintQueue::IsDone(Ids[k]))
			{
				GBirdHintDue[k] = false;
				if (!LeafHintQueue::HasShown(Ids[k]))
				{
					UE_LOG(LogLeafline, Log, TEXT("Queue: %s dropped unshown (no longer true)"), Ids[k]);
					if (k == 1) GBirdHintShown[1] = false;
				}
				continue;
			}
			if (!bDrawn && LeafHintQueue::Offer(Ids[k], k == 2 ? LeafHintQueue::EKind::Tip : k == 0 ? LeafHintQueue::EKind::Warn : LeafHintQueue::EKind::Danger, Secs[k]))
			{
				const FString Text = BirdHintText(k, Bird);
				LeafHudLog::Note(Ids[k], Text);
				DrawTextPanel(Text, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
				bDrawn = true;
			}
		}
		return bDrawn;
	}
	// A puffball sent the bird away (N2): a bird hint still up (grip, drop the piece) would contradict the HUD; it ends.
	if (Bird && Bird->IsGoneForDay() && GBirdHint >= 0 && Now < GBirdHintUntil)
	{
		GBirdHintUntil = Now;
		UE_LOG(LogLeafline, Log, TEXT("Bird hint %c ended: the bird left after a puffball"), TCHAR('a' + GBirdHint));
	}
	if (Bird && Bird->IsPresent())
	{
		const bool bCircling = Bird->GetState() == EBirdState::Circling;
		auto Start = [&](int32 Kind, float Seconds, const TCHAR* Why)
		{
			GBirdHintShown[Kind] = true;
			GBirdHint = Kind;
			if (Kind == 0 && D) GBirdHintADay = D->GetDay();
			GBirdHintUntil = Now + Seconds;
			UE_LOG(LogLeafline, Log, TEXT("Bird hint %c shown (%s)"), TCHAR('a' + Kind), Why);
		};
		// b: the first dive call at the player's own ant, or the first prompt to shift to a hunted scout (it replaces a).
		if (!GBirdHintShown[1] && (Bird->IsDivingAt(Ant) || (D && D->GetBirdPromptWorker() != INDEX_NONE)))
		{
			Start(1, 7.f, Bird->IsDivingAt(Ant) ? TEXT("a dive at the player's ant") : TEXT("the shift prompt"));
		}
		// a: the session's first bird day, when the bird first circles.
		else if (!GBirdHintShown[0] && Bird->IsHintDay() && bCircling && !bBlocked)
		{
			Start(0, 9.f, TEXT("the first bird day, circling"));
		}
		// c: the first day after hint a's that it watches yesterday's lines (day 3 with recruits on), when it circles.
		else if (!GBirdHintShown[2] && GBirdHintShown[0] && D && D->GetDay() > GBirdHintADay && Bird->WatchesYesterday() && bCircling && !bBlocked)
		{
			Start(2, 8.f, TEXT("watching yesterday's lines, circling"));
		}
	}
	if (bBlocked || GBirdHint < 0 || Now >= GBirdHintUntil) return false;
	FString Text;
	if (GBirdHint == 0)
	{
		Text = TEXT("A bird is out today. It dives from above at ants carrying pieces in the open.");
	}
	else if (GBirdHint == 1)
	{
		const bool bBait = Bird && Bird->IsBaitOn(), bCover = Bird && Bird->Tuning.bDiveFromAbove;
		Text = bCover && bBait ? TEXT("{Grip} Grip, get under a branch, or {Drop} drop your piece to draw it away.")
			: bCover ? TEXT("{Grip} Grip, or get under a branch.")
			: bBait ? TEXT("{Grip} Grip, or {Drop} drop your piece to draw it away.")
			: TEXT("{Grip} Grip when it dives.");
	}
	else
	{
		Text = TEXT("It watches where the colony cut yesterday.");
	}
	// The box at 75% of the skin's opacity (0.8 x 0.75 = 60%) so the world shows through (owner, 15 Nov).
	LeafHudLog::Note(GBirdHint == 0 ? TEXT("bird-a") : GBirdHint == 1 ? TEXT("bird-b") : TEXT("bird-c"), Text);
	DrawTextPanel(Text, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
	return true;
}

bool ALeaflineHUD::DrawPrizeGripHint(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	const AWindSystem* Wind = D ? D->GetWind() : nullptr;
	const EWindPhase Phase = Wind ? Wind->GetPhase() : EWindPhase::Calm;
	// From a gust's warning until it eases, as the prompt line's gust prompts (a warning that turns into the gust is one).
	const bool bGust = Wind && (Phase == EWindPhase::Warning || Wind->IsGustActive());
	if (bGust && !GGripGustOn)
	{
		++GGripGust;
		GGripShownLogged = false;
		GGripCheckLogged = false;
	}
	GGripGustOn = bGust;
	if (GPromptShotKind == 3)
	{
		LeafHudLog::Note(TEXT("grip-prize"), GPromptShotText);
		DrawTextPanel(GPromptShotText, Canvas->ClipX * 0.5f, 160.f * Scale, Style.CutDanger, PromptTextScale(D, Style.HeroHeight, Scale, true), Scale, 1.f, 700.f);
		return true;
	}
	if (!bGust || !Ant || !D || !D->CleanCut.bPrizeCarryPrompts || D->GetPhase() != EDayPhase::Shift) return false;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	const EAntState S = M ? M->GetState() : EAntState::Falling;
	// Walking or riding (riding does not grip; the grip key stops the ride and grips). Gripping already: nothing to say.
	const bool bOnFeet = S == EAntState::Walking || S == EAntState::Riding;
	// Red: the HUD's exposed band (the wind map's and the trail tint's red); a knot is safe whatever the sample says.
	const bool bRed = ExposureShown >= Style.PartlyBelow && !bKnotShown;
	const bool bDue = bOnFeet && bRed && Ant->IsCarryingPrize();
	// Once a gust, the first look at a laden controlled ant (so a gust without the line can be checked from the log).
	if (!GGripCheckLogged && bOnFeet && Ant->IsCarrying() && ExposureShown >= 0.f)
	{
		GGripCheckLogged = true;
		UE_LOG(LogLeafline, Log, TEXT("Grip prompt check (gust %d, %s): worker %d carries %s on exposure %.2f (red from %.2f)%s: %s"), GGripGust,
			Phase == EWindPhase::Warning ? TEXT("warning") : TEXT("gust"), Ant->GetWorkerIndex() + 1,
			Ant->IsCarryingPrize() ? TEXT("a prize piece") : TEXT("a piece under the mark"), ExposureShown, Style.PartlyBelow,
			bKnotShown ? TEXT(", in a knot") : TEXT(""), bDue ? TEXT("due") : TEXT("not due"));
	}
	if (!bDue) return false;
	if (D->Tuning.bHintQueue && !LeafHintQueue::Offer(TEXT("grip-prize"), LeafHintQueue::EKind::Danger, 0.f, true)) return false;
	if (!GGripShownLogged)
	{
		GGripShownLogged = true;
		UE_LOG(LogLeafline, Log, TEXT("Grip prompt (prize carrier, red stretch, exposure %.2f): gust %d, %s, worker %d, state %s, day %d, %.1f m up"), ExposureShown,
			GGripGust, Phase == EWindPhase::Warning ? TEXT("warning") : TEXT("gust"), Ant->GetWorkerIndex() + 1, *UEnum::GetValueAsString(S), D->GetDay(),
			M->GetSurfacePosition().Z / 100.0);
	}
	const FString Text = TEXT("Grip! {Grip}");
	LeafHudLog::Note(TEXT("grip-prize"), Text);
	// Loud: hero size in the cut arc's danger red, the panel fully opaque.
	DrawTextPanel(Text, Canvas->ClipX * 0.5f, 160.f * Scale, Style.CutDanger, PromptTextScale(D, Style.HeroHeight, Scale, true), Scale, 1.f, 700.f);
	return true;
}

bool ALeaflineHUD::DrawKnotHint(const AAntPawn* Ant, const ADayDirector* D, float Scale, bool bBlocked)
{
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const AWindSystem* Wind = D ? D->GetWind() : nullptr;
	const bool bWarn = Wind && Wind->GetPhase() == EWindPhase::Warning;
	const bool bGustOn = bWarn || (Wind && Wind->IsGustActive());
	// Overseer, 28 Nov: "Gust coming" during the warning, "Gust" once it is on (the hint stays due through the gust and
	// runs its 9 s, so it can last into the easing).
	const TCHAR* KnotText = bWarn ? LeafKnotWords::HintWarn
		: LeafKnotWords::HintGust;
	// Round 2 (bLeanPanels): the ant is already in the knot (sampled with the panel's exposure): nothing to say. It stays due.
	const bool bInKnot = D && D->Tuning.bLeanPanels && bKnotShown;
	// F6: the on-screen test (a knot near the ant, in view, facing the camera, no wood between), run ten times a second
	// and only while one of the two hints could use it: the first sight not yet met, or in a warning or gust while the
	// session's gust knot hint has not shown.
	const bool bSight = D && D->Tuning.bKnotFirstSight;
	ULeaflineGameInstance* SightGI = Cast<ULeaflineGameInstance>(GetGameInstance());
	LeafKnotSight::FResult Sight;
	const bool bSightWanted = bSight && Ant && ((SightGI && !SightGI->HasSeenKnotSight()) || (bGustOn && !GKnotHintShown));
	if (bSightWanted)
	{
		const UAntMovementComponent* SM = Ant->GetAntMovement();
		if (SM && (Now - GSightCacheAt >= 0.1f || Now < GSightCacheAt))
		{
			GSightCache = LeafKnotSight::Find(ATreeActor::Get(this), GetOwningPlayerController(), SM->GetSurfacePosition(),
				D->Tuning.KnotSightRange, D->Tuning.KnotSightFacing);
			GSightCacheAt = Now;
		}
		Sight = GSightCache;
	}
	if (bSight && DrawKnotFirstSight(Ant, D, Sight, Scale, bBlocked)) return true;
	// F6: with the first-sight switch the gust knot hint is due through the warning and the gust whenever a knot is in view
	// (not only as the warning starts, and not for a knot merely within 8 m). Each change of what is in view is logged.
	auto NoteGustView = [&]()
	{
		if (!bGustOn || GKnotHintShown)
		{
			GKnotHintViewLogged = -2;
			return;
		}
		const int32 InView = Sight.Knot;
		if (InView != INDEX_NONE)
		{
			GKnotHintInViewAt = Now;
			GKnotHintKnot = InView;
		}
		const FString Why = InView == INDEX_NONE ? LeafKnotSight::Describe(Sight) : FString();
		const bool bChanged = InView != GKnotHintViewLogged || (InView == INDEX_NONE && Why != GKnotHintWhyLogged && Now - GKnotHintWhyAt > 2.f);
		if (!bChanged) return;
		GKnotHintViewLogged = InView;
		GKnotHintWhyLogged = Why;
		GKnotHintWhyAt = Now;
		if (InView != INDEX_NONE)
		{
			UE_LOG(LogLeafline, Log, TEXT("Knot hint (%s): %s, in view"), bWarn ? TEXT("gust warning") : TEXT("gust"), *LeafKnotSight::Describe(Sight));
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("Knot hint (%s): %s"), bWarn ? TEXT("gust warning") : TEXT("gust"), *Why);
		}
	};
	// Shown: the session flag, and with F6 the first sight met too.
	auto MarkKnotHintShown = [&]()
	{
		if (GKnotHintShown) return;
		GKnotHintShown = true;
		if (bSight && SightGI && !SightGI->HasSeenKnotSight())
			SightGI->MarkKnotSightSeen(*FString::Printf(TEXT("the gust knot hint showed with knot %d in view"), GKnotHintKnot));
	};
	if (D && D->Tuning.bHintQueue)
	{
		// The queue: due as a warning starts with a knot within 8 m (whatever else shows), danger, while the warning or the
		// gust lasts; marked shown when it shows, so a missed one comes at a later warning. F6: due whenever a knot is in
		// view during the warning or the gust, and offered only while one is (0.5 s of grace for a flicker).
		if (bSight)
		{
			NoteGustView();
			if (bGustOn && !GKnotHintShown && !GKnotHintDue && Sight.Knot != INDEX_NONE)
			{
				GKnotHintDue = true;
				UE_LOG(LogLeafline, Log, TEXT("Knot hint due: %s with knot %d in view, %.1f m from the ant"), bWarn ? TEXT("a gust warning") : TEXT("a gust"),
					Sight.Knot, Sight.DistCm / 100.0);
			}
		}
		else if (bWarn && !bKnotHintWarnSeen && !GKnotHintShown && !GKnotHintDue)
		{
			const ATreeActor* Tree = ATreeActor::Get(this);
			const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
			double Dist = -1.0;
			const int32 Knot = Tree && M ? Tree->FindNearestKnot(M->GetSurfacePosition(), 800.0, &Dist) : INDEX_NONE;
			if (Knot != INDEX_NONE)
			{
				GKnotHintDue = true;
				UE_LOG(LogLeafline, Log, TEXT("Knot hint due: a gust warning with knot %d %.1f m from the ant"), Knot, Dist / 100.0);
			}
		}
		bKnotHintWarnSeen = bWarn;
		if (!GKnotHintDue) return false;
		// Due while the warning or the gust lasts; once on screen it runs its 9 s, as before.
		if ((!bGustOn && !LeafHintQueue::HasShown(TEXT("knot"))) || LeafHintQueue::IsDone(TEXT("knot")))
		{
			GKnotHintDue = false;
			if (!LeafHintQueue::HasShown(TEXT("knot"))) UE_LOG(LogLeafline, Log, TEXT("Queue: knot dropped unshown (the gust is over)"));
			return false;
		}
		// F6: before it has shown, offered only while a knot is in view.
		if (bSight && !LeafHintQueue::HasShown(TEXT("knot")) && Now - GKnotHintInViewAt > 0.5f) return false;
		if (bInKnot || !LeafHintQueue::Offer(TEXT("knot"), LeafHintQueue::EKind::Danger, 9.f)) return false;
		if (!GKnotHintShown)
		{
			MarkKnotHintShown();
			UE_LOG(LogLeafline, Log, TEXT("Knot hint shown"));
		}
		LeafHudLog::Note(TEXT("knot"), KnotText);
		DrawTextPanel(KnotText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
			SecondaryText(Scale), Scale, 0.75f, 700.f);
		return true;
	}
	// Only as a warning starts (not part-way through one), and not while a goal or the bird's hint has the spot. F6: at any
	// moment of the warning, with a knot in view.
	if (bSight) NoteGustView();
	if (bWarn && (bSight || !bKnotHintWarnSeen) && !GKnotHintShown && !bBlocked)
	{
		const ATreeActor* Tree = ATreeActor::Get(this);
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		double Dist = Sight.DistCm;
		const int32 Knot = bSight ? Sight.Knot : Tree && M ? Tree->FindNearestKnot(M->GetSurfacePosition(), 800.0, &Dist) : INDEX_NONE;
		if (Knot != INDEX_NONE)
		{
			MarkKnotHintShown();
			KnotHintUntil = Now + 9.f;
			UE_LOG(LogLeafline, Log, TEXT("Knot hint shown: a gust warning with knot %d %.1f m from the ant%s"), Knot, Dist / 100.0, bSight ? TEXT(", in view") : TEXT(""));
		}
	}
	bKnotHintWarnSeen = bWarn;
	if (bBlocked || bInKnot || Now >= KnotHintUntil) return false;
	LeafHudLog::Note(TEXT("knot"), KnotText);
	DrawTextPanel(KnotText, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor,
		SecondaryText(Scale), Scale, 0.75f, 700.f);
	return true;
}

bool ALeaflineHUD::DrawKnotFirstSight(const AAntPawn* Ant, const ADayDirector* D, const LeafKnotSight::FResult& Sight, float Scale, bool bBlocked)
{
	ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	if (!GI || !D || !Ant) return false;
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float Dt = GSightClock < 0.f ? 0.f : FMath::Clamp(Now - GSightClock, 0.f, 0.1f);
	GSightClock = Now;
	const bool bQueue = D->Tuning.bHintQueue;
	const AWindSystem* Wind = D->GetWind();
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	// Calm weather only: never in a gust warning, a gust (or its easing), or a bird dive.
	const bool bCalm = !Wind || Wind->GetPhase() == EWindPhase::Calm;
	const bool bDive = Bird && Bird->IsDiving();
	const TCHAR* Text = LeafKnotWords::FirstSight;
	auto Draw = [&]()
	{
		LeafHudLog::Note(SightId, Text);
		DrawTextPanel(Text, Canvas->ClipX * 0.5f, 160.f * Scale, AccentColor, SecondaryText(Scale), Scale, 0.75f, 700.f);
		return true;
	};
	// On screen already: it runs its time (also if the knot leaves the view or the ant steps into it), unless the weather
	// turns or the bird dives.
	// Interrupted (by a danger or warning hint, a worker's banner, the weather or a dive), it ends for good: the moment
	// with the knot has passed.
	const bool bOnScreen = !GSightOver && (bQueue ? LeafHintQueue::HasShown(SightId) && !LeafHintQueue::IsDone(SightId) : Now < GSightUntil);
	if (bOnScreen && GI->HasSeenKnotSight())
	{
		const bool bGoOn = bCalm && !bDive && (bQueue ? LeafHintQueue::Offer(SightId, LeafHintQueue::EKind::Reach, 9.f) : !bBlocked);
		if (!bGoOn)
		{
			GSightOver = true;
			GSightUntil = -1.f;
			UE_LOG(LogLeafline, Log, TEXT("Knot first sight: the hint ends early (%s)"), bDive ? TEXT("a bird dive") : !bCalm ? TEXT("a gust warning")
				: TEXT("another hint or a banner took the spot"));
			return false;
		}
		return Draw();
	}
	if (GI->HasSeenKnotSight()) return false;
	const bool bInView = Sight.Knot != INDEX_NONE;
	// Not while the weather is up or the bird dives, nor started while the ant stands in a knot (the panel says it).
	if (!bCalm || bDive || bKnotShown)
	{
		if (GSightDue) UE_LOG(LogLeafline, Log, TEXT("Knot first sight: dropped unshown (%s)"), bDive ? TEXT("a bird dive") : bKnotShown ? TEXT("the ant stands in a knot") : TEXT("a gust warning"));
		GSightDue = false;
		GSightHeld = 0.f;
		return false;
	}
	if (bInView)
	{
		GSightHeld += Dt;
		GSightInViewAt = Now;
		GSightKnot = Sight.Knot;
		GSightCm = Sight.DistCm;
	}
	else if (Now - GSightInViewAt > 0.25f && !GSightDue)
	{
		if (GSightHeld >= 0.3f) UE_LOG(LogLeafline, Log, TEXT("Knot first sight: knot %d left the view after %.1f s (%s)"), GSightKnot, GSightHeld, *LeafKnotSight::Describe(Sight));
		GSightHeld = 0.f;
	}
	if (!GSightDue && GSightHeld >= D->Tuning.KnotSightHold)
	{
		GSightDue = true;
		UE_LOG(LogLeafline, Log, TEXT("Knot first sight: knot %d, %.1f m, in view %.1f s"), GSightKnot, GSightCm / 100.0, GSightHeld);
	}
	// Due until shown, while a knot stays in view (1.5 s of grace: the queue may wait its gap after another hint).
	if (GSightDue && !bInView && Now - GSightInViewAt > 1.5f)
	{
		UE_LOG(LogLeafline, Log, TEXT("Knot first sight: dropped unshown (%s)"), *LeafKnotSight::Describe(Sight));
		GSightDue = false;
		GSightHeld = 0.f;
		return false;
	}
	if (!GSightDue) return false;
	if (bQueue ? !LeafHintQueue::Offer(SightId, LeafHintQueue::EKind::Reach, 9.f) : bBlocked) return false;
	GSightDue = false;
	GSightOver = false;
	if (!bQueue) GSightUntil = Now + 9.f;
	GI->MarkKnotSightSeen(*FString::Printf(TEXT("the first-sight hint showed (knot %d, %.1f m)"), GSightKnot, GSightCm / 100.0));
	UE_LOG(LogLeafline, Log, TEXT("Knot first sight: hint shown (knot %d, %.1f m from the ant)"), GSightKnot, GSightCm / 100.0);
	return Draw();
}

void ALeaflineHUD::DrawShiftBanner(const ADayDirector* D, float Scale, float Dt)
{
	const int32 Shift = D->GetShiftsStarted();
	if (D->GetPhase() == EDayPhase::Shift && Shift > 0 && (Shift != BannerShift || D->GetDay() != BannerDay))
	{
		BannerTitle = Shift == 1 ? FString::Printf(TEXT("Day %d: %s"), D->GetDay(), *D->GetTreeName()) : FString();
		BannerLine = FString::Printf(TEXT("Worker %d of %d sets out"), Shift, D->NumWorkers());
		BannerTime = Shift == 1 ? 3.5f : 2.5f;
	}
	BannerShift = Shift;
	BannerDay = D->GetDay();
	const APlayerController* PC = GetOwningPlayerController();
	const AAntPawn* Watched = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const float CX = Canvas->ClipX * 0.5f, Y = Canvas->ClipY * 0.3f;
	// R1 (fix 3): a line came out worse than its cut's label showed (the committed route meets a stretch over the limit): say
	// so in the send-home line, in the view the player has. Right after the send-home that is the worker walking home, and
	// within a second or two the next worker the camera hands over to, so it shows for six seconds whichever ant is under
	// control, and again whenever the player watches that worker walk home with its piece.
	FString AfterAll;
	FLinearColor Swatch = FLinearColor::Transparent;
	const float NowReal = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	if (const ALineSystem* LS = ALineSystem::Get(this))
	{
		if (D->GetDay() != AfterAllDay)
		{
			AfterAllDay = D->GetDay();
			AfterAllLine = 0;
		}
		for (const FColonyLine& L : LS->GetLines())
		{
			if (L.bWorseAtCommit && L.Number > AfterAllLine)
			{
				AfterAllLine = L.Number;
				AfterAllText = FString::Printf(TEXT("Too big for the %s trail after all"), AFlySystem::GetTrailColourName(L.Number));
				AfterAllSwatch = LS->GetLineColor(L.Number, 0.f);
				AfterAllUntil = NowReal + 6.f;
				UE_LOG(LogLeafline, Log, TEXT("HUD: \"%s\" shown (worker %d sent home)"), *AfterAllText, L.Worker + 1);
			}
			if (Watched && L.Worker == Watched->GetWorkerIndex() && L.bScoutPieceInFlight && L.bWorseAtCommit && Watched->GetAntMovement() &&
				Watched->GetAntMovement()->GetState() == EAntState::Returning)
			{
				AfterAll = FString::Printf(TEXT("Too big for the %s trail after all"), AFlySystem::GetTrailColourName(L.Number));
				Swatch = LS->GetLineColor(L.Number, 0.f);
			}
		}
	}
	if (AfterAll.IsEmpty() && NowReal < AfterAllUntil)
	{
		AfterAll = AfterAllText;
		Swatch = AfterAllSwatch;
	}
	if (!AfterAll.IsEmpty())
	{
		LeafHudLog::Note(TEXT("after-all"), AfterAll);
		DrawTextPanel(AfterAll, CX, Y, Style.CutDanger, SecondaryText(Scale), Scale, 1.f, 900.f, Swatch);
	}
	// With bShiftWalksOn the prompt line says it ("Worker N is walking home. Move to take over."): one line, not two.
	else if (Watched && Watched->GetAntMovement() && Watched->GetAntMovement()->GetState() == EAntState::Returning && BannerTime <= 0.f &&
		!D->IsWatchingReturning(Watched))
	{
		LeafHudLog::Note(TEXT("heads-home"), FString::Printf(TEXT("Worker %d heads home with its piece"), Watched->GetWorkerIndex() + 1));
		DrawTextPanel(FString::Printf(TEXT("Worker %d heads home with its piece"), Watched->GetWorkerIndex() + 1), CX, Y, TextColor,
			SecondaryText(Scale), Scale);
	}
	if (BannerTime <= 0.f) return;
	BannerTime = FMath::Max(0.f, BannerTime - Dt);
	// The prize carrier's Grip! shows through the banner (a gust does not wait for it): the banner yields while it shows.
	if (LeafHintQueue::IsUrgentShowing()) return;
	LeafHudLog::Note(TEXT("banner"), BannerTitle.IsEmpty() ? BannerLine : BannerTitle + TEXT(" / ") + BannerLine);
	const float A = FMath::Clamp(BannerTime / 0.6f, 0.f, 1.f);
	UFont* Font = GEngine->GetMediumFont();
	const float TitleH = BannerTitle.IsEmpty() ? 0.f : (Style.PrimaryHeight + Style.Gap) * Scale;
	const float W = FMath::Max(float(MeasureText(BannerTitle, Font, PrimaryText(Scale)).X),
		float(MeasureText(BannerLine, Font, SecondaryText(Scale)).X));
	DrawPanel(CX - W * 0.5f, Y, W, TitleH + Style.SecondaryHeight * Scale, Scale, A);
	if (!BannerTitle.IsEmpty()) DrawTextCentered(BannerTitle, CX, Y, FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, A), PrimaryText(Scale), Font);
	DrawTextCentered(BannerLine, CX, Y + TitleH, FLinearColor(TextColor.R, TextColor.G, TextColor.B, A), SecondaryText(Scale), Font);
}

namespace
{
	/** A stretch of prompt text, or the icons of one button token. */
	struct FKeyRun
	{
		FString Text;
		TArray<UTexture2D*> Icons;
	};

	/** Width over height of an icon (the icons are cropped to the key's shape, so wide keys are wide). */
	float IconAspect(const UTexture2D* T)
	{
		return T && T->GetSizeY() > 0 ? float(T->GetSizeX()) / float(T->GetSizeY()) : 1.f;
	}

	/** "Hold {Cut}: cut" -> "Hold ", [E][LMB], ": cut". Unknown tokens stay as text; missing icons fall back to key names. */
	void SplitKeyRuns(const FString& Text, bool bPad, TArray<FKeyRun>& Out)
	{
		FString Cur;
		int32 i = 0;
		while (i < Text.Len())
		{
			const int32 Close = Text[i] == TEXT('{') ? Text.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, i) : INDEX_NONE;
			if (Close == INDEX_NONE)
			{
				Cur.AppendChar(Text[i++]);
				continue;
			}
			const FString Token = Text.Mid(i + 1, Close - i - 1);
			i = Close + 1;
			if (Token.Equals(TEXT("orclick"), ESearchCase::IgnoreCase))
			{
				if (!bPad) Cur += TEXT(" or click");
				continue;
			}
			TArray<FString> Names;
			FString Fallback;
			if (!LeafPrompts::Expand(Token, bPad, Names, Fallback))
			{
				Cur += Token;
				continue;
			}
			TArray<UTexture2D*> Icons;
			for (const FString& N : Names)
			{
				UTexture2D* T = LeafPrompts::Get(N);
				if (!T)
				{
					Icons.Reset();
					break;
				}
				Icons.Add(T);
			}
			if (Icons.Num() == 0)
			{
				Cur += Fallback;
				continue;
			}
			if (!Cur.IsEmpty()) Out.Add({ Cur, {} });
			Cur.Reset();
			Out.Add({ FString(), Icons });
		}
		if (!Cur.IsEmpty()) Out.Add({ Cur, {} });
	}
}

bool ALeaflineHUD::UsingPad() const
{
	if (LeafDebug::ForcePadIcons >= 0) return LeafDebug::ForcePadIcons == 1;
	const ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	return PC && PC->IsUsingGamepad();
}

FVector2D ALeaflineHUD::MeasureText(const FString& Text, UFont* Font, float TextScale) const
{
	if (!Text.Contains(TEXT("{"))) return MeasureCrisp(Text, Font, TextScale);
	TArray<FKeyRun> Runs;
	SplitKeyRuns(Text, UsingPad(), Runs);
	const float LineH = MeasureCrisp(TEXT("Ag"), Font, TextScale).Y;
	const float IconH = LineH * 1.4f;
	float W = 0.f;
	bool bIcons = false;
	for (const FKeyRun& R : Runs)
	{
		if (R.Icons.Num() == 0)
		{
			W += MeasureCrisp(R.Text, Font, TextScale).X;
			continue;
		}
		bIcons = true;
		W += 0.2f * IconH + (R.Icons.Num() - 1) * 0.08f * IconH;
		for (const UTexture2D* T : R.Icons) W += IconH * IconAspect(T);
	}
	// A row with icons is as tall as the icons; DrawTextAt centres the text on them.
	return FVector2D(W, bIcons ? IconH : LineH);
}

void ALeaflineHUD::DrawTextAt(const FString& Text, float X, float Y, const FLinearColor& Color, float TextScale, UFont* Font)
{
	if (!Text.Contains(TEXT("{")))
	{
		DrawCrisp(Canvas, Text, Color, X, Y, Font, TextScale);
		return;
	}
	TArray<FKeyRun> Runs;
	SplitKeyRuns(Text, UsingPad(), Runs);
	const float LineH = MeasureCrisp(TEXT("Ag"), Font, TextScale).Y;
	const float IconH = LineH * 1.4f;
	bool bIcons = false;
	for (const FKeyRun& R : Runs) bIcons |= R.Icons.Num() > 0;
	const float TextY = bIcons ? Y + 0.5f * (IconH - LineH) : Y;
	for (const FKeyRun& R : Runs)
	{
		if (R.Icons.Num() == 0)
		{
			DrawCrisp(Canvas, R.Text, Color, X, TextY, Font, TextScale);
			X += MeasureCrisp(R.Text, Font, TextScale).X;
			continue;
		}
		X += 0.1f * IconH;
		for (int32 k = 0; k < R.Icons.Num(); ++k)
		{
			if (UTexture2D* T = R.Icons[k])
			{
				FCanvasTileItem Tile(FVector2D(X, Y), T->GetResource(), FVector2D(IconH * IconAspect(T), IconH), FLinearColor(1.f, 1.f, 1.f, Color.A));
				Tile.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Tile);
			}
			X += IconH * IconAspect(R.Icons[k]) + (k + 1 < R.Icons.Num() ? 0.08f * IconH : 0.f);
		}
		X += 0.1f * IconH;
	}
}

void ALeaflineHUD::DrawTextCentered(const FString& Text, float CenterX, float Y, const FLinearColor& Color, float TextScale, UFont* Font)
{
	const FVector2D Size = MeasureText(Text, Font, TextScale);
	DrawTextAt(Text, CenterX - Size.X * 0.5f, Y, Color, TextScale, Font);
}

float ALeaflineHUD::SecondaryText(float Scale) const
{
	return ScaleForHeight(Style.SecondaryHeight * Scale);
}

float ALeaflineHUD::PrimaryText(float Scale) const
{
	return ScaleForHeight(Style.PrimaryHeight * Scale);
}

void ALeaflineHUD::DrawPanel(float X, float Y, float W, float H, float Scale, float Alpha, LeafSkin::EKind Kind)
{
	FLinearColor C = Style.Panel;
	C.A *= Alpha;
	const float P = Style.Padding * Scale;
	// A Group panel centred within 15% of the screen width of the screen centre (colony counter, banners) uses the
	// skin's Panel_GroupCenter when it has one.
	const LeafSkin::FImage* Image = nullptr;
	if (Kind == LeafSkin::EKind::Group && FMath::Abs(X + W * 0.5f - Canvas->ClipX * 0.5f) <= 0.15f * Canvas->ClipX)
	{
		Image = LeafSkin::Get(LeafSkin::EKind::GroupCenter);
	}
	if (!Image) Image = LeafSkin::Get(Kind);
	if (Image)
	{
		DrawNineSlice(*Image, X - P, Y - P, W + 2.f * P, H + 2.f * P, Scale, Alpha);
		return;
	}
	DrawRect(C, X - P, Y - P, W + 2.f * P, H + 2.f * P);
}

void ALeaflineHUD::DrawTrackOutline(float X, float Y, float W, float H, float Scale, float Alpha)
{
	if (!LeafSkin::Get(LeafSkin::EKind::Group) && !LeafSkin::Get(LeafSkin::EKind::GroupCenter)) return;
	// The skin's light green (her panel outline, about #A7B67F) at low alpha, one pixel up to 1440p, outside the track so
	// it never covers the fill.
	FLinearColor C = FLinearColor::FromSRGBColor(FColor(167, 182, 127));
	C.A = 0.6f * Alpha;
	const float T = FMath::Max(1.f, FMath::RoundToFloat(Scale * 0.75f));
	const float L = FMath::RoundToFloat(X), Tp = FMath::RoundToFloat(Y), R = FMath::RoundToFloat(X + W), B = FMath::RoundToFloat(Y + H);
	DrawRect(C, L - T, Tp - T, R - L + 2.f * T, T);
	DrawRect(C, L - T, B, R - L + 2.f * T, T);
	DrawRect(C, L - T, Tp, T, B - Tp);
	DrawRect(C, R, Tp, T, B - Tp);
}

void ALeaflineHUD::DrawNineSlice(const LeafSkin::FImage& Image, float X, float Y, float W, float H, float Scale, float Alpha)
{
	if (!Canvas || !Image.Texture || Image.Size.X <= 0 || Image.Size.Y <= 0) return;
	// mirror_right: a panel centred right of the screen centre is drawn flipped left to right, its left and right margins
	// (and outsets) swapped with the image, so the nine slices still line up.
	const bool bFlip = Image.bMirrorRight && X + W * 0.5f > Canvas->ClipX * 0.5f;
	// outset: the image reaches further outside the panel (1080p pixels, scaled).
	const float OL = (bFlip ? Image.OutsetR : Image.OutsetL) * Scale, OR = (bFlip ? Image.OutsetL : Image.OutsetR) * Scale;
	const float L = FMath::RoundToFloat(X - OL), T = FMath::RoundToFloat(Y - Image.OutsetT * Scale);
	const float R = FMath::RoundToFloat(X + W + OR), B = FMath::RoundToFloat(Y + H + Image.OutsetB * Scale);
	if (R - L < 1.f || B - T < 1.f) return;
	// Corners keep their painted size (image pixels / pixels per 1080p pixel, times the screen scale), rounded to whole
	// pixels; a panel smaller than its corners squeezes them to fit.
	const float K = Scale / FMath::Max(Image.PixelsPerDesign, 0.01f);
	const int32 ML = bFlip ? Image.Right : Image.Left, MR = bFlip ? Image.Left : Image.Right;
	float CL = FMath::RoundToFloat(ML * K), CR = FMath::RoundToFloat(MR * K);
	float CT = FMath::RoundToFloat(Image.Top * K), CB = FMath::RoundToFloat(Image.Bottom * K);
	if (CL + CR > R - L)
	{
		const float F = (R - L) / (CL + CR);
		CL = FMath::FloorToFloat(CL * F);
		CR = FMath::FloorToFloat(CR * F);
	}
	if (CT + CB > B - T)
	{
		const float F = (B - T) / (CT + CB);
		CT = FMath::FloorToFloat(CT * F);
		CB = FMath::FloorToFloat(CB * F);
	}
	const float Xs[4] = { L, L + CL, R - CR, R };
	const float Ys[4] = { T, T + CT, B - CB, B };
	const float U1 = float(Image.Left) / Image.Size.X, U2 = 1.f - float(Image.Right) / Image.Size.X;
	const float Us[4] = { bFlip ? 1.f : 0.f, bFlip ? U2 : U1, bFlip ? U1 : U2, bFlip ? 0.f : 1.f };
	const float Vs[4] = { 0.f, float(Image.Top) / Image.Size.Y, 1.f - float(Image.Bottom) / Image.Size.Y, 1.f };
	const FLinearColor Tint(1.f, 1.f, 1.f, Alpha * Image.Opacity);
	for (int32 j = 0; j < 3; ++j)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const float PW = Xs[i + 1] - Xs[i], PH = Ys[j + 1] - Ys[j];
			if (PW <= 0.f || PH <= 0.f) continue;
			FCanvasTileItem Tile(FVector2D(Xs[i], Ys[j]), Image.Texture->GetResource(), FVector2D(PW, PH),
				FVector2D(Us[i], Vs[j]), FVector2D(Us[i + 1], Vs[j + 1]), Tint);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}
}

void ALeaflineHUD::DrawButtonBack(float X, float Y, float W, float H, float Scale, bool bSelected)
{
	if (const LeafSkin::FImage* Image = LeafSkin::Get(bSelected ? LeafSkin::EKind::ButtonSelected : LeafSkin::EKind::ButtonIdle))
	{
		DrawNineSlice(*Image, X, Y, W, H, Scale, 1.f);
		return;
	}
	if (bSelected) DrawRect(Style.Selection, X, Y, W, H);
}

TArray<FString> ALeaflineHUD::WrapText(const FString& Text, float Width, float TextScale) const
{
	TArray<FString> Rows;
	FString Row, Spaces;
	int32 Start = 0;
	while (Start < Text.Len())
	{
		const int32 Space = Text.Find(TEXT(" "), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
		const int32 End = Space == INDEX_NONE ? Text.Len() : Space;
		const FString Word = Text.Mid(Start, End - Start);
		if (!Word.IsEmpty())
		{
			const FString Next = Row.IsEmpty() ? Word : Row + Spaces + Word;
			if (!Row.IsEmpty() && MeasureText(Next, GEngine->GetMediumFont(), TextScale).X > Width)
			{
				Rows.Add(Row);
				Row = Word;
			}
			else Row = Next;
			Spaces = TEXT(" ");
		}
		else Spaces += TEXT(" ");
		Start = End + 1;
	}
	if (!Row.IsEmpty()) Rows.Add(Row);
	return Rows;
}

float ALeaflineHUD::DrawWrappedText(const FString& Text, float CX, float Y, float Width,
	const FLinearColor& Color, float TextScale, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const TArray<FString> Rows = WrapText(Text, Width, TextScale);
	const float Start = Y;
	for (const FString& Row : Rows)
	{
		DrawTextCentered(Row, CX, Y, Color, TextScale, Font);
		Y += MeasureText(Row, Font, TextScale).Y + Style.Gap * Scale;
	}
	return Rows.Num() > 0 ? Y - Start - Style.Gap * Scale : 0.f;
}

float ALeaflineHUD::WrappedHeight(const FString& Text, float Width, float TextScale, float Scale) const
{
	// What DrawWrappedText returns for the same text, without drawing it.
	UFont* Font = GEngine->GetMediumFont();
	const TArray<FString> Rows = WrapText(Text, Width, TextScale);
	float H = 0.f;
	for (const FString& Row : Rows) H += MeasureText(Row, Font, TextScale).Y;
	return Rows.Num() > 0 ? H + (Rows.Num() - 1) * Style.Gap * Scale : 0.f;
}

void ALeaflineHUD::DrawTextPanel(const FString& Text, float CX, float Y, const FLinearColor& Color,
	float TextScale, float Scale, float Alpha, float MaxWidth, const FLinearColor& Swatch)
{
	UFont* Font = GEngine->GetMediumFont();
	// A trail's swatch takes a column left of the text (the rows wrap narrower by as much).
	const float SwW = Swatch.A > 0.f ? (16.f + 8.f) * Scale : 0.f;
	const float Limit = FMath::Min(MaxWidth * Scale, Canvas->ClipX - 2.f * (Style.Edge + Style.Padding) * Scale) - SwW;
	const TArray<FString> Rows = WrapText(Text, Limit, TextScale);
	float W = 0.f, H = 0.f;
	for (const FString& Row : Rows)
	{
		const FVector2D Size = MeasureText(Row, Font, TextScale);
		W = FMath::Max(W, float(Size.X));
		H += Size.Y + Style.Gap * Scale;
	}
	if (Rows.Num() == 0) return;
	H -= Style.Gap * Scale;
	DrawPanel(CX - (W + SwW) * 0.5f, Y, W + SwW, H, Scale, Alpha, LeafSkin::EKind::Tag);
	if (SwW > 0.f) DrawTrailSwatch(Swatch, CX - (W + SwW) * 0.5f, Y + 0.5f * MeasureText(Rows[0], Font, TextScale).Y, Scale, Alpha);
	const float TX = CX + 0.5f * SwW;
	for (const FString& Row : Rows)
	{
		DrawTextCentered(Row, TX, Y, Color, TextScale, Font);
		Y += MeasureText(Row, Font, TextScale).Y + Style.Gap * Scale;
	}
}

void ALeaflineHUD::DrawTrailSwatch(const FLinearColor& Color, float X, float CY, float Scale, float Alpha)
{
	// A filled square in the trail's own colour (owner, 28 Nov: "how do I know which trail is 1?"), edged so the blue reads
	// on the dark panel.
	const float Sw = 16.f * Scale, SwY = CY - 0.5f * Sw, SwT = Style.Stroke * Scale;
	DrawRect(FLinearColor(Color.R, Color.G, Color.B, Alpha), X, SwY, Sw, Sw);
	const FLinearColor Edge(TextColor.R, TextColor.G, TextColor.B, 0.5f * Alpha);
	DrawRect(Edge, X - SwT, SwY - SwT, Sw + 2.f * SwT, SwT);
	DrawRect(Edge, X - SwT, SwY + Sw, Sw + 2.f * SwT, SwT);
	DrawRect(Edge, X - SwT, SwY, SwT, Sw);
	DrawRect(Edge, X + Sw, SwY, SwT, Sw);
}

void ALeaflineHUD::DrawArc(float CX, float CY, float Radius, float From01, float To01, const FLinearColor& Color, float Thickness)
{
	const int32 Segs = FMath::Max(2, FMath::CeilToInt((To01 - From01) * 64.f));
	for (int32 i = 0; i < Segs; ++i)
	{
		const float A0 = 2.f * PI * FMath::Lerp(From01, To01, float(i) / Segs) - 0.5f * PI;
		const float A1 = 2.f * PI * FMath::Lerp(From01, To01, float(i + 1) / Segs) - 0.5f * PI;
		DrawLine(CX + FMath::Cos(A0) * Radius, CY + FMath::Sin(A0) * Radius, CX + FMath::Cos(A1) * Radius, CY + FMath::Sin(A1) * Radius, Color, Thickness);
	}
}

void ALeaflineHUD::DrawStamina(const AAntPawn* Ant, float Scale, float Dt)
{
	const UAntMovementComponent* M = Ant->GetAntMovement();
	if (!M) return;
	const float Stamina = M->GetStamina();
	StaminaShown = FMath::FInterpTo(StaminaShown, Stamina, Dt, 12.f);
	const bool bActive = Stamina < 0.999f;
	StaminaAlpha = FMath::FInterpTo(StaminaAlpha, bActive ? 1.f : 0.f, Dt, bActive ? 10.f : 2.f);
	if (StaminaAlpha < 0.01f) return;
	const float W = 280.f * Scale, H = Style.Bar * Scale;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float BarY = Canvas->ClipY - (Style.Edge + Style.Padding + Style.Bar) * Scale;
	const float Y = BarY - Style.Row * Scale;
	FLinearColor Fill = M->IsSprintLocked() ? StaminaLockedColor : StaminaColor;
	Fill.A *= StaminaAlpha;
	DrawPanel(X, Y, W, (Style.Row + Style.Bar) * Scale, Scale, StaminaAlpha);
	DrawTextAt(M->IsSprintLocked() ? TEXT("Stamina: recovering") : TEXT("Stamina"), X, Y,
		FLinearColor(TextColor.R, TextColor.G, TextColor.B, StaminaAlpha), SecondaryText(Scale), GEngine->GetMediumFont());
	FLinearColor Track = Style.Track;
	Track.A *= StaminaAlpha;
	DrawRect(Track, X, BarY, W, H);
	DrawRect(Fill, X, BarY, W * FMath::Clamp(StaminaShown, 0.f, 1.f), H);
	DrawTrackOutline(X, BarY, W, H, Scale, StaminaAlpha);
}

void ALeaflineHUD::SampleExposure(const UAntMovementComponent* M, const AWindSystem* Wind)
{
	// Once a frame, whoever asks first (the edge warnings, then the panel): five samples a second of a march through the field.
	if (ExposureFrame == GFrameCounter) return;
	ExposureFrame = GFrameCounter;
	ExposureTimer -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (M && Wind && ExposureTimer <= 0.f)
	{
		ExposureTimer = 0.2f;
		ExposureShown = Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal());
		const ATreeActor* KnotTree = ATreeActor::Get(this);
		bKnotShown = KnotTree && KnotTree->FindKnotAt(M->GetSurfacePosition()) != INDEX_NONE;
	}
}

void ALeaflineHUD::DrawDayInfo(const ADayDirector* D, float Scale)
{
	if (GHudIcons)
	{
		DrawDayPanelIcons(D, Scale);
		if (const AWindSystem* Wind = D->GetWind()) DrawWindIcons(D, Wind, Scale);
		return;
	}
	UFont* Font = GEngine->GetMediumFont();
	const float X = (Style.Edge + Style.Padding) * Scale, Y = X;
	const FString Title = D->GetTreeName().IsEmpty() ? FString::Printf(TEXT("Day %d"), D->GetDay())
		: FString::Printf(TEXT("Day %d: %s"), D->GetDay(), *D->GetTreeName());
	const float Cell = 140.f * Scale;
	const float W = FMath::Max(FMath::Max(440.f * Scale, D->NumWorkers() * Cell), float(MeasureText(Title, Font, PrimaryText(Scale)).X));
	DrawPanel(X, Y, W, 128.f * Scale, Scale);
	DrawTextAt(Title, X, Y, TextColor, PrimaryText(Scale), Font);
	const float PY = Y + 44.f * Scale, Pip = 14.f * Scale;
	for (int32 i = 0; i < D->NumWorkers(); ++i)
	{
		const float PX = X + i * Cell;
		const EWorkerState State = D->GetWorkerState(i);
		FLinearColor C = TextColor;
		const TCHAR* Label = TEXT("Ready");
		switch (State)
		{
		case EWorkerState::Waiting: break;
		case EWorkerState::Out: C = AccentColor; Label = TEXT("Out"); break;
		case EWorkerState::Returning: C = Style.Rich; Label = TEXT("Returning"); break;
		case EWorkerState::Home: C = Style.Home; Label = TEXT("Home"); break;
		case EWorkerState::BlownOff: C = StaminaLockedColor; Label = TEXT("Blown off"); break;
		}
		// Outline = ready, solid = out, inset = returning, underline = home, cross = blown off.
		const float T = Style.Stroke * Scale, MidY = PY + 10.f * Scale;
		if (State == EWorkerState::Out) DrawRect(C, PX, MidY - Pip * 0.5f, Pip, Pip);
		else if (State == EWorkerState::Home) DrawRect(C, PX, MidY + Pip * 0.5f - T, Pip, T);
		else if (State == EWorkerState::BlownOff)
		{
			DrawLine(PX, MidY - Pip * 0.5f, PX + Pip, MidY + Pip * 0.5f, C, T);
			DrawLine(PX, MidY + Pip * 0.5f, PX + Pip, MidY - Pip * 0.5f, C, T);
		}
		else
		{
			if (LeafSkin::Get(LeafSkin::EKind::Group) || LeafSkin::Get(LeafSkin::EKind::GroupCenter))
			{
				// Over a skin image the hollow cannot be painted in the panel colour: the outline as four strokes.
				const float PY0 = MidY - Pip * 0.5f;
				DrawRect(C, PX, PY0, Pip, T);
				DrawRect(C, PX, PY0 + Pip - T, Pip, T);
				DrawRect(C, PX, PY0 + T, T, Pip - 2.f * T);
				DrawRect(C, PX + Pip - T, PY0 + T, T, Pip - 2.f * T);
			}
			else
			{
				DrawRect(C, PX, MidY - Pip * 0.5f, Pip, Pip);
				DrawRect(Style.Panel, PX + T, MidY - Pip * 0.5f + T, Pip - 2.f * T, Pip - 2.f * T);
			}
			if (State == EWorkerState::Returning) DrawRect(C, PX + 5.f * Scale, MidY - 2.f * Scale, 4.f * Scale, 4.f * Scale);
		}
		DrawTextAt(FString::Printf(TEXT("%d %s"), i + 1, Label), PX + Pip + 6.f * Scale, PY, C, SecondaryText(Scale), Font);
	}
	DrawShiftTag(D, X + W, PY, Scale);
	if (const AAntPawn* Ant = Cast<AAntPawn>(GetOwningPawn())) DrawCarry(Ant, Scale);
	// U1: the lean wind panel (FDayTuning::bLeanWindPanel).
	if (D->Tuning.bLeanWindPanel)
	{
		if (const AWindSystem* LeanWind = D->GetWind()) DrawWindLean(D, LeanWind, Scale, false);
		return;
	}
	// Wind gauge, top right.
	if (const AWindSystem* Wind = D->GetWind())
	{
		const float GW = 260.f * Scale, GH = Style.Bar * Scale;
		const float GX = Canvas->ClipX - (Style.Edge + Style.Padding) * Scale - GW, GY = 90.f * Scale;
		const ALeaflinePlayerController* WindPC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
		const bool bMap = WindPC && WindPC->IsWindMapShown();
		// The bird's line (World/BirdSystem.*): only while it circles or dives in a shift; otherwise the panel is as before.
		const ABirdSystem* Bird = D->GetPhase() == EDayPhase::Shift ? ABirdSystem::Get(this) : nullptr;
		// Also "gone for the day" after a puffball burst (N2), for the rest of the shift.
		const bool bBirdLine = Bird && (Bird->IsPresent() || Bird->IsGoneForDay());
		// How exposed the ant's spot is: the lee side of the trunk or a limb shelters it. Sampled before the panel,
		// which fits the rows drawn below.
		const APlayerController* PC = GetOwningPlayerController();
		const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		SampleExposure(M, Wind);
		const float Top = (Style.Edge + Style.Padding) * Scale, LineH = MeasureText(TEXT("Ag"), Font, SecondaryText(Scale)).Y;
		const float RowY = GY + GH + Style.Gap * Scale, LY = RowY + Style.Row * Scale;
		const FString MapHint = TEXT("Hold {Cycle}: wind map");
		float Bottom = GY + GH;
		if (M && ExposureShown >= 0.f) Bottom = RowY + LineH;
		if (M && D->GetPhase() == EDayPhase::Shift)
		{
			Bottom = bMap ? LY + 3.f * Style.Row * Scale + LineH : LY + MeasureText(MapHint, Font, SecondaryText(Scale)).Y;
			if (bBirdLine) Bottom = LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f) * Scale + LineH;
		}
		// Flies (World/FlySystem.*): a row per swarm on a trail, in that trail's colour, below the bird's line.
		TArray<FFlyRowLine> FlyLines;
		const ALineSystem* Lines = D->GetLineSystem();
		const AFlySystem* Flies = D->GetPhase() == EDayPhase::Shift && Lines ? AFlySystem::Get(this) : nullptr;
		if (Flies && M) BuildFlyRowLines(Flies, Lines, Cast<AAntPawn>(GetOwningPawn()), [&](const FString& T) { return (float)MeasureText(T, Font, SecondaryText(Scale)).X; }, GW, FlyLines);
		const float FlyY = LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f + (bBirdLine ? Style.Row : 0.f)) * Scale;
		if (FlyLines.Num() > 0) Bottom = FlyY + (FlyLines.Num() - 1) * Style.Row * Scale + LineH;
		DrawPanel(GX - 42.f * Scale, Top, GW + 42.f * Scale, Bottom - Top, Scale);
		const EWindPhase Ph = Wind->GetPhase();
		const TCHAR* Label = Ph == EWindPhase::Calm ? TEXT("Wind: calm") : Ph == EWindPhase::Warning ? TEXT("Wind: gust coming")
			: Ph == EWindPhase::Falling ? TEXT("Wind: easing") : TEXT("Wind: GUST");
		const FLinearColor C = Wind->IsGustActive() ? StaminaLockedColor : (Ph == EWindPhase::Warning ? Style.Warning : TextColor);
		DrawTextAt(Label, GX, (Style.Edge + Style.Padding) * Scale, C, SecondaryText(Scale), Font);
		DrawRect(Style.Track, GX, GY, GW, GH);
		DrawRect(C, GX, GY, GW * FMath::Clamp(Wind->GetStrength(), 0.f, 1.f), GH);
		DrawTrackOutline(GX, GY, GW, GH, Scale);

		// Which way it blows, as seen from the camera: up on screen is away from you.
		if (PC && PC->PlayerCameraManager)
		{
			FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
			F.Z = 0.0;
			F = F.GetSafeNormal();
			const FVector R(-F.Y, F.X, 0.0);
			const FVector WindDir = Wind->GetDirection().GetSafeNormal2D();
			FVector2D V(FVector::DotProduct(WindDir, R), -FVector::DotProduct(WindDir, F));
			if (!F.IsNearlyZero() && !V.IsNearlyZero())
			{
				V.Normalize();
				const float AR = 13.f * Scale;
				const FVector2D Ctr(GX - 30.f * Scale, GY + GH * 0.5f);
				const FVector2D Tip = Ctr + V * AR, Tail = Ctr - V * AR;
				const FVector2D Side(-V.Y, V.X);
				const float T = Style.Stroke * Scale;
				DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, C, T);
				const FVector2D H1 = Tip - V * (AR * 0.6f) + Side * (AR * 0.45f), H2 = Tip - V * (AR * 0.6f) - Side * (AR * 0.45f);
				DrawLine(Tip.X, Tip.Y, H1.X, H1.Y, C, T);
				DrawLine(Tip.X, Tip.Y, H2.X, H2.Y, C, T);
			}
		}

		if (M && ExposureShown >= 0.f)
		{
			const bool bSheltered = ExposureShown < Style.ShelteredBelow, bPartly = ExposureShown < Style.PartlyBelow;
			const FLinearColor EC = bSheltered ? Style.Sheltered : (bPartly ? Style.Partly : StaminaLockedColor);
			const TCHAR* EL = bKnotShown ? LeafKnotWords::SafeYou
				: bSheltered ? TEXT("You're sheltered") : (bPartly ? TEXT("You're partly exposed") : TEXT("You're exposed"));
			DrawTextAt(EL, GX, RowY, EC, SecondaryText(Scale), Font);
		}
		// The wind map (hold Tab / LB): its legend while shown, otherwise a quiet reminder that it exists (in play only:
		// in the harvest Tab steps the views).
		if (M && D->GetPhase() == EDayPhase::Shift)
		{
			if (bMap)
			{
				DrawCrisp(Canvas, TEXT("Wind map"), TextColor, GX, LY, Font, SecondaryText(Scale));
				DrawCrisp(Canvas, TEXT("Green: sheltered"), Style.Sheltered, GX, LY + Style.Row * Scale, Font, SecondaryText(Scale));
				DrawCrisp(Canvas, TEXT("Amber: partly exposed"), Style.Partly, GX, LY + 2.f * Style.Row * Scale, Font, SecondaryText(Scale));
				DrawCrisp(Canvas, TEXT("Red: exposed"), StaminaLockedColor, GX, LY + 3.f * Style.Row * Scale, Font, SecondaryText(Scale));
			}
			else
			{
				DrawTextAt(MapHint, GX, LY, Style.Muted, SecondaryText(Scale), Font);
			}
			if (bBirdLine)
			{
				// Plain text colour: green, amber and red in this panel mean exposure.
				// While it circles over the colony's old lines, which part of the tree (the band of the watched boughs).
				FString BirdText = Bird->IsGoneForDay() ? TEXT("Bird gone for the day") : Bird->IsDiving() ? TEXT("Bird diving!") : TEXT("Bird circling");
				const int32 Band = Bird->IsGoneForDay() || Bird->IsDiving() || !M ? -1 : Bird->GetHuntBandFor(M->GetSurfacePosition());
				if (Band >= 0)
				{
					BirdText = FString::Printf(TEXT("Bird %s"), BirdBandWords(Band));
				}
				// O3: the nearest whole puffball while it circles, as in the icon version (Leaf.Tune bird bPuffballPointer).
				FVector PuffTop;
				float PuffDist = 0.f;
				if (M && !Bird->IsPuffShotOn() && !Bird->IsGoneForDay() && !Bird->IsDiving() && Bird->ShouldPointToPuffball() && Bird->GetNearestWholePuffball(M->GetSurfacePosition(), PuffTop, PuffDist))
				{
					const FString Puff = FString::Printf(TEXT("Puffball %d m"), FMath::Max(1, FMath::RoundToInt(PuffDist / 100.f)));
					BirdText += TEXT("  -  ") + Puff;
				}
				DrawTextAt(BirdText, GX, LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f) * Scale, TextColor, SecondaryText(Scale), Font);
			}
			for (int32 k = 0; k < FlyLines.Num(); ++k)
			{
				const float RY = FlyY + k * Style.Row * Scale;
				if (FlyLines[k].Swatch.A > 0.f) DrawRect(FlyLines[k].Swatch, GX - 30.f * Scale, RY + 0.5f * LineH - 7.f * Scale, 14.f * Scale, 14.f * Scale);
				DrawTextAt(FlyLines[k].Text, GX, RY, FlyLines[k].Color, SecondaryText(Scale), Font);
			}
		}
	}
}

namespace
{
	/** The piece's value multiplier as shown beside its weight ("\u00D71.6"): the leaf's Richness, as the haul uses it
	 *  (AAntPawn::GetCarriedValue), so weight times it is the "+N" on arrival. Hidden when it rounds to \u00D71.0. */
	bool ShowsMultiplier(float Richness) { return FMath::RoundToInt(Richness * 10.f) > 10; }
	FString MultiplierText(float Richness) { return FString::Printf(TEXT("\u00D7%.1f"), Richness); }
	/** The multiplier beside the carry read-out's number: a little smaller than the HUD's secondary text. */
	float MultiplierTextScale(float Scale) { return ScaleForHeight(Style.SecondaryHeight * 0.85f * Scale); }
}

void ALeaflineHUD::DrawCarry(const AAntPawn* Ant, float Scale)
{
	if (GHudIcons)
	{
		DrawCarryIcons(Ant, Scale);
		return;
	}
	// The day panel's third row, from its left edge; the size bar as wide as the panel (440 at least, as in DrawDayInfo).
	const float X = (Style.Edge + Style.Padding) * Scale, Y = (Style.Edge + Style.Padding + 84.f) * Scale;
	const FString CarryText = Ant->IsCarrying() ? FString::Printf(TEXT("Carrying %.1f"), Ant->GetCarriedMass()) : FString(TEXT("Carrying nothing"));
	DrawTextAt(CarryText, X, Y, TextColor, SecondaryText(Scale), GEngine->GetMediumFont());
	float MX = X + MeasureText(CarryText, GEngine->GetMediumFont(), SecondaryText(Scale)).X + 6.f * Scale;
	// The leaf's multiplier (richness, clean cut) as before; W1's prize multiplier after it, in the prize's pale colour.
	if (Ant->IsCarrying() && ShowsMultiplier(Ant->GetCarriedValueMultiplier(false)))
	{
		const FString Mul = MultiplierText(Ant->GetCarriedValueMultiplier(false));
		DrawTextAt(Mul, MX, Y + 2.f * Scale, Style.Rich, MultiplierTextScale(Scale), GEngine->GetMediumFont());
		MX += MeasureText(Mul, GEngine->GetMediumFont(), MultiplierTextScale(Scale)).X + 6.f * Scale;
	}
	const bool bPrize = Ant->IsCarryingPrize();
	if (bPrize) DrawTextAt(PrizeTag(Ant->GetPrizeMultiplier()), MX, Y + 2.f * Scale, PrizePale, MultiplierTextScale(Scale), GEngine->GetMediumFont());
	const float W = 440.f * Scale, H = Style.Bar * Scale, BY = Y + Style.Row * Scale;
	DrawRect(Style.Track, X, BY, W, H);
	// W1: the prize rim, a pale edge round the piece's bar.
	if (bPrize) DrawRect(PrizePale, X - 2.f * Scale, BY - 2.f * Scale, W * FMath::Clamp(Ant->GetCarriedSize(), 0.f, 1.f) + 4.f * Scale, H + 4.f * Scale);
	if (Ant->IsCarrying()) DrawRect(Style.Leaf, X, BY, W * FMath::Clamp(Ant->GetCarriedSize(), 0.f, 1.f), H);
	DrawTrackOutline(X, BY, W, H, Scale);
}

void ALeaflineHUD::DrawCutArc(const AAntPawn* Ant, float Scale)
{
	if (!Ant->IsCutting()) return;
	const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f;
	const float R = 60.f * Scale;
	const float Size = Ant->GetCutSize();
	// The arc is coloured by the wind risk of each size: safe, risky, or blown off by a full gust on an exposed route.
	const AWindSystem* Wind = AWindSystem::Get(this);
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	const float GripMul = GI ? GI->GetGripMultiplier() : 1.f;
	// R1 (Leaf.Tune cut bRouteRisk): judged on the scout's trail home and its line's leaves instead (World/RouteRisk.h).
	const bool bRoute = Ant->IsRouteRiskOn() && Ant->GetCuttingLeaf() != INDEX_NONE;
	// bRouteRiskAmber off (the fallback): amber shows red, as "Too big for a gust".
	const ADayDirector* RouteDir = ADayDirector::Get(this);
	const bool bAmber = !RouteDir || RouteDir->CleanCut.bRouteRiskAmber;
	auto RouteColor = [&](const RouteRisk::FJudgement& J)
	{
		// P2/R1: with amber a piece over R 1 waits for the route search ("..."); neutral until then.
		if (J.bSearching && bAmber && J.Ratio >= 1.f) return Style.Muted;
		return J.Label == RouteRisk::ELabel::TooBig ? Style.CutDanger
			: (J.Label == RouteRisk::ELabel::ThisTrail ? (bAmber ? Style.Warning : Style.CutDanger) : Style.CutSafe);
	};
	auto RiskColor = [&](float S, float& OutRatio)
	{
		if (bRoute) return RouteColor(Ant->JudgeRoute(Ant->GetCuttingLeaf(), S, true, false, 4.0));
		OutRatio = Wind ? Wind->PredictRiskRatio(Ant->DiameterForSize(S), GripMul) : 0.f;
		const float Risky = Wind ? Wind->Tuning.RiskyRatio : 0.6f;
		if (OutRatio >= 1.f) return Style.CutDanger;
		if (OutRatio >= Risky) return Style.Warning;
		return Style.CutSafe;
	};
	DrawArc(CX, CY, R, 0.f, Ant->GetCutCap(), Style.Track, Style.Bar * Scale);
	// O5: the size where the piece stops being safe in any gust (ratio 1 at today's full gust on exposed bark, with this
	// ant's grip: the same ratio the label's green or red comes from), marked on the arc from the cut's first frame; the
	// track before it green, beyond it red. SafeMark < 0: safe up to the cap (no mark); 0: never safe.
	const float Cap = Ant->GetCutCap();
	const bool bMarkOn = RouteDir && RouteDir->CleanCut.bCutSafeMark && Wind;
	float SafeMark = -1.f;
	if (bMarkOn)
	{
		auto RatioAt = [&](float S) { return Wind->PredictRiskRatio(Ant->DiameterForSize(S), GripMul); };
		if (RatioAt(0.f) >= 1.f) SafeMark = 0.f;
		else if (RatioAt(Cap) >= 1.f)
		{
			float Lo = 0.f, Hi = Cap;
			for (int32 k = 0; k < 24; ++k)
			{
				const float Mid = 0.5f * (Lo + Hi);
				(RatioAt(Mid) >= 1.f ? Hi : Lo) = Mid;
			}
			SafeMark = Hi;
		}
		const float SafeEnd = SafeMark < 0.f ? Cap : SafeMark;
		// Darker and thinner than the cut's own fill, so the fill still shows how far the cut has come.
		FLinearColor SafeTrack = Style.CutSafe * 0.55f, RedTrack = Style.CutDanger * 0.55f;
		SafeTrack.A = RedTrack.A = 0.9f;
		const float TrackW = Style.Bar * 0.4f * Scale;
		if (SafeEnd > 0.f) DrawArc(CX, CY, R, 0.f, SafeEnd, SafeTrack, TrackW);
		if (SafeEnd < Cap) DrawArc(CX, CY, R, SafeEnd, Cap, RedTrack, TrackW);
		// The log, once per cut: where the mark is, and (below) the size the label turns red at.
		static int32 LoggedLeaf = INDEX_NONE;
		static const AAntPawn* LoggedAnt = nullptr;
		static bool bLoggedRed = false;
		if (LoggedLeaf != Ant->GetCuttingLeaf() || LoggedAnt != Ant || Size < 0.005f)
		{
			if (LoggedLeaf != Ant->GetCuttingLeaf() || LoggedAnt != Ant)
			{
				UE_LOG(LogLeafline, Log, TEXT("Cut arc: %s on leaf %d: safe in any gust up to %s (cap %.3f)"), *Ant->GetName(), Ant->GetCuttingLeaf(),
					SafeMark < 0.f ? TEXT("the cap") : *FString::Printf(TEXT("size %.3f, the mark"), SafeMark), Cap);
			}
			LoggedLeaf = Ant->GetCuttingLeaf();
			LoggedAnt = Ant;
			bLoggedRed = false;
		}
		if (!bLoggedRed && RatioAt(Size) >= 1.f)
		{
			bLoggedRed = true;
			UE_LOG(LogLeafline, Log, TEXT("Cut arc: %s: the label turns to \"Too big for a gust\" at size %.3f (the mark at %.3f)"), *Ant->GetName(), Size, SafeMark);
		}
	}
	const int32 Steps = 24;
	float Ratio = 0.f;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float A = Size * i / Steps, B = Size * (i + 1) / Steps;
		DrawArc(CX, CY, R, A, FMath::Max(B, A + 0.002f), RiskColor(B, Ratio), Style.Bar * Scale);
	}
	FCutVeinWindows Veins;
	Ant->GetCutVeinWindows(Veins);
	const float VeinR = R + (Style.Bar * 0.5f + 5.f) * Scale;
	// O5: where the mark is drawn (Leaf.CutMark can move it for the collision shot), and whether a vein tick sits on it.
	float MarkShown = SafeMark;
	if (bMarkOn && LeafDebug::CutMarkAt >= 0.f)
	{
		MarkShown = LeafDebug::CutMarkAt;
		if (LeafDebug::CutMarkAt > 1.f && Veins.Num())
		{
			const float Ref = SafeMark > 0.f ? SafeMark : 0.5f;
			MarkShown = Veins[0].Center;
			for (const FCutVeinWindow& Vein : Veins) if (FMath::Abs(Vein.Center - Ref) < FMath::Abs(MarkShown - Ref)) MarkShown = Vein.Center;
		}
	}
	const bool bShowMark = bMarkOn && MarkShown > 0.f && MarkShown < Cap;
	constexpr float MarkCollide = 0.02f; // sizes: about 7 px on the arc at 1080p
	bool bMarkCollides = false;
	for (const FCutVeinWindow& Vein : Veins)
	{
		const bool bOnMark = bShowMark && FMath::Abs(Vein.Center - MarkShown) < MarkCollide;
		bMarkCollides |= bOnMark;
		const bool bInWindow = Vein.Contains(Size);
		const FLinearColor Mark = bInWindow ? FLinearColor::White : Style.Rich;
		DrawArc(CX, CY, VeinR, Vein.Start, Vein.End, Mark, (bInWindow ? 4.f : 2.f) * Scale);
		const float Angle = 2.f * PI * Vein.Center - 0.5f * PI;
		const float X = FMath::Cos(Angle), Y = FMath::Sin(Angle);
		const float Tick = 4.f * Scale;
		if (bOnMark) continue; // the mark wins; it is drawn longer below
		DrawLine(CX + X * (VeinR - Tick), CY + Y * (VeinR - Tick),
			CX + X * (VeinR + Tick), CY + Y * (VeinR + Tick), Mark, 2.f * Scale);
	}
	if (bShowMark)
	{
		// A bar across the track; where a vein tick was, a longer one out past the ticks.
		const float Angle = 2.f * PI * MarkShown - 0.5f * PI;
		const float X = FMath::Cos(Angle), Y = FMath::Sin(Angle);
		const float In = R - (Style.Bar * 0.5f + 4.f) * Scale;
		const float Out = bMarkCollides ? VeinR + 9.f * Scale : R + (Style.Bar * 0.5f + 4.f) * Scale;
		DrawLine(CX + X * In, CY + Y * In, CX + X * Out, CY + Y * Out, FLinearColor::White, (bMarkCollides ? 3.5f : 3.f) * Scale);
	}
	const RouteRisk::FJudgement Judged = bRoute ? Ant->JudgeRoute(Ant->GetCuttingLeaf(), Size, false, false, 4.0) : RouteRisk::FJudgement();
	const FLinearColor Now = bRoute ? RouteColor(Judged) : RiskColor(Size, Ratio);
	// The piece's weight, and under it the leaf's value multiplier when above \u00D71.0 (weight times it arrives as "+N").
	const FString Weight = FString::Printf(TEXT("%.1f"), Ant->MassForSize(Size));
	const ATreeActor* CutTree = ATreeActor::Get(this);
	const int32 CutLeaf = Ant->GetCuttingLeaf();
	const float Richness = CutTree && CutLeaf != INDEX_NONE && CutLeaf < CutTree->GetLeaves().Num()
		? FMath::Max(CutTree->GetLeaves().Get(CutLeaf).Richness, 1.f) : 1.f; // as AAntPawn sets CarriedRichness
	if (!ShowsMultiplier(Richness))
	{
		DrawTextPanel(Weight, CX, CY - Style.PrimaryHeight * 0.5f * Scale, TextColor, PrimaryText(Scale), Scale);
	}
	else
	{
		UFont* Font = GEngine->GetMediumFont();
		const FString Mul = MultiplierText(Richness);
		const float NumH = Style.PrimaryHeight * Scale, MulH = Style.SecondaryHeight * Scale, G = 2.f * Scale;
		const float Top = CY - 0.5f * (NumH + G + MulH);
		const float W = FMath::Max(float(MeasureText(Weight, Font, PrimaryText(Scale)).X), float(MeasureText(Mul, Font, SecondaryText(Scale)).X));
		DrawPanel(CX - 0.5f * W, Top, W, NumH + G + MulH, Scale, 1.f, LeafSkin::EKind::Tag);
		DrawTextCentered(Weight, CX, Top, TextColor, PrimaryText(Scale), Font);
		DrawTextCentered(Mul, CX, Top + NumH + G, Style.Rich, SecondaryText(Scale), Font);
	}
	// The label judges the size being cut as the arc grows (good, getting big, too big), not the ant or the leaf.
	// R1: the first time a cut reads amber, once per save (FCleanCutTuning::bRouteAmberHint), the hint says why.
	if (bRoute && bAmber && Judged.Label == RouteRisk::ELabel::ThisTrail && !Judged.bProvisional && RouteDir && RouteDir->CleanCut.bRouteAmberHint)
	{
		if (ULeaflineGameInstance* HintGI = Cast<ULeaflineGameInstance>(GetGameInstance()); HintGI && !HintGI->HasSeenAmberHint())
		{
			if (RouteDir->Tuning.bHintQueue)
			{
				if (!GAmberDue) UE_LOG(LogLeafline, Log, TEXT("Queue: amber due (the cut reads amber)"));
				GAmberDue = true; // the queue marks it seen when it shows
			}
			else
			{
				HintGI->MarkAmberHintSeen();
				AmberHintUntil = (GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f) + 7.f;
			}
		}
	}
	// R1 (fallback (a)): the first two cuts that read red with a tint on the scout's trail (per save), once each, the hint
	// says what the red stretches are. The tint is the one AAntPawn::UpdateRouteTint draws (TintFirst set).
	if (bRoute && !bAmber && !bTintHintCounted && Judged.bValid && Judged.Label == RouteRisk::ELabel::TooBig && Judged.TintFirst != INDEX_NONE &&
		RouteDir && RouteDir->CleanCut.bRouteTintHint)
	{
		bTintHintCounted = true;
		if (ULeaflineGameInstance* HintGI = Cast<ULeaflineGameInstance>(GetGameInstance()); HintGI && HintGI->GetRouteTintHints() < 2)
		{
			if (RouteDir->Tuning.bHintQueue)
			{
				// Once per cut: a new queue id for each count, so a second red cut can show it again.
				if (!GTintDue)
				{
					GTintDue = true;
					GTintMarked = false;
					GTintId = FString::Printf(TEXT("tint-%d-%d"), HintGI->GetRouteTintHints() + 1, Ant->GetCuttingLeaf());
					UE_LOG(LogLeafline, Log, TEXT("Queue: %s due (a red cut with a tint)"), *GTintId);
				}
			}
			else
			{
				HintGI->MarkRouteTintHint();
				TintHintUntil = (GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f) + 7.f;
			}
		}
	}
	// O5: under the limit, the label says the mark is the limit.
	const bool bUpToMark = bShowMark && SafeMark > 0.f && SafeMark < Cap && bRoute && Judged.Label == RouteRisk::ELabel::AnyGust;
	const FString Label = bUpToMark ? FString(TEXT("Safe in any gust up to the mark")) : bRoute ? RouteRisk::LabelText(Judged, bAmber) : FString(Ratio >= 1.f ? TEXT("Too big: gusts blow it off exposed bark")
		: (Wind && Ratio >= Wind->Tuning.RiskyRatio ? TEXT("Getting big: risky in gusts") : TEXT("Good size: safe in gusts")));
	// W1: past the mark the piece is a prize: the label says what to do with it (amber, when on, keeps its own words).
	FString ShownLabel = Label;
	const bool bHandCarry = RouteDir && RouteDir->CleanCut.bHandCarry;
	const bool bPastMark = bHandCarry && Ant->IsOverMark(Size) && !(bRoute && bAmber && Judged.Label == RouteRisk::ELabel::ThisTrail);
	if (bPastMark)
	{
		ShownLabel = FString::Printf(TEXT("Too big for a gust. Carry it home yourself: %s."), *PrizeWorth(RouteDir->CleanCut.PrizeMultiplier));
		// The prize hint, once per save, the first time the arc passes the mark.
		if (ULeaflineGameInstance* HintGI = Cast<ULeaflineGameInstance>(GetGameInstance()); HintGI && !HintGI->HasSeenPrizeHint())
		{
			if (RouteDir->Tuning.bHintQueue)
			{
				if (!GPrizeDue) UE_LOG(LogLeafline, Log, TEXT("Queue: prize due (the arc passed the mark at size %.3f)"), Size);
				GPrizeDue = true; // the queue marks it seen when it shows
			}
			else
			{
				HintGI->MarkPrizeHintSeen();
				PrizeHintUntil = (GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f) + 7.f;
			}
		}
	}
	LeafHudLog::Note(TEXT("cut-label"), ShownLabel);
	DrawTextPanel(ShownLabel, CX, CY + R + 28.f * Scale, Now, SecondaryText(Scale), Scale);
}

void ALeaflineHUD::DrawCutLine(const AAntPawn* Ant, float Scale)
{
	const float Flash = Ant->GetCutFlashAlpha();
	const bool bFlashing = !Ant->IsCutting() && Flash > 0.f;
	const int32 Index = bFlashing ? Ant->GetCutFlash().Leaf : Ant->GetCuttingLeaf();
	if (Index == INDEX_NONE) return;
	const ATreeActor* Tree = ATreeActor::Get(this);
	const APlayerController* PC = GetOwningPlayerController();
	if (!Tree || !PC || !PC->PlayerCameraManager || Index >= Tree->GetLeaves().Num()) return;
	const FTreeLeaf& L = Tree->GetLeaves().Get(Index);
	FVector2f C(0.f, 0.f);
	float R = 0.f;
	if (bFlashing)
	{
		C = Ant->GetCutFlash().Center;
		R = Ant->GetCutFlash().Radius;
	}
	else
	{
		Tree->GetLeaves().PlanBite(Index, Ant->DiameterForSize(Ant->GetCutSize()), C, R);
	}
	const FVector CamPos = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Lift = L.Normal * (FVector::DotProduct(L.Normal, CamPos - L.Origin) >= 0.0 ? 0.5 : -0.5);

	// Pale and pulsing with the sawing, like a fresh cut catching the light.
	const float Pulse = 0.7f + 0.3f * FMath::Sin(GetWorld() ? GetWorld()->GetRealTimeSeconds() * 28.f : 0.f);
	const FLinearColor Color = bFlashing ? FLinearColor(1.f, 0.96f, 0.62f, Flash) : FLinearColor(1.f, 0.96f, 0.75f, Pulse);
	const float Thickness = (bFlashing ? 2.5f + 2.5f * Flash : 2.5f) * Scale;
	constexpr int32 Steps = 48;
	FVector2D Prev(0.0, 0.0);
	bool bPrev = false;
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float A = 2.f * PI * i / Steps;
		const float Along = C.X + R * FMath::Cos(A);
		const float Across = C.Y + R * FMath::Sin(A);
		const bool bInside = Along >= 0.f && Along <= L.Length && FMath::Abs(Across) <= L.HalfWidthAt(Along);
		const FVector W = L.Point(Along, Across) + Lift;
		const bool bVisible = bInside && FVector::DotProduct(W - CamPos, CamFwd) > 10.0;
		FVector2D S(0.0, 0.0);
		if (bVisible)
		{
			const FVector P = Canvas->Project(W);
			S = FVector2D(P.X, P.Y);
			if (bPrev) DrawLine(Prev.X, Prev.Y, S.X, S.Y, Color, Thickness);
		}
		Prev = S;
		bPrev = bVisible;
	}
}

void ALeaflineHUD::DrawLeafTarget(const AAntPawn* Ant, float Scale)
{
	if (Ant->IsCutting() || Ant->IsCarrying()) return;
	const ADayDirector* D = ADayDirector::Get(this);
	// O7 follow-up: a refused press shakes the target's outline sideways for 0.35 s, fading (bCutRefusedFeedback).
	int32 ShakeLeaf = INDEX_NONE;
	const float ShakeT = Ant->GetRefusedShake(ShakeLeaf);
	const FVector2D Shake = ShakeT >= 0.f ? FVector2D(5.f * Scale * (1.f - ShakeT) * FMath::Sin(ShakeT * 2.f * PI * 5.f), 0.f) : FVector2D::ZeroVector;
	if (ShakeT >= 0.f)
	{
		static IConsoleVariable* FrameLog = IConsoleManager::Get().FindConsoleVariable(TEXT("Leaf.FrameLog"));
		if (FrameLog && FrameLog->GetInt() != 0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Target outline shake: leaf %d, %.2f through, offset %.1f px"), ShakeLeaf, ShakeT, Shake.X);
		}
	}
	const int32 Index = Ant->GetLeafInReach();
	if (Index != INDEX_NONE)
	{
		// In reach and a press would start a cut: the pulsing outline.
		const float Pulse = 0.65f + 0.35f * FMath::Sin(GetWorld() ? GetWorld()->GetRealTimeSeconds() * 5.f : 0.f);
		DrawLeafOutline(Index, FLinearColor(1.f, 0.88f, 0.45f, Pulse), 2.f * Scale, ShakeLeaf == Index ? Shake : FVector2D::ZeroVector);
		return;
	}
	// O7 follow-up (bCutTargetOutline): the target nearly in reach, not yet: a steady faint outline.
	const int32 Near = Ant->GetLeafNearReach();
	if (Near != INDEX_NONE && (!D || D->CleanCut.bCutTargetOutline))
	{
		DrawLeafOutline(Near, FLinearColor(1.f, 0.88f, 0.45f, 0.3f), 1.25f * Scale, ShakeLeaf == Near ? Shake : FVector2D::ZeroVector);
	}
}

bool ALeaflineHUD::DrawLeafOutline(int32 Index, const FLinearColor& Color, float Thickness, const FVector2D& Offset)
{
	const ATreeActor* Tree = ATreeActor::Get(this);
	const APlayerController* PC = GetOwningPlayerController();
	if (Index == INDEX_NONE || !Tree || !PC || !PC->PlayerCameraManager || Index >= Tree->GetLeaves().Num()) return false;
	const FTreeLeaf& L = Tree->GetLeaves().Get(Index);
	const FVector CamPos = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();

	// Trace the blade's edge: up one side from the base to the tip and back down the other.
	constexpr int32 Steps = 14;
	TArray<FVector2D, TInlineAllocator<2 * Steps + 2>> Screen;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float Along = L.Length * (Side == 0 ? i : Steps - i) / Steps;
			const float Across = L.HalfWidthAt(Along) * (Side == 0 ? 1.f : -1.f);
			const FVector W = L.Point(Along, Across) + L.Normal * 0.5f;
			if (FVector::DotProduct(W - CamPos, CamFwd) < 10.0) return false; // part of the blade is behind the camera
			const FVector S = Canvas->Project(W);
			Screen.Add(FVector2D(S.X, S.Y) + Offset);
		}
	}
	for (int32 i = 0; i < Screen.Num(); ++i)
	{
		const FVector2D& A = Screen[i];
		const FVector2D& B = Screen[(i + 1) % Screen.Num()];
		DrawLine(A.X, A.Y, B.X, B.Y, Color, Thickness);
	}
	return true;
}

void ALeaflineHUD::DrawDeliveryPops(const ALineSystem* Lines, float Scale)
{
	const APlayerController* PC = GetOwningPlayerController();
	if (!Lines || !PC || !PC->PlayerCameraManager || !GetWorld()) return;
	const FVector CamPos = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const double Now = GetWorld()->GetRealTimeSeconds();
	constexpr float Life = 1.5f;
	for (const FDeliveryPop& P : Lines->GetRecentDeliveries())
	{
		const float T = float(Now - P.RealTime) / Life;
		if (T < 0.f || T > 1.f) continue;
		if (FVector::DotProduct(P.WorldPos - CamPos, CamFwd) < 10.0) continue; // behind the camera
		const FVector S = Canvas->Project(P.WorldPos);
		// Rises with an ease-out, holds, then fades over the last 40%.
		const float Rise = 80.f * Scale * (1.f - FMath::Square(1.f - T));
		const float A = FMath::Clamp((1.f - T) / 0.4f, 0.f, 1.f);
		const float Size = PrimaryText(Scale);
		FString Text = P.Mass >= 10.f ? FString::Printf(TEXT("+%.0f"), P.Mass) : FString::Printf(TEXT("+%.1f"), P.Mass);
		// W1: a prize piece home says so.
		if (P.bPrize) Text = FString::Printf(TEXT("+%.1f A prize piece, home!"), P.Mass);
		DrawTextPanel(Text, S.X, S.Y - Rise, FLinearColor(Style.Delivery.R, Style.Delivery.G, Style.Delivery.B, A), Size, Scale, A);
	}
}

void ALeaflineHUD::DrawColonyCounter(const ADayDirector* D, float Scale, float Dt)
{
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	if (!GI) return;
	const float Target = GI->GetTotalHauled();
	if (ColonyShown < 0.f || Target < ColonyShown)
	{
		ColonyShown = Target;
	}
	else
	{
		// Eases toward the real value, but never crawls: at least a few units a second until it arrives.
		const float Diff = Target - ColonyShown;
		ColonyShown = Diff < 0.05f ? Target : ColonyShown + FMath::Min(Diff, FMath::Max(Diff * 5.f * Dt, 6.f * Dt));
	}
	if (GHudIcons)
	{
		DrawColonyIcons(D, Scale);
		return;
	}
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, Y = (Style.Edge + Style.Padding) * Scale;
	const FString Total = FString::Printf(TEXT("%s hauled in all"), *FString::FormatAsNumber(FMath::RoundToInt(ColonyShown)));
	const FString Today = FString::Printf(TEXT("+%.1f today"), D->GetStats().MassHauled);
	const float W = FMath::Max(float(MeasureText(Total, Font, PrimaryText(Scale)).X), float(MeasureText(Today, Font, SecondaryText(Scale)).X));
	DrawPanel(CX - W * 0.5f, Y, W, (Style.PrimaryHeight + Style.Gap + Style.SecondaryHeight) * Scale, Scale);
	DrawTextCentered(Total, CX, Y, TextColor, PrimaryText(Scale), Font);
	DrawTextCentered(Today, CX, Y + (Style.PrimaryHeight + Style.Gap) * Scale, AccentColor, SecondaryText(Scale), Font);
}

namespace
{
	/** A trail row's "5 pieces left" (singular at one, "Used up" at none). Counted as the bar is (FColonyLine::Fullness):
	 *  pieces still on the leaves, including those recruits are on their way to cut. */
	FString PiecesLeftText(int32 N)
	{
		return N <= 0 ? FString(TEXT("Used up")) : N == 1 ? FString(TEXT("1 piece left")) : FString::Printf(TEXT("%d pieces left"), N);
	}

	/** The leaf read-out's value words: the patch's mean richness over the tree's multiplier, as the leaf colour has it
	 *  (paler is richer). A leaf at 70 m on tree 1 is about 1.1-1.3, at 120 m 1.3-1.7, at 200 m 1.5-2.3. bSteep: the tree's
	 *  richness rises fast above the lowest leaves (FTreeParams::RichnessHeightScale > 0), so the words start higher
	 *  (1.4 and 2.0) and the lowest layers stay plain. */
	const TCHAR* ValueWords(float Richness, float TreeMul, bool bSteep = false)
	{
		const float Base = Richness / FMath::Max(TreeMul, 0.01f);
		const float More = bSteep ? 1.4f : 1.25f, Much = bSteep ? 2.f : 1.6f;
		return Base >= Much ? TEXT(", each worth much more") : (Base >= More ? TEXT(", each worth more") : TEXT(""));
	}
}

void ALeaflineHUD::DrawLineRows(const ADayDirector* D, const ALineSystem* Lines, float Scale)
{
	if (!Lines || Lines->GetLines().Num() == 0) return;
	if (D->GetPhase() != EDayPhase::Shift && D->GetPhase() != EDayPhase::Harvest) return;
	UFont* Font = GEngine->GetMediumFont();
	const float X = (Style.Edge + Style.Padding) * Scale;
	float Y = 232.f * Scale;
	const bool bLeanRows = D->Tuning.bLeanPanels;
	const float RowDesign = bLeanRows ? Style.Row + 4.f : 64.f;
	const float RowH = RowDesign * Scale, W = 440.f * Scale;
	const bool bIdle = D->GetPhase() == EDayPhase::Shift && Lines->IsActive() && Lines->NumIdle() > 0;
	DrawPanel(X, Y, W, (Lines->GetLines().Num() * RowDesign - (bLeanRows ? 4.f + Style.Row - Style.SecondaryHeight : Style.Gap) + (bIdle ? Style.Row : 0.f)) * Scale, Scale);
	for (const FColonyLine& L : Lines->GetLines())
	{
		if (bLeanRows)
		{
			// Round 2: the swatch says which trail (its colour on the bark), the bar what is left; no "Trail N", no "N pieces
			// left" (said twice). Home and Lost stay.
			const float Dim = L.IsLive() ? 1.f : 0.7f;
			const FLinearColor Text(TextColor.R, TextColor.G, TextColor.B, Dim);
			const float Sw = 16.f * Scale, MidY = Y + 0.5f * Style.SecondaryHeight * Scale;
			DrawTrailSwatch(Lines->GetLineColor(L.Number, 0.f), X, MidY, Scale, Dim);
			const float BX = X + Sw + 10.f * Scale, BW = 120.f * Scale, BH = Style.Bar * Scale;
			DrawRect(Style.Track, BX, MidY - 0.5f * BH, BW, BH);
			DrawRect(FLinearColor(Style.Leaf.R, Style.Leaf.G, Style.Leaf.B, Dim), BX, MidY - 0.5f * BH, BW * L.Fullness(), BH);
			DrawTrackOutline(BX, MidY - 0.5f * BH, BW, BH, Scale, Dim);
			DrawTextAt(FString::Printf(TEXT("Home %d   Lost %d"), L.PiecesHome, L.PiecesLost), BX + BW + 16.f * Scale, Y,
				L.PiecesLost > 0 ? FLinearColor(StaminaLockedColor.R, StaminaLockedColor.G, StaminaLockedColor.B, Dim) : Text, SecondaryText(Scale), Font);
			Y += RowH;
			continue;
		}
		const float Dim = L.IsLive() ? 1.f : 0.7f;
		const FLinearColor Text(TextColor.R, TextColor.G, TextColor.B, Dim);
		const FLinearColor LC = Lines->GetLineColor(L.Number, 0.3f); // the line's own colour, as on its trail
		// The trail's swatch (DrawTrailSwatch), then its name in the lighter text tint; the number stays here, beside its
		// colour (28 Nov: every other line names a trail by its colour).
		const float Sw = 16.f * Scale;
		DrawTrailSwatch(Lines->GetLineColor(L.Number, 0.f), X, Y + 0.5f * Style.SecondaryHeight * Scale, Scale, Dim);
		DrawTextAt(FString::Printf(TEXT("Trail %d"), L.Number), X + Sw + 7.f * Scale, Y, FLinearColor(LC.R, LC.G, LC.B, Dim), SecondaryText(Scale), Font);
		DrawTextAt(FString::Printf(TEXT("Home %d   Lost %d"), L.PiecesHome, L.PiecesLost), X + 115.f * Scale, Y,
			L.PiecesLost > 0 ? FLinearColor(StaminaLockedColor.R, StaminaLockedColor.G, StaminaLockedColor.B, Dim) : Text, SecondaryText(Scale), Font);
		const float BY = Y + Style.Row * Scale, BW = 100.f * Scale, BH = Style.Bar * Scale;
		DrawRect(Style.Track, X, BY + 5.f * Scale, BW, BH);
		DrawRect(FLinearColor(Style.Leaf.R, Style.Leaf.G, Style.Leaf.B, Dim), X, BY + 5.f * Scale, BW * L.Fullness(), BH);
		DrawTrackOutline(X, BY + 5.f * Scale, BW, BH, Scale, Dim);
		DrawTextAt(PiecesLeftText(L.PatchRemaining + L.Reserved),
			X + 115.f * Scale, BY, FLinearColor(Style.Rich.R, Style.Rich.G, Style.Rich.B, Dim), SecondaryText(Scale), Font);
		Y += RowH;
	}
	if (bIdle)
	{
		const int32 N = Lines->NumIdle();
		DrawTextAt(FString::Printf(TEXT("%d recruit%s waiting for a new trail"), N, N == 1 ? TEXT("") : TEXT("s")), X, Y, Style.Partly, SecondaryText(Scale), Font);
	}
}

void ALeaflineHUD::DrawPatchPreview(const AAntPawn* Ant, const ALineSystem* Lines, float Scale)
{
	if (Ant->IsCarrying()) return;
	// The large shift prompt (O4) sits where the read-out goes, for its few seconds.
	if (GShiftBigAnt.IsValid() && GShiftBigAnt.Get() == Ant && (!ADayDirector::Get(this) || !ADayDirector::Get(this)->Tuning.bHintQueue || GShiftBigDrawn)) return;
	int32 Leaf = Ant->GetLeafInReach();
	if (Leaf == INDEX_NONE && Ant->IsCutting()) Leaf = Ant->GetCuttingLeaf();
	// The read-out is measured at the mouth, like the cut reach. No cuttable leaf there but a spent one: the bough is stripped.
	auto DrawStripped = [&]()
	{
		LeafHudLog::Note(TEXT("patch"), TEXT("No leaf left here. Climb higher for fresh leaves."));
		DrawTextPanel(TEXT("No leaf left here. Climb higher for fresh leaves."), Canvas->ClipX * 0.5f, Canvas->ClipY - 250.f * Scale, Style.Rich, SecondaryText(Scale), Scale);
	};
	if (Leaf == INDEX_NONE)
	{
		const ATreeActor* Tree = ATreeActor::Get(this);
		if (Tree && !Ant->IsCutting() && Ant->IsPlayerControlled()
			&& Tree->FindSpentLeafNear(Ant->GetActorTransform().TransformPosition(Ant->MandibleOffset), Ant->Cut.Reach) != INDEX_NONE)
		{
			DrawStripped();
		}
		return;
	}
	if (!Lines) return;
	float Template = Ant->IsCutting() ? Ant->GetCutSize() : Lines->Tuning.PreviewTemplate;
	// W1: the recruits cut the line's size, capped at the mark: the read-out counts and values that.
	if (const ADayDirector* PatchDir = ADayDirector::Get(this); PatchDir && PatchDir->CleanCut.bHandCarry) Template = FMath::Min(Template, Ant->GetSafeMarkSize());
	FPatchPreview P;
	if (!Lines->GetPatchPreview(Leaf, Template, P)) return;
	if (P.Pieces <= 0)
	{
		if (!Ant->IsCutting()) DrawStripped();
		return;
	}
	// The scout's own leaf is outlined by DrawLeafTarget; the patch's other leaves get a fainter outline.
	const FLinearColor Faint(1.f, 0.88f, 0.45f, 0.35f);
	for (const int32 Other : P.Leaves)
	{
		if (Other != Leaf) DrawLeafOutline(Other, Faint, 1.5f * Scale);
	}
	// Coloured as the trail it would become, so the trail is recognisable once laid. "These leaves" are the outlined ones;
	// nothing about recruits, since a fresh colony has none and the read-out shows anyway.
	const ATreeActor* PatchTree = ATreeActor::Get(this);
	const float TreeMul = PatchTree ? PatchTree->GetLeaves().GetRichnessMul() : 1.f;
	const TCHAR* Where = P.Leaves.Num() > 1 ? TEXT("these leaves") : TEXT("this leaf");
	const FString Text = P.Pieces == 1 ? FString::Printf(TEXT("1 piece left on %s"), Where)
		: FString::Printf(TEXT("About %d pieces on %s%s"), P.Pieces, Where, ValueWords(P.Richness, TreeMul, PatchTree && PatchTree->Params.RichnessHeightScale > 0.f));
	LeafHudLog::Note(TEXT("patch"), Text);
	DrawTextPanel(Text, Canvas->ClipX * 0.5f, Canvas->ClipY - 250.f * Scale, Lines->GetLineColor(Lines->GetNextLineNumber(), 0.3f), SecondaryText(Scale), Scale);
}

void ALeaflineHUD::DrawHarvest(const ADayDirector* D, const ALineSystem* Lines, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, Y = 176.f * Scale;
	const bool bHomeOnly = D->IsHomeOnlyHarvest();
	const FString Title = bHomeOnly ? TEXT("Fast-forward: the last workers head home") : TEXT("Harvest: your recruits bring in the rest");
	FString Speed = D->IsSkippingHarvest() ? FString(TEXT("Skipping...")) : FString::Printf(TEXT("Speed \u00D7%d"), FMath::RoundToInt(Lines ? Lines->GetSpeedFactor() : 1.f));
	if (Lines && !bHomeOnly) Speed += FString::Printf(TEXT("   Recruits out: %d   Trips left: %d"), Lines->NumOut(), Lines->TripsLeft());
	const float W = FMath::Max(float(MeasureText(Title, Font, PrimaryText(Scale)).X), float(MeasureText(Speed, Font, SecondaryText(Scale)).X));
	DrawPanel(CX - W * 0.5f, Y, W, (Style.PrimaryHeight + Style.Gap + Style.SecondaryHeight) * Scale, Scale);
	DrawTextCentered(Title, CX, Y, AccentColor, PrimaryText(Scale), Font);
	DrawTextCentered(Speed, CX, Y + (Style.PrimaryHeight + Style.Gap) * Scale, TextColor, SecondaryText(Scale), Font);
	const bool bLineViews = Lines && Lines->NumLiveLines() > 0;
	FString Help = bLineViews ? TEXT("{Grip}: skip      {Cycle}: next trail") : TEXT("{Grip}: skip");
	FLinearColor Swatch = FLinearColor::Transparent;
	if (D->Tuning.bHarvestCycleAnts)
	{
		// O6: the cycle key steps through the ants still out before the trails; the line names what the camera shows.
		bool bNextAnt = false;
		const bool bMore = D->HasOtherHarvestViews(&bNextAnt);
		int32 LabelLine = 0;
		const FString Label = D->GetHarvestViewLabel(&LabelLine);
		Help = (Label.IsEmpty() ? FString() : Label + TEXT("      ")) + TEXT("{Grip}: skip")
			+ (bMore ? (bNextAnt ? TEXT("      {Cycle}: next ant") : TEXT("      {Cycle}: next trail")) : TEXT(""));
		// A label that names a trail by its colour gets the trail's swatch before it.
		if (LabelLine > 0 && Lines) Swatch = Lines->GetLineColor(LabelLine, 0.f);
	}
	if (!D->IsSkippingHarvest()) DrawTextPanel(Help, CX, Canvas->ClipY - 190.f * Scale, TextColor, PromptTextScale(D, Style.SecondaryHeight, Scale), Scale, 1.f, 900.f, Swatch);
}

namespace
{
	/** N2b: the scare message shows for a few seconds after each puff-shot hit (display only, real time). */
	int32 GScareSeen = -1;
	float GScareUntil = 0.f;
	bool GScareLate = false;
}

void ALeaflineHUD::DrawPrompt(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	FString Prompt;
	bool bBigPrompt = false;
	bool bBigPromptShift = false;
	if (Ant)
	{
		const UAntMovementComponent* M = Ant->GetAntMovement();
		const EAntState S = M ? M->GetState() : EAntState::Walking;
		// The large ride prompt shows while its ant stands at the nest; it ends when that ant walks off or starts riding.
		if (BigRideAnt.IsValid() && (BigRideAnt.Get() != Ant || !M || S != EAntState::Walking || !D || !D->IsNearNest(M->GetSurfacePosition())))
		{
			BigRideAnt.Reset();
		}
		const AWindSystem* Wind = D ? D->GetWind() : nullptr;
		const bool bGustSoon = Wind && (Wind->GetPhase() == EWindPhase::Warning || Wind->IsGustActive());
		const ABirdSystem* Bird = D && D->GetPhase() == EDayPhase::Shift ? ABirdSystem::Get(this) : nullptr;
		// A scout walking home by itself that the player watches (FDayTuning::bShiftWalksOn): the drop takes it over first.
		const bool bWatched = D && D->IsWatchingReturning(Ant);
		const bool bCanDrop = Bird && (Bird->CanDrop(Ant) || (bWatched && Ant->IsCarrying() && Bird->IsBaitOn() && Bird->IsPresent()));
		// The bird dives at a scout nobody controls (FDayTuning::bShiftToReturning): the cycle key shifts to it. Shown with
		// the fall message too, since it is the one that cannot wait.
		const int32 Hunted = D ? D->GetBirdPromptWorker() : INDEX_NONE;
		// Flies wait on the way home of a scout nobody controls (the same shift prompt; the bird's wins, see GetFliesPromptWorker).
		const int32 Pestered = D && Hunted == INDEX_NONE ? D->GetFliesPromptWorker() : INDEX_NONE;
		FString OwnFlies;
		// N2b, the puff shot: the hit's message, the pod in hand, "fire at it" beside the shift prompt.
		const bool bPuff = Bird && Bird->IsPuffShotOn();
		FString ScareMsg;
		if (const ABirdSystem* AnyBird = ABirdSystem::Get(this))
		{
			const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
			if (GScareSeen < 0 || AnyBird->GetScareSerial() < GScareSeen) GScareSeen = AnyBird->GetScareSerial();
			if (AnyBird->GetScareSerial() != GScareSeen)
			{
				GScareSeen = AnyBird->GetScareSerial();
				GScareUntil = Now + 3.5f;
				GScareLate = AnyBird->WasLastScareLate();
			}
			if (Now < GScareUntil) ScareMsg = GScareLate ? TEXT("Scared off at the last second!") : TEXT("The bird is scared off");
		}
		const bool bPodHeld = bPuff && Bird->HasPod(Ant) && !Bird->IsPodFlying();
		// O4: the large shift prompt, once per save, the first time the cycle key would switch ants with this ant walking or
		// riding away from the nest (the nest is the ride prompt's moment); 7 s, or until the player shifts.
		bool bShiftBig = false;
		if (D && M && D->Tuning.bShiftHints)
		{
			const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
			const bool bQ = D->Tuning.bHintQueue;
			if (GShiftBigAnt.IsValid() && (GShiftBigAnt.Get() != Ant || (bQ ? LeafHintQueue::IsDone(TEXT("big-shift")) : Now > GShiftBigUntil) || !D->CanCycleWorker()))
			{
				GShiftBigAnt.Reset();
				UE_LOG(LogLeafline, Log, TEXT("Large shift prompt ended"));
			}
			if (!GShiftBigAnt.IsValid() && !BigRideAnt.IsValid() && (S == EAntState::Walking || S == EAntState::Riding)
				&& !Ant->IsCutting() && !D->IsNearNest(M->GetSurfacePosition()) && D->CanCycleWorker())
			{
				ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
				if (GI && !GI->HasSeenShiftPrompt() && !(bQ && LeafHintQueue::IsDone(TEXT("big-shift"))))
				{
					if (!bQ) GI->MarkShiftPromptSeen(); // the queue marks it when it shows
					GShiftBigAnt = Ant;
					GShiftBigUntil = Now + 7.f;
				}
			}
			bShiftBig = GShiftBigAnt.Get() == Ant;
			// The queue: in reach, 7 s on screen; until then the patch read-out and the usual prompt keep their place.
			if (bShiftBig && bQ)
			{
				bShiftBig = LeafHintQueue::Offer(TEXT("big-shift"), LeafHintQueue::EKind::Reach, 7.f);
				ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
				if (bShiftBig && GI && !GI->HasSeenShiftPrompt()) GI->MarkShiftPromptSeen();
			}
		}
		if (S == EAntState::Falling) Prompt = Hunted != INDEX_NONE
			? FString::Printf(TEXT("Blown off! The piece is lost.   The bird is after Worker %d.   {Cycle}: shift to it"), Hunted + 1)
			: Pestered != INDEX_NONE
			? FString::Printf(TEXT("Blown off! The piece is lost.   Flies wait on Worker %d's way home.   {Cycle}: shift to it"), Pestered + 1)
			: FString(TEXT("Blown off! The piece is lost"));
		else if (!ScareMsg.IsEmpty()) Prompt = ScareMsg;
		// F2: while aiming, the aim's two buttons come first (also while the bird is after another ant).
		else if (bPodHeld && Bird->IsAiming(Ant) && Bird->Tuning.bPuffAimCancel) Prompt = TEXT("Release {Cut}: fire   {Cancel}: keep it");
		else if (Hunted != INDEX_NONE) Prompt = bPodHeld && Bird->HasClearShot(Ant)
			? FString::Printf(TEXT("The bird is after Worker %d.   Hold {Cut} to fire at it   {Cycle}: shift to it"), Hunted + 1)
			: FString::Printf(TEXT("The bird is after Worker %d.   {Cycle}: shift to it"), Hunted + 1);
		else if (bPodHeld) Prompt = Bird->IsAiming(Ant) ? TEXT("Let go of {Cut} to fire") : TEXT("Puffball ready. Hold {Cut} to aim, let go to fire");
		// In a shelter knot the dive misses whatever the ant does: no grip prompt (the wind panel already says safe).
		else if (Bird && Bird->IsDivingAt(Ant) && !bKnotShown && S == EAntState::Gripping) Prompt = TEXT("Gripping. Hold on until the bird has passed");
		else if (Bird && Bird->IsDivingAt(Ant) && !bKnotShown && (S == EAntState::Walking || S == EAntState::Riding || S == EAntState::Cutting || (bWatched && S == EAntState::Returning)))
			Prompt = bCanDrop ? TEXT("Bird diving! Hold {Grip} to grip      {Drop}: drop your piece") : TEXT("Bird diving! Hold {Grip} to grip");
		else if (Pestered != INDEX_NONE)
			Prompt = FString::Printf(TEXT("Flies wait on Worker %d's way home.   {Cycle}: shift to it and walk through them"), Pestered + 1);
		else if (S == EAntState::WalkingHome) Prompt = TEXT("Walking home empty-handed.   {Cycle}: shift to another ant");
		else if (Ant->IsGripPausedReturn()) Prompt = TEXT("Holding on. Let go of {Grip} and it walks on home, or move to take over");
		else if (S == EAntState::Gripping) Prompt = TEXT("Gripping. Release {Grip} when the gust passes");
		// Only with a piece (carried or being cut) is there something to lose: without one the wind panel's warning is enough.
		else if (bGustSoon && (Ant->IsCarrying() || Ant->IsCutting()) && (S == EAntState::Walking || S == EAntState::Riding || S == EAntState::Cutting))
		{
			// Sheltered spots need no grip; elsewhere say what helps: grip, or the side away from the arrow.
			Prompt = ExposureShown >= 0.f && ExposureShown < Style.ShelteredBelow
				? (Wind->GetPhase() == EWindPhase::Warning ? TEXT("Gust coming: you're sheltered here") : TEXT("Gust! You're sheltered here"))
				: (Wind->GetPhase() == EWindPhase::Warning ? TEXT("Gust coming: hold {Grip} to grip, or move to the sheltered side")
				                                           : TEXT("Gust! Hold {Grip} to grip"));
		}
		// An empty ant gets the grip prompt only while a gust pushes it along the bark (P3, FWindTuning::bEmptyPush).
		else if (EmptyPushPrompt(Ant, Wind, S)) Prompt = TEXT("The gust is pushing you: hold {Grip} to grip");
		// O2: the player's own laden ant has a swarm ahead on its way home (it scatters them; a heads-up, logged once per approach; the gust prompts win).
		else if (!(OwnFlies = OwnFliesPrompt(this, Ant, D)).IsEmpty()) Prompt = OwnFlies;
		else if (S == EAntState::Returning) Prompt = bWatched
			? FString::Printf(TEXT("Worker %d is walking home. Move to take over.%s"), Ant->GetWorkerIndex() + 1,
				D->CanCycleWorker() ? TEXT("   {Cycle}: next ant") : TEXT(""))
			: FString(TEXT("Heading home on the trail.   {Cycle}: shift to another ant"));
		else if (Ant->IsCutting()) Prompt = D && D->ShouldTeachCleanCut()
			? TEXT("Let go on a vein for a clean cut") : TEXT("Release to finish the cut");
		// A puffball within reach (N2): the cut button bursts it, carrying or not.
		else if (bPuff && Bird->GetPickInReach(Ant) != INDEX_NONE) Prompt = TEXT("{Cut}: pick up the puffball");
		// The overseer (28 Nov): one pod in the colony; beside a second while another ant holds one, say so.
		else if (bPuff && !Ant->IsCarrying() && Bird->GetPodCarrier() && Bird->GetPuffballInReach(Ant) != INDEX_NONE) Prompt = TEXT("One puffball at a time");
		else if (!bPuff && Bird && Bird->GetPuffballInReach(Ant) != INDEX_NONE) Prompt = TEXT("{Cut}: burst it");
		else if (bShiftBig)
		{
			Prompt = TEXT("{Cycle}: shift to another ant");
			bBigPrompt = true;
			bBigPromptShift = true;
		}
		// W1: a prize piece sent home walks on its own, and a gust on exposed bark takes it.
		else if (Ant->IsCarryingPrize())
		{
			const TCHAR* DropPart = bCanDrop ? TEXT("      {Drop}: drop your piece for the bird") : TEXT("");
			if (D && D->CleanCut.bPrizeCarryPrompts)
			{
				// bPrizeCarryPrompts: the ride home beside it while a trail toward the nest is in reach (IsTrailInReach is laden's
				// direction; no ride home starts at the nest itself).
				const bool bRide = S == EAntState::Walking && Ant->IsTrailInReach() && M && !D->IsNearNest(M->GetSurfacePosition());
				Prompt = FString(TEXT("{Send}: send home (a gust may take it)")) + (bRide ? TEXT("   Hold {Follow}: ride the trail yourself") : TEXT("")) + DropPart;
			}
			else Prompt = FString(TEXT("{Send} Send home: a gust may take it")) + DropPart;
		}
		else if (Ant->IsCarrying()) Prompt = bCanDrop ? TEXT("{Send}: send home      {Drop}: drop your piece for the bird")
			: TEXT("{Send}: send it home, or carry it to the nest yourself");
		else if (Ant->GetLeafInReach() != INDEX_NONE) Prompt = TEXT("Hold {Cut}: cut a piece");
		else if (D && S == EAntState::Walking && M && D->IsNearNest(M->GetSurfacePosition()) && D->GetWorkerState(Ant->GetWorkerIndex()) == EWorkerState::Out && Ant->GetPathIndex() != INDEX_NONE && D->GetTrails() && D->GetTrails()->GetPoints(Ant->GetPathIndex()).Num() > 30)
			Prompt = TEXT("{Send}: end this worker's trip");
		else if (S == EAntState::Riding) Prompt = TEXT("Riding the trail.   Move to step off");
		else if (D && S == EAntState::Walking && D->CanSendOnEmpty(Ant)) Prompt = TEXT("{Send}: send it on home");
		else if (Ant->IsTrailInReach())
		{
			Prompt = TEXT("Hold {Follow}: ride the trail");
			// At the nest, say whose trail (overseer, 28 Nov): worker 2 with only the first worker's trail out; a later worker
			// with two or more trails, which one it rides. The same words in the large prompt and the usual one.
			if (D && M && D->IsNearNest(M->GetSurfacePosition()))
			{
				const ALineSystem* RideLines = D->GetLineSystem();
				const int32 NumLines = RideLines ? RideLines->GetLines().Num() : 0;
				if (Ant->GetWorkerIndex() == 1 && NumLines == 1 && RideLines->GetLines()[0].Worker == 0) Prompt = TEXT("Hold {Follow}: ride your first worker's trail");
				else if (Ant->GetWorkerIndex() >= 2 && NumLines >= 2) Prompt = TEXT("Hold {Follow} to ride a trail: the nearest one takes you");
			}
			// The first time a later scout (not the day's first) stands at the nest with a trail in reach, once per save.
			if (!BigRideAnt.IsValid() && D && D->Tuning.bBigRidePrompt && M && S == EAntState::Walking && Ant->GetWorkerIndex() >= 1
				&& D->IsNearNest(M->GetSurfacePosition()))
			{
				ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
				if (GI && !GI->HasSeenRidePrompt())
				{
					if (!D->Tuning.bHintQueue) GI->MarkRidePromptSeen(); // the queue marks it when it shows
					BigRideAnt = Ant;
				}
			}
			bBigPrompt = BigRideAnt.Get() == Ant;
			// The queue: in reach, held while this ant stands at the nest; until it shows, the usual size.
			if (bBigPrompt && D && D->Tuning.bHintQueue)
			{
				bBigPrompt = LeafHintQueue::Offer(TEXT("big-ride"), LeafHintQueue::EKind::Reach, 0.f);
				ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
				if (bBigPrompt && GI && !GI->HasSeenRidePrompt()) GI->MarkRidePromptSeen();
			}
		}
	}
	else if (D && D->GetPhase() == EDayPhase::AllHome)
	{
		// Blown-off workers walk home empty-handed: say so, or "everyone is home" reads as if nobody fell.
		const int32 Fell = D->GetStats().BlownOff;
		Prompt = Fell <= 0 ? FString(TEXT("Everyone is home"))
			: Fell == 1 ? FString(TEXT("The day is over. Everyone is home: 1 worker was blown off and walked back empty-handed"))
			: FString::Printf(TEXT("The day is over. Everyone is home: %d workers were blown off and walked back empty-handed"), Fell);
	}
	if (GPromptShotKind != 0)
	{
		// The measured sizes, once per kind, canvas size and switch (F7's report): rasterised font px, the text row's height,
		// the key icon's height, beside the day title and a panel line.
		static FString LastSizes;
		UFont* SF = GEngine->GetMediumFont();
		const float PS = GPromptShotKind == 3 ? PromptTextScale(D, Style.HeroHeight, Scale, true)
			: PromptTextScale(D, GPromptShotKind == 2 ? Style.HeroHeight : Style.SecondaryHeight, Scale);
		const FString Sizes = FString::Printf(TEXT("PromptShot sizes at %.0fx%.0f (scale %.4f, bPromptSizeMatch %d, %s): prompt font %.0f px, row %.1f px, icon %.1f px; day title font %.0f px, row %.1f px; panel line font %.0f px, row %.1f px; prompt/title %.2f, prompt/line %.2f"),
			Canvas->ClipX, Canvas->ClipY, Scale, D && D->Tuning.bPromptSizeMatch ? 1 : 0, GPromptShotKind == 1 ? TEXT("line") : GPromptShotKind == 2 ? TEXT("big") : TEXT("grip"),
			CrispFont(SF, PS).Size, MeasureCrisp(TEXT("Ag"), SF, PS).Y, 1.4f * MeasureCrisp(TEXT("Ag"), SF, PS).Y,
			CrispFont(SF, PrimaryText(Scale)).Size, MeasureCrisp(TEXT("Ag"), SF, PrimaryText(Scale)).Y,
			CrispFont(SF, SecondaryText(Scale)).Size, MeasureCrisp(TEXT("Ag"), SF, SecondaryText(Scale)).Y,
			MeasureCrisp(TEXT("Ag"), SF, PS).Y / FMath::Max(1.f, float(MeasureCrisp(TEXT("Ag"), SF, PrimaryText(Scale)).Y)),
			MeasureCrisp(TEXT("Ag"), SF, PS).Y / FMath::Max(1.f, float(MeasureCrisp(TEXT("Ag"), SF, SecondaryText(Scale)).Y)));
		if (Sizes != LastSizes)
		{
			LastSizes = Sizes;
			UE_LOG(LogLeafline, Log, TEXT("%s"), *Sizes);
		}
		if (GPromptShotKind != 3)
		{
			Prompt = GPromptShotText;
			bBigPrompt = GPromptShotKind == 2;
			bBigPromptShift = false;
		}
	}
	if (Prompt.IsEmpty()) return;
	GPromptThisFrame = Prompt;
	GShiftBigDrawn = bBigPrompt && bBigPromptShift;
	LeafHudLog::Note(bBigPrompt ? (bBigPromptShift ? TEXT("big-shift") : TEXT("big-ride")) : TEXT("prompt"), Prompt);
	if (bBigPrompt)
	{
		// In the accent colour. Off (F7): large, a little higher so the bigger panel fits above the screen's edge; on: the
		// usual line's size and place.
		const bool bMatch = D && D->Tuning.bPromptSizeMatch;
		DrawTextPanel(Prompt, Canvas->ClipX * 0.5f, Canvas->ClipY - (bMatch ? 190.f : 240.f) * Scale, AccentColor, PromptTextScale(D, Style.HeroHeight, Scale), Scale, 1.f, 1200.f);
		return;
	}
	DrawTextPanel(Prompt, Canvas->ClipX * 0.5f, Canvas->ClipY - 190.f * Scale, TextColor, PromptTextScale(D, Style.SecondaryHeight, Scale), Scale, 1.f, 1200.f);
}

void ALeaflineHUD::DrawRecap(const ADayDirector* D, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	const ALineSystem* LineSys = D->GetLineSystem();
	const FDayStats& S = D->GetStats();
	const bool bShowLines = LineSys && LineSys->GetLines().Num() > 0;
	const bool bMove = D->IsOneTree() && D->IsMoveDue();
	const int32 Shown = bShowLines ? FMath::Min(LineSys->GetLines().Num(), 8) : 0;
	const bool bMore = bShowLines && LineSys->GetLines().Num() > Shown;
	TArray<FString> Rows = {
		FString::Printf(TEXT("Pieces brought home: %d"), S.Fragments),
		FString::Printf(TEXT("Largest piece: %.1f"), S.LargestFragment),
		FString::Printf(TEXT("Workers blown off: %d"), S.BlownOff),
		FString::Printf(TEXT("Trail laid: %.0f m"), S.TrailLaid / 100.f),
	};
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	const bool bBirdRow = Bird && Bird->IsBirdOn() && Bird->IsActiveToday();
	const AFlySystem* Flies = AFlySystem::Get(this);
	const bool bFlyRow = Flies && Flies->IsActiveToday();
	const int32 RecruitWindLost = FMath::Max(S.RecruitLost - (bBirdRow ? Bird->GetRecruitPiecesTaken() : 0) - (bFlyRow ? Flies->GetRecruitPiecesDropped() : 0), 0);
	if (bShowLines && D->AreRecruitsOn()) Rows.Insert(FString::Printf(TEXT("Recruits: %d pieces home, %d lost to the wind"), S.RecruitPieces, RecruitWindLost), 1);
	if (D->CleanCut.bCleanCut) Rows.Add(S.CleanCuts == 1 ? FString(TEXT("1 clean cut")) : FString::Printf(TEXT("%d clean cuts"), S.CleanCuts));
	if (D->CleanCut.bHandCarry && S.PrizeCut > 0) Rows.Add(FString::Printf(TEXT("Prize pieces home: %d of %d"), S.PrizeHome, S.PrizeCut));
	if (bBirdRow) Rows.Add(FString::Printf(TEXT("Pieces lost to the bird: %d"), Bird->GetPiecesTaken()));
	if (bBirdRow && Bird->LeftAfterPuffball()) Rows.Add(TEXT("The bird stayed away after the puffball"));
	// N2b: how often a puff shot scared the bird off today.
	if (bBirdRow && Bird->IsPuffShotOn() && Bird->GetScaredCount() > 0)
		Rows.Add(Bird->GetScaredCount() == 1 ? FString(TEXT("Bird scared off: 1 time")) : FString::Printf(TEXT("Bird scared off: %d times"), Bird->GetScaredCount()));
	if (bFlyRow) Rows.Add(FString::Printf(TEXT("Pieces lost to flies: %d"), Flies->GetPiecesDropped()));
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	// The main number (leaf hauled) large, the best-day line under it, then the detail rows closer together and dimmer.
	// The panel fits what is drawn: the same steps as below.
	const float HeroText = ScaleForHeight(Style.HeroHeight * Scale);
	const float HeroH = MeasureText(TEXT("Ag"), Font, HeroText).Y, LineH = MeasureText(TEXT("Ag"), Font, SecondaryText(Scale)).Y;
	const float HeroBlock = HeroH + 6.f * Scale + LineH + 2.f * Style.Gap * Scale;
	const float DetailRow = (Style.Row - 4.f) * Scale;
	const FString Prompt = TEXT("Press {Confirm}{orclick} to go into the nest");
	const float MeterH = (GI ? (GI->IsOneTree() ? Style.MeterBlock : Style.MeterBlockShort) : 0.f) * Scale;
	const float H = (96.f + (Shown + (bMore ? 1 : 0)) * Style.Row + Style.Gap) * Scale + HeroBlock
		+ Rows.Num() * DetailRow + Style.Gap * Scale + MeterH + (bMove ? Style.Row * Scale : 0.f) + MeasureText(Prompt, Font, SecondaryText(Scale)).Y;
	float Y = FMath::RoundToFloat(FMath::Max((Style.Edge + Style.Padding) * Scale, (Canvas->ClipY - H) * 0.5f));
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);

	// Reserve the whole layout while rows reveal, so the totals and continue prompt stay anchored.
	const float Dt = GetWorld() ? FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f) : 0.016f;
	if (!bWasRecap) RecapTime = 0.f;
	bWasRecap = true;
	RecapTime += Dt;
	auto Count01 = [&](float Start, float Dur) { return FMath::Clamp((RecapTime - Start) / Dur, 0.f, 1.f); };
	DrawTextCentered(FString::Printf(TEXT("Day %d: today's cut from %s"), S.Day, *D->GetTreeName()), CX, Y, AccentColor, PrimaryText(Scale), Font);
	if (D->IsOneTree()) DrawTextCentered(FString::Printf(TEXT("Tree %d: day %d on this tree"), D->GetStage() + 1, D->GetDayOnTree()),
		CX, Y + (Style.PrimaryHeight + Style.Gap) * Scale, TextColor, SecondaryText(Scale), Font);
	Y += 96.f * Scale;

	constexpr float RowGap = 0.6f, RowCount = 0.5f, FirstRow = 0.4f;
	float TotalStart = 0.3f;
	if (bShowLines)
	{
		const TArray<FColonyLine>& All = LineSys->GetLines();
		const float X = CX - 480.f * Scale;
		for (int32 i = 0; i < Shown; ++i)
		{
			const FColonyLine& L = All[i];
			const float Start = FirstRow + i * RowGap;
			if (RecapTime < Start) continue;
			const float K = Count01(Start, RowCount);
			const float Fade = FMath::Clamp((RecapTime - Start) / 0.2f, 0.f, 1.f);
			const float RY = Y + i * Style.Row * Scale;
			const FLinearColor T(TextColor.R, TextColor.G, TextColor.B, Fade);
			const FLinearColor LC = LineSys->GetLineColor(L.Number, 0.3f);
			// The trail by its colour, swatch and name, as on the bark ("Blue-green trail"; owner, 28 Nov).
			DrawTrailSwatch(LineSys->GetLineColor(L.Number, 0.f), X, RY + 0.5f * LineH, Scale, Fade);
			FString Name = FString::Printf(TEXT("%s trail"), AFlySystem::GetTrailColourName(L.Number));
			Name[0] = FChar::ToUpper(Name[0]);
			DrawTextAt(Name, X + 24.f * Scale, RY, FLinearColor(LC.R, LC.G, LC.B, Fade), SecondaryText(Scale), Font);
			DrawTextAt(FString::Printf(TEXT("Home %d"), FMath::RoundToInt(L.PiecesHome * K)), X + 220.f * Scale, RY, T, SecondaryText(Scale), Font);
			DrawTextAt(FString::Printf(TEXT("Lost %d"), FMath::RoundToInt(L.PiecesLost * K)), X + 390.f * Scale, RY,
				L.PiecesLost > 0 ? FLinearColor(StaminaLockedColor.R, StaminaLockedColor.G, StaminaLockedColor.B, Fade) : T, SecondaryText(Scale), Font);
			DrawTextAt(FString::Printf(TEXT("Left %d"), FMath::Max(L.PatchRemaining + L.Reserved, 0)), X + 540.f * Scale, RY, T, SecondaryText(Scale), Font);
			DrawTextAt(FString::Printf(TEXT("Hauled %.1f"), L.MassHome * K), X + 770.f * Scale, RY,
				FLinearColor(Style.Delivery.R, Style.Delivery.G, Style.Delivery.B, Fade), SecondaryText(Scale), Font);
		}
		Y += Shown * Style.Row * Scale;
		if (bMore)
		{
			DrawTextCentered(FString::Printf(TEXT("and %d more trails"), All.Num() - Shown), CX, Y, Style.Muted, SecondaryText(Scale), Font);
			Y += Style.Row * Scale;
		}
		TotalStart = FirstRow + Shown * RowGap + 0.2f;
	}
	Y += Style.Gap * Scale;
	const float TK = Count01(TotalStart, 0.9f);
	if (RecapTime >= TotalStart)
	{
		DrawTextCentered(FString::Printf(TEXT("Leaf hauled: %.1f"), S.MassHauled * TK), CX, Y, Style.Delivery, HeroText, Font);
		if (TK >= 1.f)
		{
			const FString Best = S.bNewBest ? FString(TEXT("Best day yet!"))
				: FString::Printf(TEXT("Best day so far: %.1f"), GI ? GI->GetBestDayHaul() : S.PreviousBest);
			DrawTextCentered(Best, CX, Y + HeroH + 6.f * Scale, S.bNewBest ? Style.Rich : Style.Muted, SecondaryText(Scale), Font);
		}
	}
	Y += HeroBlock;
	for (const FString& Row : Rows)
	{
		DrawTextCentered(Row, CX, Y, Style.Detail, SecondaryText(Scale), Font);
		Y += DetailRow;
	}
	Y += Style.Gap * Scale;
	DrawColonyMeter(CX, Y, 640.f * Scale, Scale);
	Y += MeterH;
	if (bMove)
	{
		DrawTextCentered(TEXT("Tomorrow the colony moves to a new tree"), CX, Y, Style.Rich, SecondaryText(Scale), Font);
		Y += Style.Row * Scale;
	}
	DrawTextCentered(Prompt, CX, Y, AccentColor, SecondaryText(Scale), Font);
}

void ALeaflineHUD::DrawColonyMeter(float CX, float Y, float W, float Scale)
{
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	if (!GI) return;
	UFont* Medium = GEngine->GetMediumFont();
	const bool bOneTree = GI->IsOneTree();
	const float Top = GI->GetMilestoneThreshold(LeaflineUpgrades::MilestoneCount - 1);
	const float H = Style.Bar * Scale, X = CX - W * 0.5f;
	DrawTextCentered(FString::Printf(TEXT("Colony growth: %.1f hauled in all"), GI->GetTotalHauled()), CX, Y, TextColor, SecondaryText(Scale), Medium);
	const float BarY = Y + 42.f * Scale;
	DrawRect(Style.Track, X, BarY, W, H);
	DrawRect(Style.Leaf, X, BarY, W * FMath::Clamp(GI->GetTotalHauled() / Top, 0.f, 1.f), H);
	for (int32 m = 0; m < LeaflineUpgrades::MilestoneCount; ++m)
	{
		const float T = GI->GetMilestoneThreshold(m);
		const float MX = X + W * T / Top;
		const bool bReached = GI->HasReachedMilestone(m);
		const FLinearColor MarkColor = bReached ? AccentColor : TextColor;
		DrawRect(MarkColor, MX - 1.5f * Scale, BarY - 6.f * Scale, 3.f * Scale, H + 12.f * Scale);
		DrawTextCentered(FString::Printf(TEXT("%.0f"), T), MX, BarY + H + Style.Gap * Scale, MarkColor, SecondaryText(Scale), Medium);
		// With one tree on, the second and third milestones move the colony: a small tree above the mark and a label.
		if (bOneTree && m >= 1)
		{
			const float TW = 7.f * Scale, TY = BarY - 6.f * Scale;
			DrawRect(MarkColor, MX - 1.f * Scale, TY - 4.f * Scale, 2.f * Scale, 5.f * Scale);                    // trunk
			DrawRect(MarkColor, MX - TW * 0.5f, TY - 11.f * Scale, TW, 8.f * Scale);                              // crown
			DrawTextCentered(TEXT("new tree"), MX, BarY + H + (Style.Gap + Style.Row) * Scale, MarkColor, SecondaryText(Scale), Medium);
		}
	}
}

void ALeaflineHUD::DrawTitle(const ADayDirector* D, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const FString Intro1 = TEXT("You are a leafcutter ant on an enormous tree.");
	const FString Intro2 = TEXT("Cut a piece of leaf, send the worker home along your scent trail, and take over the next one.");
	// D (Game Off, theme SHIFT): the game's own word for switching ants, in one line.
	const FString Intro3 = TEXT("SHIFT from ant to ant: tap {Cycle} to take over any worker out on the tree.");
	const TArray<FString> Controls = {
		TEXT("{Move} move      {Look} look      {Sprint} sprint"),
		TEXT("{Cut} cut (hold)      {Send} send home      {Follow} ride a trail (hold)"),
		TEXT("{Grip} grip in a gust (hold)      {Cycle} shift ants (tap), wind map (hold)"),
		TEXT("{Pause} pause"),
	};
	const FString CreditsLine = TEXT("{Back}: credits");
	const FVector2D Size = MeasureText(CreditsLine, Font, SecondaryText(Scale));
	// The panel fits what is drawn (pad prompts are wider and can wrap a controls row): the same steps as below.
	float H = 74.f * Scale + WrappedHeight(Intro1, W, SecondaryText(Scale), Scale) + Style.Gap * Scale + WrappedHeight(Intro2, W, SecondaryText(Scale), Scale)
		+ Style.Gap * Scale + WrappedHeight(Intro3, W, SecondaryText(Scale), Scale) + 44.f * Scale;
	for (const FString& C : Controls) H += WrappedHeight(C, W, SecondaryText(Scale), Scale) + Style.Padding * Scale;
	H += (28.f + 62.f) * Scale + Size.Y;
	float Y = 220.f * Scale;
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	DrawTextCentered(TEXT("Leafline"), CX, Y, AccentColor, PrimaryText(Scale), Font);
	Y += 74.f * Scale;
	Y += DrawWrappedText(Intro1, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + Style.Gap * Scale;
	Y += DrawWrappedText(Intro2, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + Style.Gap * Scale;
	Y += DrawWrappedText(Intro3, CX, Y, W, AccentColor, SecondaryText(Scale), Scale) + 44.f * Scale;
	for (const FString& C : Controls)
	{
		Y += DrawWrappedText(C, CX, Y, W, Style.Muted, SecondaryText(Scale), Scale) + Style.Padding * Scale;
	}
	Y += 28.f * Scale;
	DrawTextCentered(D->GetDay() > 1 ? FString::Printf(TEXT("Press {Confirm}{orclick} to start day %d"), D->GetDay()) : FString(TEXT("Press {Confirm}{orclick} to begin")),
		CX, Y, AccentColor, SecondaryText(Scale), Font);
	// A quiet way into the credits (the controller opens them on Back, or a click on this line).
	Y += 62.f * Scale;
	const float P = Style.Padding * Scale;
	AddMenuHit(CX - Size.X * 0.5f - P, Y - 0.5f * P, Size.X + 2.f * P, Size.Y + P, MenuCredits);
	DrawTextCentered(CreditsLine, CX, Y, IsHovered(MenuCredits) ? AccentColor : Style.Muted, SecondaryText(Scale), Font);
}

void ALeaflineHUD::DrawNest(const ADayDirector* D, float Scale)
{
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const float NameText = ScaleForHeight(Style.NameHeight * Scale), DetailText = ScaleForHeight(Style.DetailHeight * Scale);
	const float RowW = 1000.f * Scale, RowH = 76.f * Scale, BoxH = RowH - Style.Gap * Scale, X = CX - RowW * 0.5f;
	const float HeadH = (Style.PrimaryHeight + Style.Gap) * Scale, SpendH = (Style.Row + 1.5f * Style.Gap) * Scale;
	const bool bMoveLine = D->IsOneTree() && D->IsMoveDue();
	const FString Hint = TEXT("{Choose}: choose      {Confirm}{orclick}: buy or start      {Back}: start the next day");

	// The panel fits what is drawn: the same steps as below (pad prompts are wider and can wrap the hint to two rows).
	int32 NumRows = 1; // the start-day row
	for (int32 i = 0; i < LeaflineUpgrades::Count; ++i) NumRows += D->IsNestRowVisible(i) ? 1 : 0;
	// O8 (bGuardsNote): after the first fly day the flies' recap line stands above the Guards row, so it explains itself.
	const AFlySystem* NestFlies = AFlySystem::Get(this);
	const int32 GuardsRow = static_cast<int32>(ELeaflineUpgrade::Guards);
	const bool bGuardsNote = NestFlies && NestFlies->Tuning.bGuardsNote && NestFlies->IsFirstFlyDay() && D->IsNestRowVisible(GuardsRow);
	const FString GuardsNote = bGuardsNote ? FString::Printf(TEXT("Pieces lost to flies: %d"), NestFlies->GetPiecesDropped()) : FString();
	const float NoteH = bGuardsNote ? (Style.Row - 4.f) * Scale : 0.f;
	const float HintH = WrappedHeight(Hint, W, SecondaryText(Scale), Scale);
	const float MeterH = (GI ? (GI->IsOneTree() ? Style.MeterBlock : Style.MeterBlockShort) : 0.f) * Scale;
	const float H = HeadH + SpendH + NumRows * RowH + NoteH + Style.Gap * Scale + MeterH + (bMoveLine ? Style.Row * Scale : 0.f) + HintH;
	const float Margin = (Style.Edge + Style.Padding) * Scale;
	float Y = FMath::RoundToFloat(FMath::Max(Margin, (Canvas->ClipY - H) * 0.5f));
	// The colony grows (L6, FNestGrowthTuning): the fungus garden behind the list, as the drawn chamber (bFungusChamber) or,
	// with bNestScreenArt2 (F5), Codex's "Chamber walls" art: backdrop, garden, milestone chambers and the card's frame.
	const ANestActor* Nest = D->GetNest();
	const float P = Style.Padding * Scale;
	const FVector2D CardMin(CX - W * 0.5f - P, Y - P), CardMax(CX + W * 0.5f + P, Y + H + P);
	const bool bArt = GI && Nest && Nest->IsNestScreenArtOn() && LeafNestArt::IsReady();
	bool bFramed = false;
	if (GI && Nest && (bArt || Nest->IsFungusChamberOn()))
	{
		const int32 Reached = GI->GetReachedMilestoneCount();
		const float Prev = Reached > 0 ? GI->GetMilestoneThreshold(Reached - 1) : 0.f;
		const float Next = Reached < LeaflineUpgrades::MilestoneCount ? GI->GetMilestoneThreshold(Reached) : Prev;
		const float Fill = Next > Prev ? FMath::Clamp((GI->GetTotalHauled() - Prev) / (Next - Prev), 0.f, 1.f) : 1.f;
		const int32 Chambers = Nest->Tuning.bReachedChambers ? Reached : 0;
		if (bArt)
		{
			LeafNestArt::DrawBack(Canvas, CardMin, CardMax, FMath::Max(Fill, 0.03f), Chambers);
			LeafSkin::FImage FrameImage;
			FVector2D F0, F1;
			if (LeafNestArt::GetFrame(CardMin, CardMax, Canvas->ClipX, Scale, FrameImage, F0, F1))
			{
				DrawNineSlice(FrameImage, F0.X, F0.Y, F1.X - F0.X, F1.Y - F0.Y, Scale, 1.f);
				bFramed = true;
			}
		}
		else
		{
			const float Out = (Style.Padding + 20.f) * Scale;
			LeafFungus::Draw(Canvas, FVector2D(CX - W * 0.5f - Out, Y - Out), FVector2D(CX + W * 0.5f + Out, Y + H + Out + 28.f * Scale), FMath::Max(Fill, 0.03f),
				Chambers, Scale);
		}
		static float LoggedFill = -1.f;
		static int32 LoggedReached = -1;
		static bool bLoggedArt = false;
		if (!FMath::IsNearlyEqual(LoggedFill, Fill, 0.005f) || LoggedReached != Reached || bLoggedArt != bArt)
		{
			LoggedFill = Fill;
			LoggedReached = Reached;
			bLoggedArt = bArt;
			UE_LOG(LogLeafline, Log, TEXT("Nest screen: fungus chamber %.0f%% full (%.1f hauled, from %.0f toward %.0f), %d milestones reached%s"),
				Fill * 100.f, GI->GetTotalHauled(), Prev, Next, Reached, bArt ? *FString::Printf(TEXT(", art: %d milestone chambers"), Chambers) : TEXT(""));
		}
	}
	if (!bFramed) DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);

	DrawTextCentered(TEXT("The nest"), CX, Y, AccentColor, PrimaryText(Scale), Font);
	Y += HeadH;
	// Whole leaf, rounded down like CanAfford, so the number agrees with the whole-number costs beside it.
	if (GI) DrawTextCentered(FString::Printf(TEXT("Leaf to spend: %d"), GI->GetSpendableLeaf()), CX, Y, TextColor, SecondaryText(Scale), Font);
	Y += SpendH;
	const float NameH = MeasureText(TEXT("Ag"), Font, NameText).Y, DetailH = MeasureText(TEXT("Ag"), Font, DetailText).Y;
	const float LineH = MeasureText(TEXT("Ag"), Font, SecondaryText(Scale)).Y;
	// Name and description as one block, centred in the row's box.
	const float NameY = 0.5f * (BoxH - (NameH + 4.f * Scale + DetailH)), DetailY = NameY + NameH + 4.f * Scale;
	const float CostRight = X + RowW - 2.f * Style.Padding * Scale;
	for (int32 i = 0; i <= LeaflineUpgrades::Count; ++i)
	{
		if (i < LeaflineUpgrades::Count && !D->IsNestRowVisible(i)) continue;
		if (i == GuardsRow && bGuardsNote)
		{
			DrawTextAt(GuardsNote, X + Style.Padding * Scale, Y, TextColor, SecondaryText(Scale), Font);
			static FString LoggedNote;
			if (LoggedNote != GuardsNote)
			{
				LoggedNote = GuardsNote;
				UE_LOG(LogLeafline, Log, TEXT("Nest screen: \"%s\" above the Guards row (the first fly day)"), *GuardsNote);
			}
			Y += NoteH;
		}
		AddMenuHit(X, Y, RowW, BoxH, i);
		const bool bSel = D->GetNestSelection() == i || IsHovered(i);
		DrawButtonBack(X, Y, RowW, BoxH, Scale, bSel);
		// The accent stripe marks the selected row on the flat UI; a skin's button image marks it by itself.
		if (bSel && !LeafSkin::Get(LeafSkin::EKind::ButtonSelected)) DrawRect(AccentColor, X, Y, Style.Stroke * Scale, BoxH);
		if (i < LeaflineUpgrades::Count)
		{
			const FLeaflineUpgradeInfo* Info = LeaflineUpgrades::Get(i);
			const int32 Level = GI ? GI->GetUpgradeLevel(i) : 0;
			const int32 Cost = GI ? GI->GetUpgradeCost(i) : 0;
			const bool bAfford = GI && GI->CanAfford(i);
			const int32 RowMax = LeaflineUpgrades::GetMaxLevel(i);
			const bool bMaxed = Level >= RowMax;
			// N2b: with the puff shot the Puffballs row says what a puffball is for now.
			const ABirdSystem* RowBird = i == static_cast<int32>(ELeaflineUpgrade::Puffballs) ? ABirdSystem::Get(this) : nullptr;
			const TCHAR* RowDescription = RowBird && RowBird->IsPuffShotOn()
				? TEXT("Puffballs grow near your trails. Pick one and fire it to scare the bird off.") : Info->Description;
			DrawTextAt(Info->Name, X + Style.Padding * Scale, Y + NameY, bSel ? AccentColor : TextColor, NameText, Font);
			// Brood adds recruits, not workers: show the pool now and after buying, beside the name.
			if (i == static_cast<int32>(ELeaflineUpgrade::Brood))
			{
				const int32 Now = FMath::RoundToInt(LeaflineUpgrades::GetEffect(i, Level));
				const FString Pool = bMaxed ? FString::Printf(TEXT("%d recruits"), Now)
					: FString::Printf(TEXT("%d -> %d recruits"), Now, FMath::RoundToInt(LeaflineUpgrades::GetEffect(i, Level + 1)));
				const float PoolX = X + Style.Padding * Scale + MeasureText(Info->Name, Font, NameText).X + 16.f * Scale;
				DrawTextAt(Pool, PoolX, Y + NameY + NameH - DetailH, bSel ? Style.Muted : Style.Detail, DetailText, Font);
			}
			// On the lighter selection bar the dim colours lose contrast: the selected row uses the brighter ones.
			DrawTextAt(RowDescription, X + Style.Padding * Scale, Y + DetailY, bSel ? Style.Muted : Style.Detail, DetailText, Font);
			// Level pips: bought levels solid (gold once maxed), the rest dark with a faint edge (strokes, so they also
			// read over a skin image).
			const float PW = 18.f * Scale, PH = Style.Bar * Scale, PY = Y + 0.5f * (BoxH - PH), T = FMath::Max(1.f, FMath::RoundToFloat(Scale));
			const float DescEnd = X + Style.Padding * Scale + MeasureText(RowDescription, Font, DetailText).X + 20.f * Scale;
			const float PipX0 = FMath::Max(X + 610.f * Scale, DescEnd);
			for (int32 l = 0; l < RowMax; ++l)
			{
				const float PX = PipX0 + l * 30.f * Scale;
				if (l < Level)
				{
					DrawRect(bMaxed ? Style.Rich : AccentColor, PX, PY, PW, PH);
					continue;
				}
				DrawRect(Style.PipEmpty, PX, PY, PW, PH);
				DrawRect(Style.PipEdge, PX, PY, PW, T);
				DrawRect(Style.PipEdge, PX, PY + PH - T, PW, T);
				DrawRect(Style.PipEdge, PX, PY + T, T, PH - 2.f * T);
				DrawRect(Style.PipEdge, PX + PW - T, PY + T, T, PH - 2.f * T);
			}
			// The cost, right-aligned: accent when affordable, dimmed when not; maxed rows say so in gold.
			const FString CostText = Cost > 0 && !bMaxed ? FString::Printf(TEXT("Cost %d"), Cost) : FString(TEXT("Max"));
			const FLinearColor CostColor = Cost > 0 && !bMaxed ? (bAfford ? AccentColor : (bSel ? Style.Detail : Style.Unaffordable)) : Style.Rich;
			DrawTextAt(CostText, CostRight - MeasureText(CostText, Font, SecondaryText(Scale)).X, Y + 0.5f * (BoxH - LineH), CostColor, SecondaryText(Scale), Font);
		}
		else
		{
			const FString Start = D->IsOneTree() ? (D->IsMoveDue() ? FString::Printf(TEXT("Start day %d on a new tree"), D->GetDay() + 1) : FString::Printf(TEXT("Start day %d"), D->GetDay() + 1))
				: FString::Printf(TEXT("Start day %d: a new tree"), D->GetDay() + 1);
			DrawTextAt(Start, X + Style.Padding * Scale, Y + 0.5f * (BoxH - NameH), AccentColor, NameText, Font);
		}
		Y += RowH;
	}
	Y += Style.Gap * Scale;
	DrawColonyMeter(CX, Y, 640.f * Scale, Scale);
	Y += MeterH;
	if (bMoveLine)
	{
		DrawTextCentered(TEXT("Tomorrow the colony moves to a new tree"), CX, Y, Style.Rich, SecondaryText(Scale), Font);
		Y += Style.Row * Scale;
	}
	DrawWrappedText(Hint, CX, Y, W, Style.Muted, SecondaryText(Scale), Scale);
}

void ALeaflineHUD::DrawMoveCard(const ADayDirector* D, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const FString Heading = D->GetMoveCardText(), Body = TEXT("A new tree: taller and windier, and its leaves are worth more.");
	const FString Prompt = FString::Printf(TEXT("Press {Confirm}{orclick} to start day %d"), D->GetDay());
	// The panel fits what is drawn (the same steps as below).
	const float H = WrappedHeight(Heading, W, PrimaryText(Scale), Scale) + 44.f * Scale + WrappedHeight(Body, W, SecondaryText(Scale), Scale) + 62.f * Scale
		+ MeasureText(Prompt, Font, SecondaryText(Scale)).Y;
	float Y = 340.f * Scale;
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	Y += DrawWrappedText(Heading, CX, Y, W, AccentColor, PrimaryText(Scale), Scale) + 44.f * Scale;
	Y += DrawWrappedText(Body, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + 62.f * Scale;
	DrawTextCentered(Prompt, CX, Y, AccentColor, SecondaryText(Scale), Font);
}

void ALeaflineHUD::DrawEndCard(const ADayDirector* D, float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const FString Line1 = TEXT("Enough leaf has come home to feed the fungus garden for a season.");
	const FString Line2 = TEXT("Thank you for playing Leafline. The trees keep growing, and so can the colony.");
	const FString Prompt = TEXT("Press {Confirm}{orclick} to keep playing");
	// The panel fits what is drawn (the same steps as below).
	const float H = 74.f * Scale + WrappedHeight(Line1, W, SecondaryText(Scale), Scale) + Style.Gap * Scale + WrappedHeight(Line2, W, SecondaryText(Scale), Scale)
		+ 62.f * Scale + MeasureText(Prompt, Font, SecondaryText(Scale)).Y;
	float Y = 320.f * Scale;
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	DrawTextCentered(TEXT("The colony thrives"), CX, Y, AccentColor, PrimaryText(Scale), Font);
	Y += 74.f * Scale;
	Y += DrawWrappedText(Line1, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + Style.Gap * Scale;
	Y += DrawWrappedText(Line2, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + 62.f * Scale;
	DrawTextCentered(Prompt, CX, Y, AccentColor, SecondaryText(Scale), Font);
}

void ALeaflineHUD::DrawPause(float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f;
	const ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	const int32 Page = PC ? PC->GetPausePage() : 0;
	const int32 Sel = PC ? PC->GetPauseRow() : 0;
	if (Page == ALeaflinePlayerController::CreditsPage)
	{
		DrawCredits(Scale);
		return;
	}
	if (Page == ALeaflinePlayerController::ControlsPage)
	{
		DrawControls(Scale);
		return;
	}
	float Y = (Page == 0 ? 170.f : 160.f) * Scale;
	// The pause page is sized to its five short rows (owner and artist, 15 Nov); the options page keeps the full card for
	// its labels and values.
	const float W = (Page == 0 ? 680.f : Style.CardWidth) * Scale;
	const float RowH = Style.MenuRow * Scale, Gap = Style.Gap * Scale;
	// The two hint lines under the rows; the panel fits what is drawn (the same steps as below).
	const FString Hint1 = Page == 0 ? TEXT("{Choose}: choose      {Confirm}{orclick}: select") : TEXT("{Choose}: choose      {Change}{orclick}: change");
	const FString Hint2 = Page == 0 ? TEXT("{Pause}: resume      {Back}: quit") : TEXT("{Confirm}: change or back      {Back}: back");
	const int32 NumRows = Page == 0 ? ALeaflinePlayerController::NumPauseRows : ALeaflinePlayerController::NumOptionRows;
	const float H = 74.f * Scale + NumRows * (RowH + Gap) + Style.Gap * Scale + WrappedHeight(Hint1, W, SecondaryText(Scale), Scale) + Style.Padding * Scale
		+ WrappedHeight(Hint2, W, SecondaryText(Scale), Scale);
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	DrawTextCentered(Page == 0 ? TEXT("Paused") : TEXT("Options"), CX, Y, AccentColor, PrimaryText(Scale), Font);
	Y += 74.f * Scale;
	if (Page == 0)
	{
		const float BW = 560.f * Scale;
		constexpr int32 N = ALeaflinePlayerController::NumPauseRows;
		// In the order of ALeaflinePlayerController's PauseRow constants.
		const TCHAR* Labels[N] = { TEXT("Resume"), TEXT("Controls"), TEXT("Options"), TEXT("Credits"), TEXT("Quit") };
		const int32 Ids[N] = { MenuResume, MenuControls, MenuOptions, MenuCredits, MenuQuit };
		for (int32 b = 0; b < N; ++b)
		{
			AddMenuHit(CX - BW * 0.5f, Y, BW, RowH, Ids[b]);
			const bool bOn = Sel == b || IsHovered(Ids[b]);
			DrawButtonBack(CX - BW * 0.5f, Y, BW, RowH, Scale, bOn);
			DrawTextCentered(Labels[b], CX, Y + Style.Padding * Scale, bOn ? AccentColor : TextColor, PrimaryText(Scale), Font);
			Y += RowH + Gap;
		}
		Y += Style.Gap * Scale;
		Y += DrawWrappedText(Hint1, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + Style.Padding * Scale;
		DrawWrappedText(Hint2, CX, Y, W, Style.Muted, SecondaryText(Scale), Scale);
		return;
	}

	const float RW = 800.f * Scale, X = CX - RW * 0.5f;
	const TCHAR* Labels[ALeaflinePlayerController::NumOptionRows] = { TEXT("Mouse sensitivity"), TEXT("Invert look"), TEXT("Volume"), TEXT("Graphics"), TEXT("Edge warnings"), TEXT("Back") };
	for (int32 r = 0; r < ALeaflinePlayerController::NumOptionRows; ++r)
	{
		const bool bBack = r == ALeaflinePlayerController::NumOptionRows - 1;
		AddMenuHit(X, Y, RW, RowH, MenuOptRow + r);
		const bool bOn = Sel == r || IsHovered(MenuOptRow + r) || IsHovered(MenuOptMinus + r) || IsHovered(MenuOptPlus + r);
		DrawButtonBack(X, Y, RW, RowH, Scale, bOn);
		if (bBack)
		{
			DrawTextCentered(Labels[r], CX, Y + Style.Padding * Scale, bOn ? AccentColor : TextColor, PrimaryText(Scale), Font);
		}
		else
		{
			DrawTextAt(Labels[r], X + Style.Padding * Scale, Y + Style.Padding * Scale, bOn ? AccentColor : TextColor, PrimaryText(Scale), Font);
			const float VX = X + RW * 0.72f, Arrow = 44.f * Scale;
			// Arrow boxes precede the whole-row box: MenuItemAt returns the first match.
			MenuHits.Insert({ FBox2D(FVector2D(VX - 100.f * Scale - Arrow * 0.5f, Y), FVector2D(VX - 100.f * Scale + Arrow * 0.5f, Y + RowH)), MenuOptMinus + r }, 0);
			MenuHits.Insert({ FBox2D(FVector2D(VX + 100.f * Scale - Arrow * 0.5f, Y), FVector2D(VX + 100.f * Scale + Arrow * 0.5f, Y + RowH)), MenuOptPlus + r }, 0);
			const bool bMinus = IsHovered(MenuOptMinus + r), bPlus = IsHovered(MenuOptPlus + r);
			DrawTextCentered(TEXT("<"), VX - 100.f * Scale, Y + Style.Padding * Scale, bMinus ? AccentColor : TextColor, PrimaryText(Scale), Font);
			DrawTextCentered(PC ? PC->GetOptionValueText(r) : FString(), VX, Y + Style.Padding * Scale, TextColor, PrimaryText(Scale), Font);
			DrawTextCentered(TEXT(">"), VX + 100.f * Scale, Y + Style.Padding * Scale, bPlus ? AccentColor : TextColor, PrimaryText(Scale), Font);
		}
		Y += RowH + Gap;
	}
	Y += Style.Gap * Scale;
	Y += DrawWrappedText(Hint1, CX, Y, W, TextColor, SecondaryText(Scale), Scale) + Style.Padding * Scale;
	DrawWrappedText(Hint2, CX, Y, W, Style.Muted, SecondaryText(Scale), Scale);
}

void ALeaflineHUD::ScrollCredits(float DesignPixels)
{
	CreditsScroll = FMath::Max(0.f, CreditsScroll + DesignPixels);
	if (CreditsMaxScroll >= 0.f) CreditsScroll = FMath::Min(CreditsScroll, CreditsMaxScroll);
}

void ALeaflineHUD::ResetCreditsScroll(float DesignPixels)
{
	CreditsScroll = DesignPixels < 0.f ? TNumericLimits<float>::Max() : DesignPixels;
	CreditsMaxScroll = -1.f;
	bCreditsJustOpened = true;
}

void ALeaflineHUD::DrawCredits(float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const float Top = 110.f * Scale, H = 860.f * Scale;
	const float TextScale = SecondaryText(Scale);
	DrawPanel(CX - W * 0.5f, Top, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	DrawTextCentered(TEXT("Credits"), CX, Top, AccentColor, PrimaryText(Scale), Font);

	// Bottom up: the prompt line, the Back button, then the window the rows scroll in.
	const float PromptH = MeasureText(TEXT("{Back}: back"), Font, TextScale).Y;
	const float PromptY = Top + H - PromptH;
	const float BackH = Style.MenuRow * Scale, BackY = PromptY - Style.Padding * Scale - BackH;
	const float ViewTop = Top + (Style.PrimaryHeight + Style.Gap) * Scale, ViewBottom = BackY - 2.f * Style.Gap * Scale;
	// The canvas cannot clip, so rows fade out over a band of one row at each edge of the window and are left out once
	// they reach it. The text starts and ends one band inside the window, so nothing is faded before scrolling.
	const float Step = Style.Row * Scale, Band = Style.Row * Scale;
	const float WrapWidth = W - 96.f * Scale; // clear of the scroll bar on the right

	struct FLine
	{
		FString Text;
		FLinearColor Color;
		float Y = 0.f; // from the top of the text
	};
	TArray<FLine> Lines;
	float ContentH = 0.f;
	const TArray<LeafCredits::FRow>& Rows = LeafCredits::Get();
	for (const LeafCredits::FRow& R : Rows)
	{
		if (R.Kind == LeafCredits::ERowKind::Gap)
		{
			ContentH += Step;
			continue;
		}
		const FLinearColor& Color = R.Kind == LeafCredits::ERowKind::Heading ? AccentColor : TextColor;
		for (const FString& Part : WrapText(R.Text, WrapWidth, TextScale))
		{
			Lines.Add({ Part, Color, ContentH });
			ContentH += Step;
		}
	}
	const float Visible = ViewBottom - ViewTop - 2.f * Band;
	const float MaxScroll = FMath::Max(0.f, ContentH - Visible) / Scale;
	CreditsMaxScroll = MaxScroll;
	CreditsScroll = FMath::Clamp(CreditsScroll, 0.f, MaxScroll);
	if (bCreditsJustOpened)
	{
		bCreditsJustOpened = false;
		CreditsScrollShown = CreditsScroll;
		UE_LOG(LogLeafline, Log, TEXT("Credits page: %d lines from %d rows, text %.0f px, window %.0f px, scroll %.0f of %.0f (design px), canvas %.0fx%.0f"),
			Lines.Num(), Rows.Num(), ContentH / Scale, Visible / Scale, CreditsScroll, MaxScroll, Canvas->ClipX, Canvas->ClipY);
	}
	else
	{
		CreditsScrollShown = FMath::FInterpTo(CreditsScrollShown, CreditsScroll, FApp::GetDeltaTime(), 16.f);
	}

	const float Origin = ViewTop + Band - CreditsScrollShown * Scale;
	for (const FLine& L : Lines)
	{
		const float Y = Origin + L.Y;
		const float A = FMath::Min((Y - ViewTop) / Band, (ViewBottom - (Y + Step)) / Band);
		if (A <= 0.01f) continue;
		const float Fade = FMath::Min(A, 1.f);
		DrawTextCentered(L.Text, CX, Y, FLinearColor(L.Color.R, L.Color.G, L.Color.B, L.Color.A * Fade), TextScale, Font);
	}
	if (MaxScroll > 0.f)
	{
		const float TrackW = 4.f * Scale, TrackX = CX + W * 0.5f - TrackW, TrackH = ViewBottom - ViewTop;
		const float ThumbH = FMath::Max(TrackH * Visible / FMath::Max(ContentH, 1.f), 24.f * Scale);
		DrawRect(Style.Track, TrackX, ViewTop, TrackW, TrackH);
		DrawRect(AccentColor, TrackX, ViewTop + (TrackH - ThumbH) * FMath::Clamp(CreditsScrollShown / MaxScroll, 0.f, 1.f), TrackW, ThumbH);
	}

	// Back is the only button, so it is always the selected one.
	const float BW = 800.f * Scale;
	AddMenuHit(CX - BW * 0.5f, BackY, BW, BackH, MenuPageBack);
	DrawButtonBack(CX - BW * 0.5f, BackY, BW, BackH, Scale, true);
	DrawTextCentered(TEXT("Back"), CX, BackY + Style.Padding * Scale, AccentColor, PrimaryText(Scale), Font);
	DrawTextCentered(MaxScroll > 0.f ? TEXT("{Choose}: scroll      {Back}: back") : TEXT("{Back}: back"), CX, PromptY, TextColor, TextScale, Font);
}

void ALeaflineHUD::DrawControls(float Scale)
{
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, W = Style.CardWidth * Scale;
	const float TextScale = SecondaryText(Scale);
	const ABirdSystem* Bird = ABirdSystem::Get(this);

	// The buttons come from the prompt tokens, so they show the device in use like every other prompt; PromptIcons.cpp
	// keeps the tokens in step with the bindings in ALeaflinePlayerController::CreateInput.
	struct FControlRow
	{
		const TCHAR* Keys;
		const TCHAR* Label;
	};
	TArray<FControlRow> Rows = {
		{ TEXT("{Move}"), TEXT("move") },
		{ TEXT("{Look}"), TEXT("look") },
		{ TEXT("{Sprint}"), TEXT("sprint") },
		{ TEXT("{Cut}"), TEXT("cut (hold)") },
		{ TEXT("{Send}"), TEXT("send home") },
		{ TEXT("{Follow}"), TEXT("ride a trail (hold)") },
		{ TEXT("{Grip}"), Bird && Bird->IsBirdOn() ? TEXT("grip in a gust or a bird dive (hold)") : TEXT("grip in a gust (hold)") },
		{ TEXT("{Cycle}"), TEXT("shift ants (tap), wind map (hold)") },
		{ TEXT("{Pause}"), TEXT("pause") },
	};
	if (Bird && Bird->IsBaitOn()) Rows.Add({ TEXT("{Drop}"), TEXT("drop your piece for the bird") });
	// N2b: one row for the puff shot, once the Puffballs row can show.
	if (Bird && Bird->IsPuffShotOn()) Rows.Add({ TEXT("{Cut}"), TEXT("by a puffball: pick it up; then hold to aim, let go to fire") });
	if (Bird && Bird->IsPuffShotOn() && Bird->Tuning.bPuffAimCancel) Rows.Add({ TEXT("{Cancel}"), TEXT("while aiming: keep the puffball") });

	// Two columns centred as a block: the buttons right-aligned, the action beside them.
	const float LineH = MeasureText(TEXT("Ag"), Font, TextScale).Y;
	float KeysW = 0.f, LabelW = 0.f, RowH = LineH;
	for (const FControlRow& R : Rows)
	{
		const FVector2D K = MeasureText(R.Keys, Font, TextScale);
		KeysW = FMath::Max(KeysW, float(K.X));
		RowH = FMath::Max(RowH, float(K.Y));
		LabelW = FMath::Max(LabelW, float(MeasureText(R.Label, Font, TextScale).X));
	}
	const float ColGap = 2.f * Style.Gap * Scale;
	const float ColX = CX - 0.5f * (KeysW + ColGap + LabelW) + KeysW;
	const float Step = RowH + Style.Gap * Scale;
	const FString Device = UsingPad() ? TEXT("Showing the controller. Press a key to show the keyboard.")
		: TEXT("Showing keyboard and mouse. Press a controller button to show the controller.");
	const FString Prompt = TEXT("{Back}: back");
	const float PromptH = MeasureText(Prompt, Font, TextScale).Y;
	const float BackH = Style.MenuRow * Scale;

	// Title, the rows, the device line, Back and the prompt: the same steps as drawn below.
	const float H = (Style.PrimaryHeight + Style.Gap + Style.Row) * Scale + Rows.Num() * Step + 2.f * Style.Row * Scale
		+ BackH + Style.Padding * Scale + PromptH;
	float Y = FMath::RoundToFloat((Canvas->ClipY - H) * 0.5f);
	DrawPanel(CX - W * 0.5f, Y, W, H, Scale, 1.f, LeafSkin::EKind::Card);
	DrawTextCentered(TEXT("Controls"), CX, Y, AccentColor, PrimaryText(Scale), Font);
	Y += (Style.PrimaryHeight + Style.Gap + Style.Row) * Scale;
	for (const FControlRow& R : Rows)
	{
		DrawTextAt(R.Keys, ColX - MeasureText(R.Keys, Font, TextScale).X, Y, TextColor, TextScale, Font);
		DrawTextAt(R.Label, ColX + ColGap, Y + 0.5f * (RowH - LineH), TextColor, TextScale, Font);
		Y += Step;
	}
	Y += Style.Row * Scale - Style.Gap * Scale;
	DrawTextCentered(Device, CX, Y, Style.Muted, TextScale, Font);
	Y += Style.Row * Scale + Style.Gap * Scale;

	// Back is the only button, so it is always the selected one (as on the credits page).
	const float BW = 800.f * Scale;
	AddMenuHit(CX - BW * 0.5f, Y, BW, BackH, MenuPageBack);
	DrawButtonBack(CX - BW * 0.5f, Y, BW, BackH, Scale, true);
	DrawTextCentered(TEXT("Back"), CX, Y + Style.Padding * Scale, AccentColor, PrimaryText(Scale), Font);
	Y += BackH + Style.Padding * Scale;
	DrawTextCentered(Prompt, CX, Y, TextColor, TextScale, Font);
}

bool ALeaflineHUD::DrawIcon(const TCHAR* Name, float CX, float CY, float Size, const FLinearColor& Color, float AngleDeg, bool bMirrorHorizontal)
{
	UTexture2D* Tex = LeafPrompts::Get(Name);
	if (!Tex || !Canvas) return false;
	FCanvasTileItem Tile(FVector2D(CX - 0.5f * Size, CY - 0.5f * Size), Tex->GetResource(), FVector2D(Size, Size),
		FVector2D(bMirrorHorizontal ? 1.f : 0.f, 0.f), FVector2D(bMirrorHorizontal ? 0.f : 1.f, 1.f), Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	if (AngleDeg != 0.f)
	{
		Tile.Rotation = FRotator(0.f, AngleDeg, 0.f);
		Tile.PivotPoint = FVector2D(0.5f, 0.5f);
	}
	Canvas->DrawItem(Tile);
	return true;
}

void ALeaflineHUD::DrawWindIcons(const ADayDirector* D, const AWindSystem* Wind, float Scale)
{
	if (D->Tuning.bLeanWindPanel)
	{
		DrawWindLean(D, Wind, Scale, true);
		return;
	}
	// Same panel, rows and colours as the text version; the left column (42 px) holds the icons, a short word beside each.
	UFont* Font = GEngine->GetMediumFont();
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float GW = 260.f * Scale, GH = Style.Bar * Scale;
	const float GX = Canvas->ClipX - (Style.Edge + Style.Padding) * Scale - GW, GY = 90.f * Scale;
	const float Top = (Style.Edge + Style.Padding) * Scale;
	const float IconX = GX - 22.f * Scale, IconSize = 28.f * Scale;
	const ALeaflinePlayerController* LPC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	const bool bMap = LPC && LPC->IsWindMapShown();
	const ABirdSystem* Bird = D->GetPhase() == EDayPhase::Shift ? ABirdSystem::Get(this) : nullptr;
	// Also "gone for the day" after a puffball burst (N2), for the rest of the shift.
	const bool bBirdLine = Bird && (Bird->IsPresent() || Bird->IsGoneForDay());
	// How exposed the ant's spot is (sampled as in the text version; DrawPrompt reads ExposureShown too). Sampled before
	// the panel, which fits the rows drawn below.
	const APlayerController* PC = GetOwningPlayerController();
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	SampleExposure(M, Wind);
	const float RowY = GY + GH + Style.Gap * Scale, LY = RowY + Style.Row * Scale;
	const float LineH = MeasureText(TEXT("Ag"), Font, SecondaryText(Scale)).Y;
	const FString MapHint = TEXT("Hold {Cycle}: wind map");
	float Bottom = GY + GH;
	if (M && ExposureShown >= 0.f) Bottom = RowY + FMath::Max(LineH, 10.f * Scale + 0.5f * IconSize);
	if (M && D->GetPhase() == EDayPhase::Shift)
	{
		Bottom = bMap ? LY + 3.f * Style.Row * Scale + LineH : LY + MeasureText(MapHint, Font, SecondaryText(Scale)).Y;
		if (bBirdLine) Bottom = LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f) * Scale + FMath::Max(LineH, 14.f * Scale + 0.55f * IconSize);
	}
	// Flies (World/FlySystem.*): a row per swarm on a trail, in that trail's colour, below the bird's line.
	TArray<FFlyRowLine> FlyLines;
	const ALineSystem* FlyLineSys = ALineSystem::Get(this);
	const AFlySystem* Flies = D->GetPhase() == EDayPhase::Shift && FlyLineSys ? AFlySystem::Get(this) : nullptr;
	if (Flies && M) BuildFlyRowLines(Flies, FlyLineSys, Cast<AAntPawn>(GetOwningPawn()), [&](const FString& T) { return (float)MeasureText(T, Font, SecondaryText(Scale)).X; }, GW, FlyLines);
	const float FlyY = LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f) * Scale + (bBirdLine ? FMath::Max(Style.Row * Scale, 14.f * Scale + 0.55f * IconSize) + 4.f * Scale : 0.f);
	if (FlyLines.Num() > 0) Bottom = FlyY + (FlyLines.Num() - 1) * Style.Row * Scale + LineH;
	DrawPanel(GX - 42.f * Scale, Top, GW + 42.f * Scale, Bottom - Top, Scale);

	const EWindPhase Ph = Wind->GetPhase();
	const bool bGust = Wind->IsGustActive(), bWarn = Ph == EWindPhase::Warning;
	const FLinearColor C = bGust ? StaminaLockedColor : (bWarn ? Style.Warning : TextColor);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 2.f * PI * 2.f); // 2 Hz, before a gust
	DrawTextAt(Ph == EWindPhase::Calm ? TEXT("calm") : bWarn ? TEXT("gust coming") : Ph == EWindPhase::Falling ? TEXT("easing") : TEXT("GUST!"),
		GX, Top, C, SecondaryText(Scale), Font);
	FLinearColor BarC = C;
	if (bWarn) BarC.A *= 0.35f + 0.65f * Pulse;
	DrawRect(Style.Track, GX, GY, GW, GH);
	DrawRect(BarC, GX, GY, GW * FMath::Clamp(Wind->GetStrength(), 0.f, 1.f), GH);
	DrawTrackOutline(GX, GY, GW, GH, Scale);

	// The wind arrow as seen from the camera (up on screen is away from you), with streaks flowing along it: slow when
	// calm, faster and pulsing before a gust, fast and shaking in it.
	if (PC && PC->PlayerCameraManager)
	{
		FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
		F.Z = 0.0;
		F = F.GetSafeNormal();
		const FVector R(-F.Y, F.X, 0.0);
		const FVector WindDir = Wind->GetDirection().GetSafeNormal2D();
		FVector2D V(FVector::DotProduct(WindDir, R), -FVector::DotProduct(WindDir, F));
		if (!F.IsNearlyZero() && !V.IsNearlyZero())
		{
			V.Normalize();
			const FVector2D Side(-V.Y, V.X);
			// Centred on the status line ("calm", "GUST!") beside it, not between it and the gauge.
			FVector2D Ctr(IconX, Top + 0.5f * LineH);
			if (bGust) Ctr += FVector2D(FMath::Sin(Now * 53.f), FMath::Cos(Now * 41.f)) * (3.5f * Scale);
			const float AR = 14.f * Scale * (bWarn ? 1.f + 0.3f * Pulse : 1.f);
			FLinearColor AC = C;
			if (bWarn) AC.A *= 0.4f + 0.6f * Pulse;
			// Codex's wind icon (15 Nov) points right; screen-space atan2 keeps the camera-relative direction. Without the
			// file the drawn arrow as before.
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			if (!DrawIcon(TEXT("Icon_Wind"), Ctr.X, Ctr.Y, 2.f * AR, AC, AngleDeg))
			{
				const float T = (bGust ? 3.f : 2.f) * Scale;
				const FVector2D Tip = Ctr + V * AR, Tail = Ctr - V * AR;
				const FVector2D H1 = Tip - V * (AR * 0.6f) + Side * (AR * 0.45f), H2 = Tip - V * (AR * 0.6f) - Side * (AR * 0.45f);
				DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H1.X, H1.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H2.X, H2.Y, AC, T);
			}
			const float Speed = bGust ? 2.6f : (bWarn ? 1.6f : (Ph == EWindPhase::Falling ? 0.9f : 0.45f));
			for (int32 k = 0; k < 2; ++k)
			{
				const float Phase = FMath::Frac(Now * Speed + k * 0.5f);
				const float Along = FMath::Lerp(-1.3f * AR, 1.1f * AR, Phase), Len = 7.f * Scale;
				const FVector2D Base = Ctr + Side * ((k == 0 ? 1.f : -1.f) * 10.f * Scale);
				const FVector2D P0 = Base + V * (Along - 0.5f * Len), P1 = Base + V * (Along + 0.5f * Len);
				FLinearColor SC = AC;
				SC.A *= 0.8f * FMath::Sin(Phase * PI) * (Ph == EWindPhase::Calm ? 0.6f : 1.f);
				DrawLine(P0.X, P0.Y, P1.X, P1.Y, SC, 1.5f * Scale);
			}
		}
	}

	if (M && ExposureShown >= 0.f)
	{
		const bool bSheltered = ExposureShown < Style.ShelteredBelow, bPartly = ExposureShown < Style.PartlyBelow;
		const FLinearColor EC = bSheltered ? Style.Sheltered : (bPartly ? Style.Partly : StaminaLockedColor);
		DrawIcon(bSheltered ? TEXT("Icon_Sheltered") : (bPartly ? TEXT("Icon_Partly") : TEXT("Icon_Exposed")), IconX, RowY + 10.f * Scale, IconSize, EC);
		// In a shelter knot exposure is 0, so the sheltered icon and colour, with its own words.
		DrawTextAt(bKnotShown ? LeafKnotWords::SafeLower : bSheltered ? TEXT("sheltered") : (bPartly ? TEXT("partly exposed") : TEXT("exposed")), GX, RowY, EC, SecondaryText(Scale), Font);
	}
	if (M && D->GetPhase() == EDayPhase::Shift)
	{
		if (bMap)
		{
			DrawCrisp(Canvas, TEXT("Wind map"), TextColor, GX, LY, Font, SecondaryText(Scale));
			DrawCrisp(Canvas, TEXT("Green: sheltered"), Style.Sheltered, GX, LY + Style.Row * Scale, Font, SecondaryText(Scale));
			DrawCrisp(Canvas, TEXT("Amber: partly exposed"), Style.Partly, GX, LY + 2.f * Style.Row * Scale, Font, SecondaryText(Scale));
			DrawCrisp(Canvas, TEXT("Red: exposed"), StaminaLockedColor, GX, LY + 3.f * Style.Row * Scale, Font, SecondaryText(Scale));
		}
		else
		{
			DrawTextAt(MapHint, GX, LY, Style.Muted, SecondaryText(Scale), Font);
		}
		if (bBirdLine)
		{
			// Plain text colour: green, amber and red in this panel mean exposure. Circling: the bird glides and banks;
			// diving: it stoops and blinks.
			const float BY = LY + ((bMap ? 4.f : 1.f) * Style.Row + 6.f) * Scale, BCY = BY + 10.f * Scale;
			if (Bird->IsGoneForDay())
			{
				// A puffball sent it away (N2): the gliding bird, still and faint.
				DrawIcon(TEXT("Icon_BirdGlide"), IconX, BCY, IconSize * 1.1f, FLinearColor(TextColor.R, TextColor.G, TextColor.B, 0.45f));
				DrawTextAt(TEXT("gone for the day"), GX, BY, TextColor, SecondaryText(Scale), Font);
			}
			else if (Bird->IsDiving())
			{
				const float Blink = FMath::Frac(Now * 4.f) < 0.5f ? 1.f : 0.25f;
				const float Stoop = FMath::Frac(Now * 2.f) * 6.f * Scale;
				DrawIcon(TEXT("Icon_BirdDive"), IconX, BCY - 2.f * Scale + Stoop, IconSize * 1.1f, FLinearColor(TextColor.R, TextColor.G, TextColor.B, Blink));
				DrawTextAt(TEXT("diving!"), GX, BY, TextColor, SecondaryText(Scale), Font);
			}
			else
			{
				const float Bob = FMath::Sin(Now * 2.f * PI * 0.6f);
				DrawIcon(TEXT("Icon_BirdGlide"), IconX + FMath::Cos(Now * 2.f * PI * 0.3f) * 4.f * Scale, BCY + Bob * 3.f * Scale, IconSize * 1.1f, TextColor, Bob * 12.f);
				FString BirdText = TEXT("circling");
				const int32 Band = M ? Bird->GetHuntBandFor(M->GetSurfacePosition()) : -1;
				if (Band >= 0)
				{
					BirdText = BirdBandWords(Band);
				}
				// O3: the nearest whole puffball beside the watching line (with the pointer, Leaf.Tune bird bPuffballPointer).
				FVector PuffTop;
				float PuffDist = 0.f;
				if (M && !Bird->IsPuffShotOn() && Bird->ShouldPointToPuffball() && Bird->GetNearestWholePuffball(M->GetSurfacePosition(), PuffTop, PuffDist))
				{
					const FString Puff = FString::Printf(TEXT("Puffball %d m"), FMath::Max(1, FMath::RoundToInt(PuffDist / 100.f)));
					BirdText += TEXT("  -  ") + Puff;
				}
				DrawTextAt(BirdText, GX, BY, TextColor, SecondaryText(Scale), Font);
			}
		}
		for (int32 k = 0; k < FlyLines.Num(); ++k)
		{
			const float RY = FlyY + k * Style.Row * Scale;
			if (FlyLines[k].Swatch.A > 0.f) DrawRect(FlyLines[k].Swatch, IconX - 7.f * Scale, RY + 0.5f * LineH - 7.f * Scale, 14.f * Scale, 14.f * Scale);
			DrawTextAt(FlyLines[k].Text, GX, RY, FlyLines[k].Color, SecondaryText(Scale), Font);
		}
	}
}

namespace
{
	/** U1: the urgent line's text last frame (its changes are logged). */
	FString GLeanUrgentShown;

	/** U1 placeholder shapes until Codex's icon set 2 lands (Content/Leafline/UIRaw): plain outlines drawn at runtime,
	 *  clearly temporary. */
	void DrawCircleOutline(AHUD* Hud, float CX, float CY, float R, const FLinearColor& C, float T)
	{
		const int32 N = 20;
		for (int32 k = 0; k < N; ++k)
		{
			const float A0 = 2.f * PI * k / N, A1 = 2.f * PI * (k + 1) / N;
			Hud->DrawLine(CX + R * FMath::Cos(A0), CY + R * FMath::Sin(A0), CX + R * FMath::Cos(A1), CY + R * FMath::Sin(A1), C, T);
		}
	}
}

void ALeaflineHUD::DrawWindLean(const ADayDirector* D, const AWindSystem* Wind, float Scale, bool bIcons)
{
	// F4: the short lines (owner, 29 Nov).
	if (D->Tuning.bPanelShortLines)
	{
		DrawWindShort(D, Wind, Scale, bIcons);
		return;
	}
	UFont* Font = GEngine->GetMediumFont();
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float GW = 260.f * Scale, GH = Style.Bar * Scale;
	const float GX = Canvas->ClipX - (Style.Edge + Style.Padding) * Scale - GW;
	const float Top = (Style.Edge + Style.Padding) * Scale;
	// Round 2: icons at least 24 screen px; the arrows a touch larger (Codex's review: their shape read about 9 px tall).
	const bool bLean2 = D->Tuning.bLeanPanels;
	const float IconSize = PanelIconSize(28.f, Scale, bLean2), ArrowSize = IconSize * (bLean2 ? 0.78f : 16.f / 28.f);
	const float IconX = GX - 22.f * Scale, T = Style.Stroke * Scale;
	const float LineH = MeasureText(TEXT("Ag"), Font, SecondaryText(Scale)).Y;
	const ALeaflinePlayerController* LPC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	const bool bMap = LPC && LPC->IsWindMapShown();
	const bool bShift = D->GetPhase() == EDayPhase::Shift;
	const APlayerController* PC = GetOwningPlayerController();
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	SampleExposure(M, Wind);
	const ABirdSystem* Bird = bShift ? ABirdSystem::Get(this) : nullptr;
	const bool bBird = Bird && M && Bird->IsActiveToday();
	const ALineSystem* LS = ALineSystem::Get(this);
	const AFlySystem* Flies = bShift && LS ? AFlySystem::Get(this) : nullptr;
	TArray<FFlyRow> FlyRows;
	if (Flies && M) Flies->GetRows(Ant, FlyRows);
	if (FlyRows.Num() > 2) FlyRows.SetNum(2);
	const FVector AntPos = M ? M->GetSurfacePosition() : FVector::ZeroVector;
	// Up (1), down (-1) or around (0) from the controlled ant: a swarm (on its own trail, from its hovering middle; off
	// it, the row's own band).
	auto FlyHeight = [&](const FFlyRow& R)
	{
		if (!R.bOnTrail) return R.Height;
		const float Dz = float(R.Pos.Z - AntPos.Z), Around = Flies ? Flies->Tuning.RowHeightAround : 600.f;
		return Dz > Around ? 1 : (Dz < -Around ? -1 : 0);
	};
	const bool bCircling = bBird && Bird->IsPresent() && !Bird->IsDiving();
	const int32 Band = bCircling ? Bird->GetHuntBandFor(AntPos) : -1;
	const int32 BirdUpDown = Band == 1 ? -1 : Band == 3 ? 1 : 0;

	// The one line of words: only the most urgent thing, only while it is urgent.
	FString Urgent;
	if (bBird && Bird->IsDiving()) Urgent = TEXT("Bird diving!");
	else if (Flies && Ant && Flies->GetOwnAntSecondsToSwarm(Ant) >= 0.f) Urgent = TEXT("Flies ahead");
	// Round 2: not while the prompt line already says it (the bird's prompts, "Flies ahead on this trail").
	if (bLean2 && !Urgent.IsEmpty() && GPromptLastFrame.Contains(Urgent.StartsWith(TEXT("Bird")) ? TEXT("bird") : TEXT("Flies"), ESearchCase::IgnoreCase))
	{
		Urgent.Reset();
	}
	if (Urgent != GLeanUrgentShown)
	{
		UE_LOG(LogLeafline, Log, TEXT("Wind panel: urgent line %s"), Urgent.IsEmpty() ? TEXT("off") : *FString::Printf(TEXT("\"%s\""), *Urgent));
		GLeanUrgentShown = Urgent;
	}

	const EWindPhase Ph = Wind->GetPhase();
	const bool bGust = Wind->IsGustActive(), bWarn = Ph == EWindPhase::Warning;
	const FLinearColor C = bGust ? StaminaLockedColor : (bWarn ? Style.Warning : TextColor);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 2.f * PI * 2.f);
	const bool bExposure = M && ExposureShown >= 0.f;
	const bool bSheltered = ExposureShown < Style.ShelteredBelow, bPartly = ExposureShown < Style.PartlyBelow;
	const FLinearColor EC = bSheltered ? Style.Sheltered : (bPartly ? Style.Partly : StaminaLockedColor);
	// Away (or scared off): grey and fainter, so it never reads as the dive's raised wings (Codex's review).
	const FLinearColor Grey = bLean2 ? FLinearColor(0.55f, 0.55f, 0.53f, 0.3f) : FLinearColor(TextColor.R, TextColor.G, TextColor.B, 0.4f);

	// Layout. Icons: the gauge row, one icon row (reserved through the shift, so the panel does not jump as icons come
	// and go), the legend while the wind map shows, the urgent line. Text: "Wind: ..." over the gauge as before, then a
	// short word per row; the bird's row is kept on bird days and a flies row on fly days.
	const float GY = bIcons ? Top + 12.f * Scale - 0.5f * GH : 90.f * Scale;
	const float IconRowC = GY + GH + (Style.Gap + 20.f) * Scale;
	float Y = bIcons ? IconRowC + 20.f * Scale : GY + GH + Style.Gap * Scale;
	float ExpY = Y, BirdY = Y, FlyY = Y;
	if (bIcons)
	{
		if (!(M && bShift) && !bExposure) Y = GY + GH;
	}
	else
	{
		if (bExposure) { ExpY = Y; Y += Style.Row * Scale; }
		if (bBird) { BirdY = Y; Y += Style.Row * Scale; }
		FlyY = Y;
		const int32 FlyRowsShown = (Flies && Flies->IsActiveToday()) ? FMath::Max(1, FlyRows.Num()) : FlyRows.Num();
		Y += FlyRowsShown * Style.Row * Scale;
		if (!bExposure && !bBird && FlyRowsShown == 0) Y = GY + GH;
		else Y -= Style.Row * Scale - LineH; // the last row is as tall as its text
	}
	const float MapY = Y + Style.Gap * Scale;
	if (M && bShift && bMap) Y = MapY + 3.f * Style.Row * Scale + LineH;
	const float UrgentY = Y + Style.Gap * Scale;
	if (!Urgent.IsEmpty()) Y = UrgentY + LineH;
	DrawPanel(GX - 42.f * Scale, Top, GW + 42.f * Scale, Y - Top, Scale);

	// The wind: gauge and arrow. The text HUD keeps its "Wind: ..." word over the gauge.
	if (!bIcons)
	{
		const TCHAR* Label = Ph == EWindPhase::Calm ? TEXT("Wind: calm") : bWarn ? TEXT("Wind: gust coming")
			: Ph == EWindPhase::Falling ? TEXT("Wind: easing") : TEXT("Wind: GUST");
		DrawTextAt(Label, GX, Top, C, SecondaryText(Scale), Font);
	}
	FLinearColor BarC = C;
	if (bIcons && bWarn) BarC.A *= 0.35f + 0.65f * Pulse;
	DrawRect(Style.Track, GX, GY, GW, GH);
	DrawRect(BarC, GX, GY, GW * FMath::Clamp(Wind->GetStrength(), 0.f, 1.f), GH);
	DrawTrackOutline(GX, GY, GW, GH, Scale);
	if (PC && PC->PlayerCameraManager)
	{
		FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
		F.Z = 0.0;
		F = F.GetSafeNormal();
		const FVector R(-F.Y, F.X, 0.0);
		const FVector WindDir = Wind->GetDirection().GetSafeNormal2D();
		FVector2D V(FVector::DotProduct(WindDir, R), -FVector::DotProduct(WindDir, F));
		if (!F.IsNearlyZero() && !V.IsNearlyZero())
		{
			V.Normalize();
			const FVector2D Side(-V.Y, V.X);
			FVector2D Ctr(bIcons ? IconX : GX - 30.f * Scale, GY + 0.5f * GH);
			if (bIcons && bGust) Ctr += FVector2D(FMath::Sin(Now * 53.f), FMath::Cos(Now * 41.f)) * (3.5f * Scale);
			const float AR = (bIcons ? 14.f : 13.f) * Scale * (bIcons && bWarn ? 1.f + 0.3f * Pulse : 1.f);
			FLinearColor AC = C;
			if (bIcons && bWarn) AC.A *= 0.4f + 0.6f * Pulse;
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			if (!bIcons || !DrawIcon(TEXT("Icon_Wind"), Ctr.X, Ctr.Y, 2.f * AR, AC, AngleDeg))
			{
				const FVector2D Tip = Ctr + V * AR, Tail = Ctr - V * AR;
				const FVector2D H1 = Tip - V * (AR * 0.6f) + Side * (AR * 0.45f), H2 = Tip - V * (AR * 0.6f) - Side * (AR * 0.45f);
				DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H1.X, H1.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H2.X, H2.Y, AC, T);
			}
			if (bIcons)
			{
				const float Speed = bGust ? 2.6f : (bWarn ? 1.6f : (Ph == EWindPhase::Falling ? 0.9f : 0.45f));
				for (int32 k = 0; k < 2; ++k)
				{
					const float Phase = FMath::Frac(Now * Speed + k * 0.5f);
					const float Along = FMath::Lerp(-1.3f * AR, 1.1f * AR, Phase), Len = 7.f * Scale;
					const FVector2D Base = Ctr + Side * ((k == 0 ? 1.f : -1.f) * 10.f * Scale);
					const FVector2D P0 = Base + V * (Along - 0.5f * Len), P1 = Base + V * (Along + 0.5f * Len);
					FLinearColor SC = AC;
					SC.A *= 0.8f * FMath::Sin(Phase * PI) * (Ph == EWindPhase::Calm ? 0.6f : 1.f);
					DrawLine(P0.X, P0.Y, P1.X, P1.Y, SC, 1.5f * Scale);
				}
			}
		}
	}

	// A small up or down arrow (Codex's Icon_ArrowUp / Icon_ArrowDown; until they land, a drawn arrow).
	auto DrawUpDown = [&](float CX, float CY, int32 Dir, const FLinearColor& AC)
	{
		if (Dir == 0) return;
		if (DrawIcon(Dir > 0 ? TEXT("Icon_ArrowUp") : TEXT("Icon_ArrowDown"), CX, CY, ArrowSize, AC)) return;
		const float H = 0.4f * ArrowSize, TipY = CY - (Dir > 0 ? H : -H), BackY = CY + (Dir > 0 ? H : -H);
		DrawLine(CX, BackY, CX, TipY, AC, T);
		DrawLine(CX, TipY, CX - 0.8f * H, TipY + 0.8f * (BackY - TipY) * 0.5f, AC, T);
		DrawLine(CX, TipY, CX + 0.8f * H, TipY + 0.8f * (BackY - TipY) * 0.5f, AC, T);
	};

	if (bIcons)
	{
		if (bExposure)
		{
			// In a knot: Codex's knot icon in the sheltered colour (until it lands: two rings, a hollow).
			if (bKnotShown)
			{
				if (!DrawIcon(TEXT("Icon_Knot"), IconX, IconRowC, IconSize, EC))
				{
					DrawCircleOutline(this, IconX, IconRowC, 0.42f * IconSize, EC, 2.f * T);
					DrawCircleOutline(this, IconX, IconRowC, 0.18f * IconSize, EC, T);
				}
			}
			else DrawIcon(bSheltered ? TEXT("Icon_Sheltered") : (bPartly ? TEXT("Icon_Partly") : TEXT("Icon_Exposed")), IconX, IconRowC, IconSize, EC);
		}
		if (bBird)
		{
			const float BX = GX + 16.f * Scale;
			if (Bird->IsDiving())
			{
				const float Blink = FMath::Frac(Now * 4.f) < 0.5f ? 1.f : 0.25f;
				const float Stoop = FMath::Frac(Now * 2.f) * 6.f * Scale;
				DrawIcon(TEXT("Icon_BirdDive"), BX, IconRowC - 2.f * Scale + Stoop, IconSize * 1.1f, FLinearColor(TextColor.R, TextColor.G, TextColor.B, Blink));
			}
			else if (bCircling)
			{
				const float Bob = FMath::Sin(Now * 2.f * PI * 0.6f);
				DrawIcon(TEXT("Icon_BirdGlide"), BX + FMath::Cos(Now * 2.f * PI * 0.3f) * 3.f * Scale, IconRowC + Bob * 2.f * Scale, IconSize * 1.1f, TextColor, Bob * 12.f);
				// It watches the branch the ant is on: a ring round it (until Icon_Ring lands, a drawn circle).
				if (Band == 0 && !DrawIcon(TEXT("Icon_Ring"), BX, IconRowC, IconSize * 1.6f, TextColor))
				{
					DrawCircleOutline(this, BX, IconRowC, 0.8f * IconSize, TextColor, T);
				}
				DrawUpDown(BX + (bLean2 ? 0.55f * IconSize * 1.1f + 0.4f * ArrowSize : 24.f * Scale), IconRowC, BirdUpDown, TextColor);
			}
			else if (!DrawIcon(TEXT("Icon_BirdAway"), BX, IconRowC, IconSize * 1.1f, Grey))
			{
				// Away between swoops, or a puffball sent it off for the day: greyed.
				DrawIcon(TEXT("Icon_BirdGlide"), BX, IconRowC, IconSize * 1.1f, Grey);
			}
		}
		for (int32 k = 0; k < FlyRows.Num(); ++k)
		{
			const FFlyRow& R = FlyRows[k];
			// Round 2: 3 screen px more between the swatch and the fly; only the fly dims while they cling (Codex's review).
			const float Sws = bLean2 ? FMath::Max(12.f * Scale, 9.f) : 12.f * Scale;
			// The slots keep their spacing when the icons are held at 24 px (720p): never closer than the icons need.
			const float Slot0 = bLean2 ? FMath::Max(72.f * Scale, 16.f * Scale + 0.55f * IconSize * 1.1f + ArrowSize + 12.f + 0.5f * Sws) : 72.f * Scale;
			const float Pitch = bLean2 ? FMath::Max(92.f * Scale, Sws + 3.f + IconSize + ArrowSize + 14.f) : 92.f * Scale;
			const float SX = GX + Slot0 + k * Pitch, FX = SX + 0.5f * Sws + 0.5f * IconSize + (bLean2 ? 3.f : 0.f) + (bLean2 ? 0.f : 20.f * Scale - 0.5f * Sws - 0.5f * IconSize);
			const FLinearColor Sw = R.bOld ? FLinearColor(0.55f, 0.55f, 0.52f) : LS->GetLineColor(R.Number, 0.f);
			const float Dim = R.bDown ? 0.4f : 1.f, OtherDim = bLean2 ? 1.f : Dim;
			DrawRect(FLinearColor(Sw.R, Sw.G, Sw.B, OtherDim), SX - 0.5f * Sws, IconRowC - 0.5f * Sws, Sws, Sws);
			const FLinearColor FC(TextColor.R, TextColor.G, TextColor.B, Dim);
			if (!R.bDown || !DrawIcon(TEXT("Icon_FlyCling"), FX, IconRowC, IconSize, FC)) DrawIcon(TEXT("Icon_Fly"), FX, IconRowC, IconSize, FC);
			DrawUpDown(FX + 0.5f * IconSize + 0.4f * ArrowSize, IconRowC, FlyHeight(R), FLinearColor(TextColor.R, TextColor.G, TextColor.B, OtherDim));
		}
	}
	else
	{
		if (bExposure)
		{
			DrawTextAt(bKnotShown ? LeafKnotWords::Short : bSheltered ? TEXT("Sheltered") : (bPartly ? TEXT("Partly exposed") : TEXT("Exposed")), GX, ExpY, EC, SecondaryText(Scale), Font);
		}
		if (bBird)
		{
			const bool bAway = !Bird->IsPresent();
			const FString BirdText = Bird->IsDiving() ? TEXT("Bird") : bAway ? TEXT("Bird away")
				: Band == 0 ? TEXT("Bird: this branch") : BirdUpDown > 0 ? TEXT("Bird ↑") : BirdUpDown < 0 ? TEXT("Bird ↓") : TEXT("Bird");
			DrawTextAt(BirdText, GX, BirdY, bAway ? FLinearColor(Style.Muted.R, Style.Muted.G, Style.Muted.B, 0.6f) : TextColor, SecondaryText(Scale), Font);
		}
		for (int32 k = 0; k < FlyRows.Num(); ++k)
		{
			const FFlyRow& R = FlyRows[k];
			const int32 H = FlyHeight(R);
			const FString Text = FString::Printf(TEXT("Flies%s %s"), H > 0 ? TEXT(" ↑") : H < 0 ? TEXT(" ↓") : TEXT(""),
				R.bOld ? TEXT("old") : AFlySystem::GetTrailColourName(R.Number));
			FLinearColor Col = R.bOld ? FLinearColor(0.85f, 0.85f, 0.82f) : LS->GetLineColor(R.Number, 0.3f);
			if (R.bDown) Col.A *= 0.45f;
			DrawTextAt(Text, GX, FlyY + k * Style.Row * Scale, Col, SecondaryText(Scale), Font);
		}
	}
	// The wind map's legend while Tab is held, as before (no reminder line when it is not).
	if (M && bShift && bMap)
	{
		DrawCrisp(Canvas, TEXT("Wind map"), TextColor, GX, MapY, Font, SecondaryText(Scale));
		DrawCrisp(Canvas, TEXT("Green: sheltered"), Style.Sheltered, GX, MapY + Style.Row * Scale, Font, SecondaryText(Scale));
		DrawCrisp(Canvas, TEXT("Amber: partly exposed"), Style.Partly, GX, MapY + 2.f * Style.Row * Scale, Font, SecondaryText(Scale));
		DrawCrisp(Canvas, TEXT("Red: exposed"), StaminaLockedColor, GX, MapY + 3.f * Style.Row * Scale, Font, SecondaryText(Scale));
	}
	if (!Urgent.IsEmpty())
	{
		FLinearColor UC = TextColor;
		if (Urgent.StartsWith(TEXT("Bird")) && FMath::Frac(Now * 2.f) >= 0.5f) UC.A *= 0.6f;
		DrawTextAt(Urgent, GX, UrgentY, UC, SecondaryText(Scale), Font);
	}
}

namespace
{
	/** F4: the short lines last logged and when (a change is logged at most once a second), and the lines already
	 *  reported as wider than the panel. */
	FString GShortLinesLogged;
	double GShortLinesLoggedAt = -100.0;
	TSet<FString> GShortLinesTooWide;
	int32 GShortWidestAtY = 0;
	struct FShortSeg
	{
		FString Text;
		FLinearColor Color;
	};
}

void ALeaflineHUD::DrawWindShort(const ADayDirector* D, const AWindSystem* Wind, float Scale, bool bIcons)
{
	// One short state line per topic, each with the lean panel's icon in the left column (icon HUD): the wind over the
	// gauge, the ant's spot, the bird (bird days), the flies (while a swarm is out); last, the wind map's legend while it is
	// held, otherwise its quiet reminder (bPanelMapHint). No explanations: the hints say why.
	UFont* Font = GEngine->GetMediumFont();
	const float TS = SecondaryText(Scale);
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float GW = 260.f * Scale, GH = Style.Bar * Scale;
	const float GX = Canvas->ClipX - (Style.Edge + Style.Padding) * Scale - GW;
	const float Top = (Style.Edge + Style.Padding) * Scale;
	const bool bLean2 = D->Tuning.bLeanPanels;
	const float IconSize = PanelIconSize(28.f, Scale, bLean2), ArrowSize = IconSize * (bLean2 ? 0.78f : 16.f / 28.f);
	const float IconX = GX - 22.f * Scale, T = Style.Stroke * Scale;
	const float LineH = MeasureText(TEXT("Ag"), Font, TS).Y;
	// Rows never closer than the icons need (at 720p the icons are held at 24 px).
	const float RowH = bIcons ? FMath::Max(Style.Row * Scale, 1.1f * IconSize + 2.f) : Style.Row * Scale;
	const ALeaflinePlayerController* LPC = Cast<ALeaflinePlayerController>(GetOwningPlayerController());
	const bool bMap = LPC && LPC->IsWindMapShown();
	const bool bShift = D->GetPhase() == EDayPhase::Shift;
	const APlayerController* PC = GetOwningPlayerController();
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	SampleExposure(M, Wind);
	const FVector AntPos = M ? M->GetSurfacePosition() : FVector::ZeroVector;
	const ABirdSystem* Bird = bShift ? ABirdSystem::Get(this) : nullptr;
	const bool bBird = Bird && M && Bird->IsActiveToday();
	const ALineSystem* LS = ALineSystem::Get(this);
	const AFlySystem* Flies = bShift && LS && D->Tuning.bPanelFlyLine ? AFlySystem::Get(this) : nullptr;
	TArray<FFlyRow> FlyRows;
	if (Flies && M) Flies->GetRows(Ant, FlyRows);
	if (FlyRows.Num() > 2) FlyRows.SetNum(2);
	auto Width = [&](const FString& S) { return (float)MeasureText(S, Font, TS).X; };
	auto Faded = [](FLinearColor C, float A) { C.A *= A; return C; };

	// The wind.
	const EWindPhase Ph = Wind->GetPhase();
	const bool bGust = Wind->IsGustActive(), bWarn = Ph == EWindPhase::Warning;
	const FLinearColor C = bGust ? StaminaLockedColor : (bWarn ? Style.Warning : TextColor);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 2.f * PI * 2.f);
	const FString WindText = Ph == EWindPhase::Calm ? TEXT("Wind: calm") : bWarn ? TEXT("Wind: gust coming")
		: Ph == EWindPhase::Falling ? TEXT("Wind: easing") : TEXT("Wind: GUST");

	// The ant's spot (owner, 29 Nov: no "Here:" prefix, just the state).
	const bool bExposure = M && ExposureShown >= 0.f;
	const bool bSheltered = ExposureShown < Style.ShelteredBelow, bPartly = ExposureShown < Style.PartlyBelow;
	const FLinearColor EC = bSheltered ? Style.Sheltered : (bPartly ? Style.Partly : StaminaLockedColor);
	const FString ExpText = !bExposure ? FString() : bKnotShown ? LeafKnotWords::Safe
		: bSheltered ? TEXT("Sheltered") : (bPartly ? TEXT("Partly exposed") : TEXT("Exposed"));

	// The bird: its state; where it watches as the lean panel's arrow (after the words) or ring (round the icon).
	const bool bCircling = bBird && Bird->IsPresent() && !Bird->IsDiving();
	const bool bAway = bBird && !Bird->IsPresent();
	const int32 Band = bCircling ? Bird->GetHuntBandFor(AntPos) : -1;
	const int32 BirdUpDown = Band == 1 ? -1 : Band == 3 ? 1 : 0;
	FString BirdText;
	if (bBird)
	{
		if (Bird->IsDiving()) BirdText = TEXT("Bird: diving!");
		else if (bCircling)
		{
			// The text HUD has no ring: "this branch" says it (U1's words); its arrows are glyphs.
			BirdText = !bIcons && Band == 0 ? TEXT("Bird: this branch") : TEXT("Bird: circling");
			if (!bIcons && BirdUpDown != 0) BirdText += BirdUpDown > 0 ? TEXT(" ↑") : TEXT(" ↓");
		}
		else if (Bird->IsGoneForDay()) BirdText = TEXT("Bird: gone for the day");
		else BirdText = TEXT("Bird: away");
	}
	const FLinearColor BirdC = bAway && !Bird->IsGoneForDay() ? FLinearColor(Style.Muted.R, Style.Muted.G, Style.Muted.B, 0.6f) : TextColor;

	// The flies: one line, the trails by colour, nearest first, one name per colour ("old" for the faint trails).
	TArray<FShortSeg> FlySegs;
	int32 FlyUpDown = 0;
	const bool bFliesDown = FlyRows.Num() > 0 && FlyRows[0].bDown;
	auto FlyHeight = [&](const FFlyRow& R)
	{
		if (!R.bOnTrail) return R.Height;
		const float Dz = float(R.Pos.Z - AntPos.Z), Around = Flies ? Flies->Tuning.RowHeightAround : 600.f;
		return Dz > Around ? 1 : (Dz < -Around ? -1 : 0);
	};
	auto BuildFly = [&](int32 Count)
	{
		FlySegs.Reset();
		if (Count <= 0) return;
		const float A = bFliesDown ? 0.45f : 1.f;
		FlySegs.Add({ TEXT("Flies: "), Faded(TextColor, A) });
		// Two swarms can share a trail: "trails" only for two trails (the faint ones carry no identity: one "old trail").
		TArray<FString> Names;
		TArray<int32> Trails;
		for (int32 k = 0; k < Count; ++k)
		{
			const FFlyRow& R = FlyRows[k];
			Trails.AddUnique(R.bOld ? INDEX_NONE : R.Line);
			const FString Name = R.bOld ? TEXT("old") : AFlySystem::GetTrailColourName(R.Number);
			if (Names.Contains(Name)) continue;
			if (Names.Num() > 0) FlySegs.Add({ TEXT(", "), Faded(TextColor, A) });
			Names.Add(Name);
			FlySegs.Add({ Name, Faded(R.bOld ? FLinearColor(0.85f, 0.85f, 0.82f) : LS->GetLineColor(R.Number, 0.3f), A) });
		}
		FlySegs.Add({ Trails.Num() > 1 ? TEXT(" trails") : TEXT(" trail"), Faded(TextColor, A) });
		// One trail: where the nearest swarm is, as the lean panel's arrow (icons) or a glyph (text HUD).
		FlyUpDown = Trails.Num() == 1 ? FlyHeight(FlyRows[0]) : 0;
		if (!bIcons && FlyUpDown != 0) FlySegs.Add({ FlyUpDown > 0 ? TEXT(" ↑") : TEXT(" ↓"), Faded(TextColor, A) });
	};
	auto SegsText = [&]() { FString S; for (const FShortSeg& G : FlySegs) S += G.Text; return S; };
	BuildFly(FlyRows.Num());
	// Never wider than the panel: two swarms that do not fit name the nearest only.
	if (FlyRows.Num() > 1 && Width(SegsText()) > GW) BuildFly(1);
	const FString FlyText = SegsText();

	// Layout: the wind line, the gauge, then a row per line; the wind map's legend while Tab is held, otherwise (in play,
	// bPanelMapHint) the quiet reminder in its place, below every other line.
	const FString MapHint = TEXT("Hold {Cycle}: wind map");
	const bool bMapHint = D->Tuning.bPanelMapHint && M && bShift && !bMap;
	const float GY = Top + LineH + 6.f * Scale;
	float Y = GY + GH + Style.Gap * Scale, Bottom = GY + GH;
	float ExpY = Y, BirdY = Y, FlyY = Y;
	if (!ExpText.IsEmpty()) { ExpY = Y; Bottom = Y + LineH; Y += RowH; }
	if (!BirdText.IsEmpty()) { BirdY = Y; Bottom = Y + LineH; Y += RowH; }
	if (!FlyText.IsEmpty()) { FlyY = Y; Bottom = Y + LineH; Y += RowH; }
	// The last row's icon can stand a little past its text.
	if (bIcons && Bottom > GY + GH) Bottom = FMath::Max(Bottom, Bottom - 0.5f * LineH + 0.55f * IconSize);
	const float MapY = Bottom + Style.Gap * Scale;
	if (M && bShift && bMap) Bottom = MapY + 3.f * Style.Row * Scale + LineH;
	else if (bMapHint) Bottom = MapY + MeasureText(MapHint, Font, TS).Y;
	DrawPanel(GX - 42.f * Scale, Top, GW + 42.f * Scale, Bottom - Top, Scale);

	// The wind line, its arrow (Codex's wind icon, streaks flowing along it) and the gauge.
	DrawTextAt(WindText, GX, Top, C, TS, Font);
	FLinearColor BarC = C;
	if (bWarn) BarC.A *= 0.35f + 0.65f * Pulse;
	DrawRect(Style.Track, GX, GY, GW, GH);
	DrawRect(BarC, GX, GY, GW * FMath::Clamp(Wind->GetStrength(), 0.f, 1.f), GH);
	DrawTrackOutline(GX, GY, GW, GH, Scale);
	if (PC && PC->PlayerCameraManager)
	{
		FVector F = PC->PlayerCameraManager->GetCameraRotation().Vector();
		F.Z = 0.0;
		F = F.GetSafeNormal();
		const FVector R(-F.Y, F.X, 0.0);
		const FVector WindDir = Wind->GetDirection().GetSafeNormal2D();
		FVector2D V(FVector::DotProduct(WindDir, R), -FVector::DotProduct(WindDir, F));
		if (!F.IsNearlyZero() && !V.IsNearlyZero())
		{
			V.Normalize();
			const FVector2D Side(-V.Y, V.X);
			FVector2D Ctr(IconX, Top + 0.5f * LineH);
			if (bIcons && bGust) Ctr += FVector2D(FMath::Sin(Now * 53.f), FMath::Cos(Now * 41.f)) * (3.5f * Scale);
			const float AR = (bIcons ? 14.f : 13.f) * Scale * (bIcons && bWarn ? 1.f + 0.3f * Pulse : 1.f);
			FLinearColor AC = C;
			if (bIcons && bWarn) AC.A *= 0.4f + 0.6f * Pulse;
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			if (!bIcons || !DrawIcon(TEXT("Icon_Wind"), Ctr.X, Ctr.Y, 2.f * AR, AC, AngleDeg))
			{
				const FVector2D Tip = Ctr + V * AR, Tail = Ctr - V * AR;
				const FVector2D H1 = Tip - V * (AR * 0.6f) + Side * (AR * 0.45f), H2 = Tip - V * (AR * 0.6f) - Side * (AR * 0.45f);
				DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H1.X, H1.Y, AC, T);
				DrawLine(Tip.X, Tip.Y, H2.X, H2.Y, AC, T);
			}
			if (bIcons)
			{
				const float Speed = bGust ? 2.6f : (bWarn ? 1.6f : (Ph == EWindPhase::Falling ? 0.9f : 0.45f));
				for (int32 k = 0; k < 2; ++k)
				{
					const float Phase = FMath::Frac(Now * Speed + k * 0.5f);
					const float Along = FMath::Lerp(-1.3f * AR, 1.1f * AR, Phase), Len = 7.f * Scale;
					const FVector2D Base = Ctr + Side * ((k == 0 ? 1.f : -1.f) * 10.f * Scale);
					const FVector2D P0 = Base + V * (Along - 0.5f * Len), P1 = Base + V * (Along + 0.5f * Len);
					FLinearColor SC = AC;
					SC.A *= 0.8f * FMath::Sin(Phase * PI) * (Ph == EWindPhase::Calm ? 0.6f : 1.f);
					DrawLine(P0.X, P0.Y, P1.X, P1.Y, SC, 1.5f * Scale);
				}
			}
		}
	}

	// A small up or down arrow after a line's words (Codex's Icon_ArrowUp / Icon_ArrowDown; a drawn arrow without them).
	auto DrawUpDown = [&](float CX, float CY, int32 Dir, const FLinearColor& AC)
	{
		if (Dir == 0) return;
		if (DrawIcon(Dir > 0 ? TEXT("Icon_ArrowUp") : TEXT("Icon_ArrowDown"), CX, CY, ArrowSize, AC)) return;
		const float H = 0.4f * ArrowSize, TipY = CY - (Dir > 0 ? H : -H), BackY = CY + (Dir > 0 ? H : -H);
		DrawLine(CX, BackY, CX, TipY, AC, T);
		DrawLine(CX, TipY, CX - 0.8f * H, TipY + 0.8f * (BackY - TipY) * 0.5f, AC, T);
		DrawLine(CX, TipY, CX + 0.8f * H, TipY + 0.8f * (BackY - TipY) * 0.5f, AC, T);
	};

	// The ant's spot.
	if (!ExpText.IsEmpty())
	{
		const float CY = ExpY + 0.5f * LineH;
		if (bIcons)
		{
			if (bKnotShown)
			{
				if (!DrawIcon(TEXT("Icon_Knot"), IconX, CY, IconSize, EC))
				{
					DrawCircleOutline(this, IconX, CY, 0.42f * IconSize, EC, 2.f * T);
					DrawCircleOutline(this, IconX, CY, 0.18f * IconSize, EC, T);
				}
			}
			else DrawIcon(bSheltered ? TEXT("Icon_Sheltered") : (bPartly ? TEXT("Icon_Partly") : TEXT("Icon_Exposed")), IconX, CY, IconSize, EC);
		}
		DrawTextAt(ExpText, GX, ExpY, EC, TS, Font);
	}

	// The bird.
	if (!BirdText.IsEmpty())
	{
		const float CY = BirdY + 0.5f * LineH;
		if (bIcons)
		{
			const FLinearColor Grey = bLean2 ? FLinearColor(0.55f, 0.55f, 0.53f, 0.3f) : FLinearColor(TextColor.R, TextColor.G, TextColor.B, 0.4f);
			if (Bird->IsDiving())
			{
				const float Blink = FMath::Frac(Now * 4.f) < 0.5f ? 1.f : 0.25f;
				const float Stoop = FMath::Frac(Now * 2.f) * 6.f * Scale;
				DrawIcon(TEXT("Icon_BirdDive"), IconX, CY - 2.f * Scale + Stoop, IconSize * 1.1f, FLinearColor(TextColor.R, TextColor.G, TextColor.B, Blink));
			}
			else if (bCircling)
			{
				const float Bob = FMath::Sin(Now * 2.f * PI * 0.6f);
				DrawIcon(TEXT("Icon_BirdGlide"), IconX + FMath::Cos(Now * 2.f * PI * 0.3f) * 3.f * Scale, CY + Bob * 2.f * Scale, IconSize * 1.1f, TextColor, Bob * 12.f);
				// It watches the branch the ant is on: the ring round it, kept inside the panel's icon column.
				if (Band == 0 && !DrawIcon(TEXT("Icon_Ring"), IconX, CY, IconSize * 1.45f, TextColor))
				{
					DrawCircleOutline(this, IconX, CY, 0.72f * IconSize, TextColor, T);
				}
			}
			else if (Bird->IsGoneForDay())
			{
				DrawIcon(TEXT("Icon_BirdGlide"), IconX, CY, IconSize * 1.1f, FLinearColor(TextColor.R, TextColor.G, TextColor.B, 0.45f));
			}
			else if (!DrawIcon(TEXT("Icon_BirdAway"), IconX, CY, IconSize * 1.1f, Grey))
			{
				DrawIcon(TEXT("Icon_BirdGlide"), IconX, CY, IconSize * 1.1f, Grey);
			}
		}
		DrawTextAt(BirdText, GX, BirdY, BirdC, TS, Font);
		if (bIcons && bCircling) DrawUpDown(GX + Width(BirdText) + 6.f * Scale + 0.5f * ArrowSize, CY, BirdUpDown, TextColor);
	}

	// The flies.
	if (!FlyText.IsEmpty())
	{
		const float CY = FlyY + 0.5f * LineH;
		const FLinearColor FC(TextColor.R, TextColor.G, TextColor.B, bFliesDown ? 0.4f : 1.f);
		if (bIcons && (!bFliesDown || !DrawIcon(TEXT("Icon_FlyCling"), IconX, CY, IconSize, FC))) DrawIcon(TEXT("Icon_Fly"), IconX, CY, IconSize, FC);
		float X = GX;
		for (const FShortSeg& G : FlySegs)
		{
			DrawTextAt(G.Text, X, FlyY, G.Color, TS, Font);
			X += Width(G.Text);
		}
		if (bIcons) DrawUpDown(X + 6.f * Scale + 0.5f * ArrowSize, CY, FlyUpDown, FC);
	}

	// The wind map's legend while Tab is held.
	if (M && bShift && bMap)
	{
		DrawCrisp(Canvas, TEXT("Wind map"), TextColor, GX, MapY, Font, TS);
		DrawCrisp(Canvas, TEXT("Green: sheltered"), Style.Sheltered, GX, MapY + Style.Row * Scale, Font, TS);
		DrawCrisp(Canvas, TEXT("Amber: partly exposed"), Style.Partly, GX, MapY + 2.f * Style.Row * Scale, Font, TS);
		DrawCrisp(Canvas, TEXT("Red: exposed"), StaminaLockedColor, GX, MapY + 3.f * Style.Row * Scale, Font, TS);
	}
	else if (bMapHint)
	{
		// The reminder as the panel before U1 drew it: muted, the Tab / LB prompt icon in the words.
		DrawTextAt(MapHint, GX, MapY, Style.Muted, TS, Font);
	}

	// Logged when the lines change (at most once a second); a line wider than the panel once each.
	TArray<FString> Lines = { WindText };
	if (!ExpText.IsEmpty()) Lines.Add(ExpText);
	if (!BirdText.IsEmpty()) Lines.Add(BirdText + (bIcons && BirdUpDown != 0 ? (BirdUpDown > 0 ? TEXT(" (up)") : TEXT(" (down)")) : TEXT("")) + (bIcons && Band == 0 ? TEXT(" (ring)") : TEXT("")));
	if (!FlyText.IsEmpty()) Lines.Add(FlyText + (bIcons && FlyUpDown != 0 ? (FlyUpDown > 0 ? TEXT(" (up)") : TEXT(" (down)")) : TEXT("")) + (bFliesDown ? TEXT(" (down in the gust)") : TEXT("")));
	if (bMapHint) Lines.Add(MapHint);
	const FString Joined = FString::Join(Lines, TEXT(" | "));
	const double RealNow = FPlatformTime::Seconds();
	if (Joined != GShortLinesLogged && RealNow - GShortLinesLoggedAt >= 1.0)
	{
		UE_LOG(LogLeafline, Log, TEXT("Wind panel: short lines %s%s (panel %.0f px tall, %s HUD, %dx%d)"), *Joined,
			bMap ? TEXT(" + wind map legend") : TEXT(""), Bottom - Top + 2.f * Style.Padding * Scale, bIcons ? TEXT("icon") : TEXT("text"),
			FMath::RoundToInt(Canvas->ClipX), FMath::RoundToInt(Canvas->ClipY));
		GShortLinesLogged = Joined;
		GShortLinesLoggedAt = RealNow;
	}
	auto CheckWidth = [&](const FString& S, float Extra)
	{
		const float W = Width(S) + Extra;
		if (W > GW && !GShortLinesTooWide.Contains(S))
		{
			GShortLinesTooWide.Add(S);
			UE_LOG(LogLeafline, Warning, TEXT("Wind panel: \"%s\" is %.0f px, wider than the panel's %.0f"), *S, W, GW);
		}
	};
	// Once per screen height: the widest lines the panel can ever show, measured (the arrow counted where one follows).
	if (FMath::RoundToInt(Canvas->ClipY) != GShortWidestAtY)
	{
		GShortWidestAtY = FMath::RoundToInt(Canvas->ClipY);
		const float ArrowW = 6.f * Scale + ArrowSize;
		struct FWidest { const TCHAR* Text; bool bArrow; };
		const FWidest Widest[] = { { TEXT("Wind: gust coming"), false }, { TEXT("Partly exposed"), false },
			{ LeafKnotWords::Safe, false }, { TEXT("Bird: circling"), true }, { TEXT("Bird: gone for the day"), false },
			{ TEXT("Flies: blue-green trail"), true }, { TEXT("Flies: blue-green, violet trails"), false } };
		FString Report;
		float MaxW = 0.f;
		for (const FWidest& L : Widest)
		{
			const float W = Width(L.Text) + (L.bArrow ? ArrowW : 0.f);
			MaxW = FMath::Max(MaxW, W);
			Report += FString::Printf(TEXT("%s\"%s\"%s %.0f"), Report.IsEmpty() ? TEXT("") : TEXT(", "), L.Text, L.bArrow ? TEXT(" + arrow") : TEXT(""), W);
		}
		if (D->Tuning.bPanelMapHint)
		{
			const float W = Width(MapHint);
			MaxW = FMath::Max(MaxW, W);
			Report += FString::Printf(TEXT(", \"%s\" %.0f"), *MapHint, W);
		}
		UE_LOG(LogLeafline, Log, TEXT("Wind panel: widest lines at %dx%d, text column %.0f px: %s; widest %.0f px (%s)"), FMath::RoundToInt(Canvas->ClipX),
			GShortWidestAtY, GW, *Report, MaxW, MaxW <= GW ? TEXT("fits") : TEXT("TOO WIDE"));
	}
	CheckWidth(WindText, 0.f);
	CheckWidth(ExpText, 0.f);
	CheckWidth(BirdText, bIcons && BirdUpDown != 0 ? 6.f * Scale + ArrowSize : 0.f);
	CheckWidth(FlyText, bIcons && FlyUpDown != 0 ? 6.f * Scale + ArrowSize : 0.f);
	if (bMapHint) CheckWidth(MapHint, 0.f);
}

void ALeaflineHUD::DrawCarryIcons(const AAntPawn* Ant, float Scale)
{
	// The text version's "Carrying ..." row, from the panel's left edge: a leaf sized by the piece (swaying while carried) and its mass, or a
	// faint leaf and "empty"; a claw and "gripping" while the ant grips; the size bar as before.
	UFont* Font = GEngine->GetMediumFont();
	const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;
	const float X = (Style.Edge + Style.Padding) * Scale, Y = (Style.Edge + Style.Padding + 84.f) * Scale;
	const float Icon = 26.f * Scale, ICY = Y + 10.f * Scale, TextX = X + Icon + 6.f * Scale;
	const bool bCarry = Ant->IsCarrying();
	const float Size01 = FMath::Clamp(Ant->GetCarriedSize(), 0.f, 1.f);
	if (bCarry)
	{
		const float Sway = FMath::Sin(Now * 2.f * PI * 0.7f) * 8.f;
		// W1: a prize piece's leaf has the pale rim (the same leaf a little larger behind it, in the prize's colour).
		if (Ant->IsCarryingPrize()) DrawIcon(TEXT("Icon_Leaf"), X + 0.5f * Icon, ICY, Icon * (0.6f + 0.4f * Size01) + 5.f * Scale, PrizePale, Sway);
		DrawIcon(TEXT("Icon_Leaf"), X + 0.5f * Icon, ICY, Icon * (0.6f + 0.4f * Size01), Style.Leaf, Sway);
		const FString Weight = FString::Printf(TEXT("%.1f"), Ant->GetCarriedMass());
		DrawTextAt(Weight, TextX, Y, TextColor, SecondaryText(Scale), Font);
		float MX = TextX + MeasureText(Weight, Font, SecondaryText(Scale)).X + 5.f * Scale;
		if (ShowsMultiplier(Ant->GetCarriedValueMultiplier(false)))
		{
			const FString Mul = MultiplierText(Ant->GetCarriedValueMultiplier(false));
			DrawTextAt(Mul, MX, Y + 2.f * Scale, Style.Rich, MultiplierTextScale(Scale), Font);
			MX += MeasureText(Mul, Font, MultiplierTextScale(Scale)).X + 5.f * Scale;
		}
		if (Ant->IsCarryingPrize()) DrawTextAt(PrizeTag(Ant->GetPrizeMultiplier()), MX, Y + 2.f * Scale, PrizePale, MultiplierTextScale(Scale), Font);
	}
	else
	{
		DrawIcon(TEXT("Icon_Leaf"), X + 0.5f * Icon, ICY, Icon * 0.8f, FLinearColor(Style.Home.R, Style.Home.G, Style.Home.B, 0.6f));
		// Round 2 (bLeanPanels): the faint leaf says it; no word.
		const ADayDirector* CarryD = ADayDirector::Get(this);
		if (!CarryD || !CarryD->Tuning.bLeanPanels) DrawTextAt(TEXT("empty"), TextX, Y, Style.Muted, SecondaryText(Scale), Font);
	}
	const UAntMovementComponent* M = Ant->GetAntMovement();
	if (M && M->GetState() == EAntState::Gripping)
	{
		const float GXp = X + 220.f * Scale;
		DrawIcon(TEXT("Icon_Grip"), GXp + 0.5f * Icon, ICY, Icon * (1.f + 0.08f * FMath::Sin(Now * 2.f * PI * 3.f)), AccentColor);
		DrawTextAt(TEXT("gripping"), GXp + Icon + 6.f * Scale, Y, AccentColor, SecondaryText(Scale), Font);
	}
	const float W = 440.f * Scale, H = Style.Bar * Scale, BY = Y + Style.Row * Scale;
	DrawRect(Style.Track, X, BY, W, H);
	if (bCarry && Ant->IsCarryingPrize()) DrawRect(PrizePale, X - 2.f * Scale, BY - 2.f * Scale, W * Size01 + 4.f * Scale, H + 4.f * Scale);
	if (bCarry) DrawRect(Style.Leaf, X, BY, W * Size01, H);
	DrawTrackOutline(X, BY, W, H, Scale);
}

void ALeaflineHUD::DrawDayPanelIcons(const ADayDirector* D, float Scale)
{
	// The text version's panel and rows; each worker is its number, an ant in its state's colour and pose, and the word.
	UFont* Font = GEngine->GetMediumFont();
	const float X = (Style.Edge + Style.Padding) * Scale, Y = X;
	const FString Title = D->GetTreeName().IsEmpty() ? FString::Printf(TEXT("Day %d"), D->GetDay())
		: FString::Printf(TEXT("Day %d: %s"), D->GetDay(), *D->GetTreeName());
	const float Cell = 140.f * Scale;
	const float W = FMath::Max(FMath::Max(440.f * Scale, D->NumWorkers() * Cell), float(MeasureText(Title, Font, PrimaryText(Scale)).X));
	DrawPanel(X, Y, W, 128.f * Scale, Scale);
	DrawTextAt(Title, X, Y, TextColor, PrimaryText(Scale), Font);
	const bool bLeanRow = D->Tuning.bLeanPanels;
	const float PY = Y + 44.f * Scale, Icon = PanelIconSize(28.f, Scale, bLeanRow), T = Style.Stroke * Scale;
	for (int32 i = 0; i < D->NumWorkers(); ++i)
	{
		const float PX = X + i * Cell;
		const EWorkerState State = D->GetWorkerState(i);
		FLinearColor C = TextColor;
		const TCHAR* Label = TEXT("Ready");
		switch (State)
		{
		case EWorkerState::Waiting: break;
		case EWorkerState::Out: C = AccentColor; Label = TEXT("Out"); break;
		case EWorkerState::Returning: C = Style.Rich; Label = TEXT("Returning"); break;
		case EWorkerState::Home: C = Style.Home; Label = TEXT("Home"); break;
		case EWorkerState::BlownOff: C = StaminaLockedColor; Label = TEXT("Blown off"); break;
		}
		const FString Num = FString::FromInt(i + 1);
		DrawTextAt(Num, PX, PY, C, SecondaryText(Scale), Font);
		const float ICX = PX + MeasureText(Num, Font, SecondaryText(Scale)).X + 4.f * Scale + 0.5f * Icon, ICY = PY + 10.f * Scale;
		// Side-profile ants face right (Codex's icon, 15 Nov). Ready: faint; out: heading out; returning: mirrored toward home
		// with its piece; home: on the nest line;
		// blown off: tumbling in the wind.
		switch (State)
		{
		case EWorkerState::Waiting:
			DrawIcon(TEXT("Icon_Ant"), ICX, ICY, Icon, FLinearColor(C.R, C.G, C.B, 0.45f));
			break;
		case EWorkerState::Out:
			DrawIcon(TEXT("Icon_Ant"), ICX, ICY, Icon, C);
			break;
		case EWorkerState::Returning:
			DrawIcon(TEXT("Icon_Ant"), ICX, ICY, Icon, C, 0.f, true);
			DrawIcon(TEXT("Icon_Leaf"), ICX - 0.2f * Icon, ICY - 0.3f * Icon, 0.65f * Icon, Style.Leaf);
			break;
		case EWorkerState::Home:
			DrawIcon(TEXT("Icon_Ant"), ICX, ICY - 0.1f * Icon, 0.8f * Icon, C);
			DrawRect(C, ICX - 0.5f * Icon, ICY + 0.4f * Icon, Icon, T);
			break;
		case EWorkerState::BlownOff:
			DrawIcon(TEXT("Icon_Ant"), ICX, ICY, Icon, C, 40.f);
			DrawLine(ICX - 0.75f * Icon, ICY - 0.2f * Icon, ICX - 0.4f * Icon, ICY - 0.2f * Icon, C, T);
			DrawLine(ICX - 0.8f * Icon, ICY + 0.15f * Icon, ICX - 0.45f * Icon, ICY + 0.15f * Icon, C, T);
			break;
		}
		// Round 2 (bLeanPanels): the ant's pose and colour say the state; no word.
		if (!bLeanRow) DrawTextAt(Label, ICX + 0.5f * Icon + 4.f * Scale, PY, C, SecondaryText(Scale), Font);
	}
	DrawShiftTag(D, X + W, PY, Scale);
	if (const AAntPawn* Ant = Cast<AAntPawn>(GetOwningPawn())) DrawCarry(Ant, Scale);
}

void ALeaflineHUD::DrawColonyIcons(const ADayDirector* D, float Scale)
{
	// What the milestones count: everything hauled since the colony began (not what can be spent; that shows at the
	// nest). A leaf pile and the total, a bar toward the next milestone, today's +N and where the next one is.
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	if (!GI) return;
	UFont* Font = GEngine->GetMediumFont();
	const float CX = Canvas->ClipX * 0.5f, Y = (Style.Edge + Style.Padding) * Scale;
	const FString Num = FString::FormatAsNumber(FMath::RoundToInt(ColonyShown));
	const FString Word = TEXT("hauled in all");
	const FString Today = FString::Printf(TEXT("+%.1f today"), D->GetStats().MassHauled);
	const int32 Reached = GI->GetReachedMilestoneCount();
	const bool bNext = Reached < LeaflineUpgrades::MilestoneCount;
	const float NextAt = bNext ? GI->GetMilestoneThreshold(Reached) : 0.f;
	const float PrevAt = Reached > 0 ? GI->GetMilestoneThreshold(Reached - 1) : 0.f;
	// With one tree per stage the second and third milestones move the colony to a new tree; the first does not.
	const FString NextNum = FString::FormatAsNumber(FMath::RoundToInt(NextAt));
	// Round 2 (bLeanPanels): the bar says how far the next milestone is; "new tree at N" stays (the bar does not say that).
	const bool bLeanNext = D->Tuning.bLeanPanels;
	const FString Next = !bNext ? FString() : (GI->IsOneTree() && Reached >= 1 ? FString::Printf(TEXT("new tree at %s"), *NextNum)
		: bLeanNext ? FString() : FString::Printf(TEXT("next milestone at %s"), *NextNum));
	const float Icon = 30.f * Scale, Gap = 8.f * Scale;
	const float NumW = MeasureText(Num, Font, PrimaryText(Scale)).X, WordW = MeasureText(Word, Font, SecondaryText(Scale)).X;
	const float TodayW = MeasureText(Today, Font, SecondaryText(Scale)).X, NextW = Next.IsEmpty() ? 0.f : MeasureText(Next, Font, SecondaryText(Scale)).X;
	const float Row1W = Icon + Gap + NumW + Gap + WordW, Row3W = TodayW + (Next.IsEmpty() ? 0.f : 2.f * Style.Padding * Scale + NextW);
	const float W = FMath::Max(Row1W, Row3W);
	const float BarY = Y + (Style.PrimaryHeight + 8.f) * Scale, BarH = 4.f * Scale, Row3Y = BarY + BarH + 8.f * Scale;
	DrawPanel(CX - 0.5f * W, Y, W, Row3Y + Style.SecondaryHeight * Scale - Y, Scale);
	float RX = CX - 0.5f * Row1W;
	DrawIcon(TEXT("Icon_LeafPile"), RX + 0.5f * Icon, Y + 0.5f * Style.PrimaryHeight * Scale, Icon, Style.Leaf);
	RX += Icon + Gap;
	DrawTextAt(Num, RX, Y, TextColor, PrimaryText(Scale), Font);
	DrawTextAt(Word, RX + NumW + Gap, Y + (Style.PrimaryHeight - Style.SecondaryHeight) * 0.7f * Scale, Style.Muted, SecondaryText(Scale), Font);
	if (bNext && NextAt > PrevAt)
	{
		const float F = FMath::Clamp((ColonyShown - PrevAt) / (NextAt - PrevAt), 0.f, 1.f);
		DrawRect(Style.Track, CX - 0.5f * W, BarY, W, BarH);
		DrawRect(Style.Leaf, CX - 0.5f * W, BarY, W * F, BarH);
		DrawTrackOutline(CX - 0.5f * W, BarY, W, BarH, Scale);
	}
	RX = CX - 0.5f * Row3W;
	DrawTextAt(Today, RX, Row3Y, AccentColor, SecondaryText(Scale), Font);
	if (!Next.IsEmpty()) DrawTextAt(Next, RX + TodayW + 2.f * Style.Padding * Scale, Row3Y, Style.Muted, SecondaryText(Scale), Font);
}
