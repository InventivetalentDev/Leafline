#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LeaflinePlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class AAntCamera;
class AAntPawn;

/** Bit per button action, for edge detection. */
namespace LeafButtons
{
	enum : uint32
	{
		Sprint = 1 << 0,
		Cut = 1 << 1,
		Grip = 1 << 2,
		SendHome = 1 << 3,
		Follow = 1 << 4,
		Cycle = 1 << 5,
		Pause = 1 << 6,
		Drop = 1 << 7, // the bird's bait (tier 2): put the carried piece down
		Cancel = 1 << 8, // F2: while aiming a puffball, keep it (right mouse, the pad's B)
	};
}

/** Creates input in code (no input assets), owns the ant camera and feeds input to the controlled ant. */
UCLASS(Config = Game)
class ANTTREEGAME_API ALeaflinePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALeaflinePlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnPossess(APawn* InPawn) override;
	/** Watches which device was used last, for the HUD's button icons. */
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/** The last input came from a gamepad (button, stick or trigger), not the keyboard or mouse: prompts show pad icons. */
	bool IsUsingGamepad() const { return bUsingGamepad; }

	AAntCamera* GetAntCamera() const { return AntCamera; }
	AAntPawn* GetAnt() const;

	/** Buttons held this frame / pressed this frame (LeafButtons bits). */
	uint32 GetButtonsHeld() const { return ButtonsHeld; }
	uint32 GetButtonsPressed() const { return ButtonsPressed; }

	/** Tab / LB held past this long (s) shows the wind map until let go; a shorter tap switches workers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float WindMapHoldSeconds = 0.25f;

	/** F3 toggles the input view (LeafDebug::bInputViz). Set False in DefaultGame.ini before the submission build. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Debug")
	bool bInputVizKey = true;
	bool IsWindMapShown() const { return bWindMapShown; }
	/** Shows or hides the wind map as holding Tab does (also Leaf.WindMap, for screenshots: the HUD legend then shows too). */
	void ShowWindMap(bool bShow);

	/** Degrees of camera turn per mouse count (the options slider; 0.25 until a playtest found it slow, 15 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float MouseSensitivity = 0.35f;

	/** Degrees per second at full right-stick deflection (160 until a playtest found it slow, 15 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float StickLookRate = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	bool bInvertPitch = false;

	// Pause menu: page 0 is Resume / Controls / Options / Credits / Quit, page 1 the options (sensitivity, invert,
	// volume, graphics, edge warnings, back), page 2 the credits (scrolling text and Back), page 3 the controls (bindings and Back).
	static constexpr int32 PauseRowResume = 0;
	static constexpr int32 PauseRowControls = 1;
	static constexpr int32 PauseRowOptions = 2;
	static constexpr int32 PauseRowCredits = 3;
	static constexpr int32 PauseRowQuit = 4;
	static constexpr int32 NumPauseRows = 5;
	static constexpr int32 NumOptionRows = 6;
	static constexpr int32 CreditsPage = 2;
	static constexpr int32 ControlsPage = 3;
	int32 GetPausePage() const { return PausePage; }
	int32 GetPauseRow() const { return PauseRow; }
	/** The value shown on an options row ("0.25", "On", "80%", "High"). */
	FString GetOptionValueText(int32 Row) const;
	/** The Options row "Edge warnings" (P3, UI/EdgeVignette.*): strength of the screen-edge wind and bird warnings, 0..1. */
	float GetEdgeWarnings() const { return EdgeWarnings; }
	/** Debug (Leaf.PauseMenu): pause and show a page and row of the pause menu; on the credits page the row is the scroll, the controls page ignores it. */
	void DebugShowPauseMenu(int32 Page, int32 Row);
	/**
	 * Pause and show the credits page, scrolled this far (1080p design pixels; negative = the end). From the title screen
	 * Back returns to the title (unpaused), otherwise to the pause menu.
	 */
	void OpenCredits(float Scroll = 0.f);

private:
	void CreateInput();
	void EnsureCamera();
	void HandleButtons(uint32 Pressed);
	/** Tab / LB during play: tap switches workers (on release), hold shows the wind map (AExposureOverlay). */
	void UpdateWindMapButton(uint32 Pressed);
	/** Shows the cursor in menus once the mouse moves (hidden again by keys or stick) and tracks the item under it. */
	void UpdateMenuCursor(bool bMenu, const FVector2D& MouseDelta, int32 Nav);
	/** Left click in a menu: the item under the cursor (nest row, pause button), or "continue" on the other screens. */
	void HandleMenuClick();
	void ActivatePauseRow();
	void CloseCredits();
	void OpenControls();
	/** Back from the options, credits or controls page to its row on the pause menu (from the title: to the title). */
	void CloseSubPage();
	/** Credits page: W/S or the left stick, the arrow keys and d-pad scroll smoothly, the mouse wheel in steps. */
	void ScrollCredits(const FVector2D& Move);
	/** Step an options row up or down (Dir +1 / -1), apply and save it. */
	void ChangeOption(int32 Row, int32 Dir);
	void LoadOptions();
	void SaveOptions() const;

	UPROPERTY(Transient) TObjectPtr<AAntCamera> AntCamera;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookMouseAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SprintAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CutAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> GripAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SendHomeAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FollowAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CycleAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PauseAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DropAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CancelAction;

	uint32 ButtonsHeld = 0;
	uint32 ButtonsPressed = 0;
	double CycleDownAt = -1.0;
	bool bUsingGamepad = false;
	bool bWindMapShown = false;
	bool bPossessedBefore = false;
	TWeakObjectPtr<class ADayDirector> Director;
	float SpareFloat = 0.f;
	int32 SpareInt = 0;
	bool bMenuCursor = false;
	bool bCursorShown = false;
	bool bSwallowClick = false; // a menu click: the held mouse button is not "cut" until released
	bool bSwallowConfirm = false;
	/** Game Off N2: the cut button burst a puffball; it starts no cut until it is let go. */
	bool bSwallowPuffballCut = false;
	/** N2b, the puff shot: the cut button is held to aim the puffball the controlled ant carries (fires on release). */
	bool bPodAiming = false;
	/** O7: the cut button as last given to the ant, and as the engine last had it (for the press and release log). */
	bool bCutOut = false;
	bool bCutEnginePrev = false;
	/** O7: a cut ended by focus loss or pause; the button counts again only once let go. */
	bool bCutNeedsRelease = false;
	/** O7: the poll found the button up while the engine still had it held (logged once per episode). */
	bool bCutStuck = false;
	/** F8: frames in a row the OS has had the cut button up while the cut was held (bCutOsRelease), and the guard ended a
	 *  cut: the button counts again only once the OS has it down again (a new press). */
	int32 CutOsUpFrames = 0;
	bool bCutOsEnded = false;
	/** F8: a fresh press ended a running cut; the button counts again once the engine has it up. */
	bool bCutPressEnded = false;
	/** F8: the cursor is clipped to the window for the cut (bCutOsRelease); whether the game took the capture for it. */
	bool bCutCursorLocked = false;
	bool bCutCursorCaptured = false;
	/** F8: the guard and the fresh press, after the buttons are read (FCleanCutTuning::bCutOsRelease). */
	void ApplyCutOsGuard(class AAntPawn* Ant, uint32& Held, const TCHAR*& OutUpWhy, bool bDebugHold, bool bPress);
	void UpdateCutCursorLock(bool bCutting);
	/** O7: the cut button this frame, polled and filtered (see FCleanCutTuning::bCutPollButtons); OutWhy: why a held or
	 *  pressed button does not count, for the log. */
	bool ReadCutButton(class UEnhancedPlayerInput* Input, bool bMenu, const TCHAR*& OutUpWhy, bool& bOutPress);
	int32 PausePage = 0;
	int32 PauseRow = 0;
	int32 PrevNavX = 0;
	float MasterVolume = 1.f;
	float EdgeWarnings = 1.f;
	int32 HoverItem = INDEX_NONE;
	FVector2D LastCursor = FVector2D(-1.0, -1.0);
	bool bCreditsFromTitle = false; // the credits were opened from the title screen: Back unpauses to it
	int32 CreditsWheel = 0;         // mouse wheel steps since the last frame on the credits page (+ = down)
};
