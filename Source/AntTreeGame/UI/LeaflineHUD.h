#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/Skin.h"
#include "UI/KnotSight.h"
#include "LeaflineHUD.generated.h"

class AAntPawn;
class ADayDirector;
class ALineSystem;
class ABirdSystem;

/** Canvas HUD: stamina, carried load, worker pips, cut arc, context prompts and the end-of-day recap. */
UCLASS()
class ANTTREEGAME_API ALeaflineHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	/** Video recording: suppress every canvas element, including menus and the build line. */
	bool bHideAll = false;

	/** Menu item under P (viewport pixels) as drawn last frame: a nest row 0..upgrade count, MenuResume or MenuQuit. */
	int32 MenuItemAt(const FVector2D& P) const;
	static constexpr int32 MenuResume = 1000;
	static constexpr int32 MenuQuit = 1001;
	static constexpr int32 MenuOptions = 1002;
	static constexpr int32 MenuOptRow = 1100;   // + row: the whole options row (hover selects)
	static constexpr int32 MenuOptMinus = 1200; // + row: the "<" on a value row
	static constexpr int32 MenuOptPlus = 1300;  // + row: the ">" on a value row
	static constexpr int32 MenuCredits = 1003;     // the pause menu's Credits button, and the title's "credits" line
	static constexpr int32 MenuPageBack = 1004;    // the Back button of the credits and controls pages
	static constexpr int32 MenuControls = 1005;    // the pause menu's Controls button

	/** Credits page: scroll by this many 1080p design pixels (clamped to the text when drawn). */
	void ScrollCredits(float DesignPixels);
	/** Credits page just opened: start at this scroll (design pixels; negative = the end), snapped, and log the layout. */
	void ResetCreditsScroll(float DesignPixels);

	/**
	 * A faint line in the bottom-left corner for reproducing what a screenshot shows: build, tree, seed, day and a
	 * pasteable Leaf.Goto with the ant's position and the camera's heading and pitch. Set False in DefaultGame.ini
	 * ([/Script/AntTreeGame.LeaflineHUD]) before the submission build; Leaf.BuildLine toggles it while playing.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "HUD")
	bool bShowBuildLine = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor StaminaColor = FLinearColor(0.78f, 0.86f, 0.45f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor StaminaLockedColor = FLinearColor(0.85f, 0.35f, 0.25f, 0.9f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor TextColor = FLinearColor(0.95f, 0.93f, 0.85f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	FLinearColor AccentColor = FLinearColor(0.45f, 0.85f, 0.95f, 1.f);

private:
	void DrawStamina(const AAntPawn* Ant, float Scale, float Dt);
	void DrawDayInfo(const ADayDirector* D, float Scale);
	void DrawCarry(const AAntPawn* Ant, float Scale);
	/**
	 * Leaf.HudIcons 1 (default): the wind panel and the carry read-out with animated icons (wind arrow with streaks that
	 * pulse before a gust and shake in it, exposure and bird icons, a leaf for the load, a claw while gripping) and a
	 * short word each. Leaf.HudIcons 0 draws today's text panel unchanged.
	 */
	void DrawWindIcons(const ADayDirector* D, const class AWindSystem* Wind, float Scale);
	/** U1 (FDayTuning::bLeanWindPanel): the wind panel as icons and at most one urgent line; bIcons false: the text HUD's short words. */
	void DrawWindLean(const ADayDirector* D, const class AWindSystem* Wind, float Scale, bool bIcons);
	/** F4 (FDayTuning::bPanelShortLines): the lean panel as one short state line per topic, each beside its icon. */
	void DrawWindShort(const ADayDirector* D, const class AWindSystem* Wind, float Scale, bool bIcons);
	void DrawCarryIcons(const AAntPawn* Ant, float Scale);
	/** Icon versions of the day panel (an ant per worker in its state's colour and pose) and the colony counter (a leaf
	 *  pile, "N hauled in all", today's +N and a bar toward the next milestone). */
	void DrawDayPanelIcons(const ADayDirector* D, float Scale);
	void DrawColonyIcons(const ADayDirector* D, float Scale);
	/** O4: the cycle key's icon and "shift" right of the day panel (content right edge PanelRight) while it would switch ants. */
	void DrawShiftTag(const ADayDirector* D, float PanelRight, float Y, float Scale);
	/** A white icon from UIRaw (Tools/ui_icons.py) centred at CX, CY, tinted and turned; false if it is missing. */
	bool DrawIcon(const TCHAR* Name, float CX, float CY, float Size, const FLinearColor& Color, float AngleDeg = 0.f, bool bMirrorHorizontal = false);
	void DrawCutArc(const AAntPawn* Ant, float Scale);
	/** O3 (UI/PuffballPointer.cpp): an icon pointing at a world target with its distance, at the screen edge or on the
	 *  target when it is on screen; Slot stacks several pointers on one edge (0 first). */
	bool DrawEdgePointer(const TCHAR* IconName, const FVector& Target, float DistanceCm, const FLinearColor& Color, int32 Slot, float Scale, bool* bOutOnScreen = nullptr, bool bForceEdge = false);
	void DrawPuffballPointer(const AAntPawn* Ant, const ADayDirector* D, float Scale);
	/** N2b, the puff shot (UI/PuffAim.cpp): while the controlled ant aims a puffball, the dotted arc and the landing ring. */
	void DrawPuffAim(const AAntPawn* Ant, float Scale);
	/** U1 (FDayTuning::bNestPointer): the nest icon at the edge on the way home (UI/PuffballPointer.cpp). */
	void DrawNestPointer(const AAntPawn* Ant, const ADayDirector* D, float Scale);
	/** Outline of the leaf the ant would cut, so the player can see the target before pressing cut. */
	void DrawLeafTarget(const AAntPawn* Ant, float Scale);
	/** Outline of one leaf's blade. False (nothing drawn) if part of it is behind the camera. */
	bool DrawLeafOutline(int32 LeafIndex, const FLinearColor& Color, float Thickness, const FVector2D& Offset = FVector2D::ZeroVector);
	/** The line: "+N" at the nest, colony counter, line rows, patch read-out and the harvest overlay. */
	void DrawDeliveryPops(const ALineSystem* Lines, float Scale);
	void DrawColonyCounter(const ADayDirector* D, float Scale, float Dt);
	void DrawLineRows(const ADayDirector* D, const ALineSystem* Lines, float Scale);
	void DrawPatchPreview(const AAntPawn* Ant, const ALineSystem* Lines, float Scale);
	void DrawHarvest(const ADayDirector* D, const ALineSystem* Lines, float Scale);
	/** While cutting: the line the piece will tear along (the part of the bite circle inside the blade), growing with it. */
	void DrawCutLine(const AAntPawn* Ant, float Scale);
	void DrawPrompt(const AAntPawn* Ant, const ADayDirector* D, float Scale);
	/** A short banner when a worker sets out ("Worker 2 of 3 sets out"; the first of the day also names the tree). */
	void DrawShiftBanner(const ADayDirector* D, float Scale, float Dt);
	void DrawRecap(const ADayDirector* D, float Scale);
	void DrawTitle(const ADayDirector* D, float Scale);
	void DrawNest(const ADayDirector* D, float Scale);
	void DrawEndCard(const ADayDirector* D, float Scale);
	void DrawMoveCard(const ADayDirector* D, float Scale);
	void DrawPause(float Scale);
	/** Pause page 2: the rows of credits.txt (UI/Credits.h) in a scrolling window, and Back. */
	void DrawCredits(float Scale);
	/** Pause page 3: each action's buttons for the device in use (prompt tokens, PromptIcons.h) and Back. */
	void DrawControls(float Scale);
	void DrawColonyMeter(float CenterX, float Y, float Width, float Scale);
	/** Text may hold button tokens ("Hold {Cut}: cut", "{orclick}"): drawn as icons for the device in use (PromptIcons.h). */
	void DrawTextCentered(const FString& Text, float CenterX, float Y, const FLinearColor& Color, float TextScale, UFont* Font);
	void DrawTextAt(const FString& Text, float X, float Y, const FLinearColor& Color, float TextScale, UFont* Font);
	FVector2D MeasureText(const FString& Text, UFont* Font, float TextScale) const;
	/** Two measured text heights, in 1080p design pixels; both use the existing engine font. */
	float SecondaryText(float Scale) const;
	float PrimaryText(float Scale) const;
	/**
	 * Coordinates describe the content; the shared padding is added outside it. Drawn from the skin image of that kind
	 * when there is one (UI/Skin.h), otherwise flat in Style.Panel.
	 */
	void DrawPanel(float X, float Y, float W, float H, float Scale, float Alpha = 1.f, LeafSkin::EKind Kind = LeafSkin::EKind::Group);
	/** A thin light-green outline just outside a meter track, only while a Group skin is active (flat UI unchanged). */
	void DrawTrackOutline(float X, float Y, float W, float H, float Scale, float Alpha = 1.f);
	/** A skin image stretched over a rectangle in nine slices; every slice edge on a whole pixel, so no seams. */
	void DrawNineSlice(const LeafSkin::FImage& Image, float X, float Y, float W, float H, float Scale, float Alpha);
	/** A menu row's background: the selected or idle button image, or flat (Style.Selection when selected, else nothing). */
	void DrawButtonBack(float X, float Y, float W, float H, float Scale, bool bSelected);
	TArray<FString> WrapText(const FString& Text, float Width, float TextScale) const;
	float DrawWrappedText(const FString& Text, float CX, float Y, float Width, const FLinearColor& Color, float TextScale, float Scale);
	/** The height DrawWrappedText would return, without drawing (panels sized to their content). */
	float WrappedHeight(const FString& Text, float Width, float TextScale, float Scale) const;
	/** Swatch (alpha > 0): a trail's colour swatch before the first row, for lines that name a trail by its colour. */
	void DrawTextPanel(const FString& Text, float CX, float Y, const FLinearColor& Color, float TextScale, float Scale,
		float Alpha = 1.f, float MaxWidth = 900.f, const FLinearColor& Swatch = FLinearColor::Transparent);
	/** A trail's colour swatch (as on the day panel's rows), edged in faint text colour; X its left edge, CY its centre. */
	void DrawTrailSwatch(const FLinearColor& Color, float X, float CY, float Scale, float Alpha = 1.f);
	bool UsingPad() const;
	void DrawBuildLine(const class AAntPawn* Ant, const class ADayDirector* D, float Scale);
	void DrawArc(float CX, float CY, float Radius, float From01, float To01, const FLinearColor& Color, float Thickness);

	struct FMenuHit
	{
		FBox2D Box;
		int32 Id = INDEX_NONE;
	};
	TArray<FMenuHit> MenuHits; // rebuilt every frame by the menu screens
	void AddMenuHit(float X, float Y, float W, float H, int32 Id) { MenuHits.Add({ FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)), Id }); }
	/** The mouse cursor is showing and over this item. */
	bool IsHovered(int32 Id) const;

	// Credits page scroll in 1080p design pixels: the target, the eased value drawn, and the most there is to scroll
	// (from the last frame drawn; negative before that).
	float CreditsScroll = 0.f;
	float CreditsScrollShown = 0.f;
	float CreditsMaxScroll = -1.f;
	bool bCreditsJustOpened = false;

	// Wind exposure of the ant's spot, sampled a few times a second (it marches the field); the panel, the prompt and the
	// screen-edge warnings share it (SampleExposure, once a frame).
	float ExposureShown = -1.f;
	float ExposureTimer = 0.f;
	uint64 ExposureFrame = 0;
	void SampleExposure(const class UAntMovementComponent* M, const class AWindSystem* Wind);
	/** Sampled with ExposureShown: the ant stands in a shelter knot (FTreeParams::bKnots; the "in a knot, safe" line). */
	bool bKnotShown = false;
	/** The knot hint (once a session, when a gust warning starts with a knot within 8 m): shown until this real time. */
	float KnotHintUntil = -1.f;
	bool bKnotHintWarnSeen = false;
	/** The one-time knot hint, top centre; bBlocked (a goal or the bird's hint shows) neither starts nor draws it. False:
	 *  nothing drawn. */
	bool DrawKnotHint(const AAntPawn* Ant, const ADayDirector* D, float Scale, bool bBlocked);
	/** F6 (FDayTuning::bKnotFirstSight): "A knot in the bark. ...", once per save, the first time a knot has been clearly on
	 *  screen for a second in calm weather (hint queue, in reach). Sight: this frame's on-screen test (LeafKnotSight). */
	bool DrawKnotFirstSight(const AAntPawn* Ant, const ADayDirector* D, const LeafKnotSight::FResult& Sight, float Scale, bool bBlocked);
	/** W1 follow-up (FCleanCutTuning::bPrizeCarryPrompts): "Grip! {Grip}", top centre, the hint queue's first danger line,
	 *  while a gust warning or gust is on and the controlled prize carrier walks or rides on red bark. Every gust; the first
	 *  showing of each gust is logged. True: drawn. */
	bool DrawPrizeGripHint(const AAntPawn* Ant, const ADayDirector* D, float Scale);
	/** R1's amber hint (once per save, the first time a cut reads amber): shown until this real time, top centre. */
	float AmberHintUntil = -1.f;
	/** R1's tint hint: shown until then; whether this cut has been counted already (cleared when no cut is up). */
	float TintHintUntil = -1.f;
	/** W1: the prize hint without the hint queue (real time it shows until). */
	float PrizeHintUntil = -1.f;
	bool bTintHintCounted = false;
	/** R1: "Too big for the pink trail after all" (after the trail's swatch), shown for a few seconds once a line is committed
	 *  worse than its arc showed (the last line announced, its day, the text, its swatch and until when). */
	int32 AfterAllLine = 0;
	int32 AfterAllDay = -1;
	FString AfterAllText;
	FLinearColor AfterAllSwatch = FLinearColor::Transparent;
	float AfterAllUntil = -1.f;
	/** The bird's three hints (overseer, 28 Nov), each once a game session at its moment: a, the first bird day when it
	 *  first circles; b, the first dive at the player's ant or the first shift prompt for a hunted scout; c, the first day
	 *  after hint a's that it watches yesterday's lines, when it circles. bBlocked (a goal shows) neither starts a nor c
	 *  nor draws. True: a hint was drawn. */
	bool DrawBirdHints(const ABirdSystem* Bird, const AAntPawn* Ant, const ADayDirector* D, float Scale, bool bBlocked);

	int32 BannerShift = -1;
	int32 BannerDay = -1;
	float BannerTime = 0.f;
	FString BannerTitle;
	FString BannerLine;

	// Colony counter value shown (ticks up to the real total); negative until first drawn.
	float ColonyShown = -1.f;
	// Recap reveal clock (real seconds since the recap opened) and whether the last frame was the recap.
	float RecapTime = 0.f;
	bool bWasRecap = false;

	float StaminaShown = 1.f;
	float StaminaAlpha = 0.f;
	float SpareFloat = 0.f;

	// The large ride prompt (FDayTuning::bBigRidePrompt): the ant it is showing for, until that ant leaves the nest or rides.
	TWeakObjectPtr<const AAntPawn> BigRideAnt;
};
