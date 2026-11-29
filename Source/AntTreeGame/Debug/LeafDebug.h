#pragma once

#include "CoreMinimal.h"

/** Debug state set by the Leaf.* console commands. Plain globals so Live Coding never has to add class members. */
namespace LeafDebug
{
	/** Constant forward input (0..1) applied on top of the player's input. */
	extern float AutoMove;
	/** Constant sideways input (-1..1, positive = screen right) applied on top of the player's input. */
	extern float AutoStrafe;
	/** Constant camera yaw rate in degrees per second. */
	extern float AutoTurn;
	/** When true, AutoTurn flips direction at random intervals so the walk covers more of the tree. */
	extern bool bAutoWander;
	/** Draw normals and log projection error. */
	extern bool bDebugField;
	/** Seconds left for buttons held by Leaf.Hold (cut, grip, follow). */
	extern float HoldCut;
	extern float HoldGrip;
	extern float HoldFollow;
	extern float HoldCycle;
	/** The player's cut stops growing at this size while held (Leaf.RouteWalk; below 0: grows to the cap as usual). */
	extern float CutStopAt;
	/** O7 tests (Leaf.CutInputTest): the cut button's polled device state (-1 the real device, 0 up, 1 down), frames of
	 *  simulated focus loss, and whether a test drives the input (then the window's own focus is not needed). */
	extern int32 CutTestPhys;
	extern int32 CutTestNoFocusFrames;
	extern bool bCutTestActive;
	/** Leaf.CutInputTest's request: 0 none, 1 lost (a missed release after a 200 ms stall), 2 stall (the release arrives
	 *  in a 200 ms stall), 3 focus, 4 tap, 5 all four in turn; hold seconds. */
	extern int32 CutTestRequest;
	extern float CutTestHold;
	/** F8: Leaf.CutInputTest's options: the button (0 the mouse, 1 the pad's X), a second key held across the release (0 none,
	 *  1 Tab, 2 right mouse), and how many times the mode runs. */
	extern int32 CutTestKey;
	extern int32 CutTestExtra;
	extern int32 CutTestRepeat;
	/** O5 shots (Leaf.CutMark): draw the arc's mark at this size instead of the real limit (below 0: the real one). For the
	 *  tick and mark collision shot only; the label and the log keep the real limit. */
	extern float CutMarkAt;
	/** Prompt icons: -1 follow the device in use, 0 always keyboard and mouse, 1 always pad (Leaf.PadIcons). */
	extern int32 ForcePadIcons;
	/** Input view: where each direction would take the ant, the rule in charge, and the control trace in the log (Leaf.InputViz, F3). */
	extern bool bInputViz;
	/** What the input view shows this frame, filled by the player's ant and drawn by the HUD. */
	struct FInputVizLabel
	{
		FVector Pos = FVector::ZeroVector;
		FString Text;
		FColor Color = FColor::White;
	};
	extern TArray<FString> InputVizLines;
	extern FColor InputVizColor;
	extern TArray<FInputVizLabel> InputVizLabels;
	/** Leaf.ScreenDirLog: log this many frames of W/A/S/D screen angles (both screen-direction mappings) from the player's ant. */
	extern int32 ScreenDirLogs;
}
