#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Colony/ColonyTypes.h"
#include "TrailNetwork.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class FTreeField;
class ATreeActor;
struct FTreeSkeleton;

/** How BuildShortRoute takes the wandering out of a walk (FDayTuning::bShortLines, ShortcutReach, ShortcutDetour). */
struct FShortRouteRules
{
	/** Longest straight step over bark the walk did not cover (cm). */
	float Reach = 150.f;
	/** A straight step is only tried where the walk between its two ends is at least this many times as long (and 25 cm
	 *  longer): it cuts out detours, never the player's own curves. */
	float Detour = 2.f;
	/** Most straight steps tested for one search (a very tangled walk then keeps some of its wandering). */
	int32 MaxTests = 6000;
	/** Time one search may take before it tests no more steps and finishes on the ones it accepted (ms; the soak: a
	 *  wandering 126 m walk took 185 ms, one frame). 0: no limit. */
	float MaxMs = 60.f;
	/** O7 / P2-R1 (the cut arc, FCleanCutTuning::bRouteSearchSliced): > 0 makes the search resumable: this call searches
	 *  for at most this long (ms), and if it is not done it returns no route (FShortRouteStats::bPending) and the next call
	 *  on the same walk and start goes on where it stopped. A sliced search has no MaxMs: it runs to the end, over as many
	 *  frames as it needs, so its route is the one an unlimited search finds. 0: one call, MaxMs as above. */
	float SliceMs = 0.f;
};

/** What BuildShortRoute did, for the log. */
struct FShortRouteStats
{
	double Walked = 0.0;          // this scout's walk from the nest to where the route leaves it, plus the last step (cm)
	double Length = 0.0;          // the route (cm)
	int32 Shortcuts = 0;          // straight steps in the route (laid point by point over bark the walk did not cover)
	double LongestShortcut = 0.0; // cm
	int32 Tests = 0;              // straight steps given the quick test in the search
	int32 Laid = 0;               // straight steps laid and checked point by point in the search (the strict test)
	int32 Rejected = 0;           // of those, steps the strict test refused
	int32 Queued = 0;             // straight steps the search could take (the 24 that save the most per point)
	int32 Rounds = 0;             // lazy search rounds (search, then test the steps on the route found)
	bool bCapped = false;         // a cap was reached (MaxTests or the queue): some wandering may stay
	bool bCached = false;         // steps tested by an earlier search on this walk were reused (Reused of them)
	int32 Reused = 0;
	bool bShared = false;         // the start lies on the last route found on this walk: its rest was taken
	bool bConnectorLaid = false;  // the last stretch to P was laid and checked (P not on the walk itself)
	bool bRawWalk = false;        // nothing of this scout's own qualified: its raw walk was used
	double Ms = 0.0;              // this call
	double SearchMs = 0.0;        // the search itself (when it ran or was cached)
	double GraphMs = 0.0;         // of that, finding each point's straight steps (once per walk)
	double TestMs = 0.0;          // and testing steps (the quick and the strict test)
	bool bOutOfTime = false;      // MaxMs ran out: the route uses the steps accepted by then (some wandering may stay)
	bool bPending = false;        // SliceMs: the search is not done yet (no route); call again next frame
	int32 Frames = 0;             // SliceMs: calls the search has taken so far (1: done in one)
};

/**
 * Every worker's recorded path for the day, drawn as thin ribbons. A new path only adds ribbon where it is not already
 * on an existing trail, so overlapping routes do not stack. Returning ants walk home along the nearest scent line,
 * loops cut out (BuildReturnRoute).
 */
UCLASS()
class ANTTREEGAME_API ATrailNetwork : public AActor
{
	GENERATED_BODY()

public:
	ATrailNetwork();

	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	TObjectPtr<UMaterialInterface> TrailMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	FLinearColor TrailColor = FLinearColor(0.20f, 0.80f, 0.90f);

	/** M_Trail and M_TrailSmoke show vertex RGB times this (vertex colours stop at 1): line colours are written divided by
	 *  it. Must match the materials' multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float ColorGain = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float Width = 7.f;

	/** Height of the ribbon above the surface (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float Lift = 1.2f;

	/**
	 * Smoke look: a second, upright ribbon along the trail, this tall (cm), crossing the flat one so the trail reads as a
	 * thin haze from the side too. Its UV.x runs 2 (bark) to 3 (top) so M_Trail can tell it from the flat ribbon (0..1).
	 * 0: no upright ribbon (the flat ribbon only, as before).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float SmokeHeight = 6.f;
	/** SmokeHeight that SetSmoke(true) restores. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float SmokeLookHeight = 6.f;

	/** Smoke look (M_TrailSmoke and the upright ribbon) or the plain ribbon (M_Trail, no upright); rebuilds every chunk. */
	void SetSmoke(bool bOn);
	bool IsSmoke() const { return SmokeMaterial && TrailMaterial == SmokeMaterial; }

	/** A point closer than this to another path's ribbon is not drawn again (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float MergeDistance = 18.f;

	/** Ribbon brightness of yesterday's trails (0..1). SetLineGlow never changes it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	float YesterdayGlow = 0.3f;

	/** bDraw false: the point is part of the path (rides, routes home) but never drawn or counted in the trail laid (a
	 *  copy of an existing route, ADayDirector::TakeOver). */
	int32 StartPath(const FVector& Pos, const FVector& Normal, bool bDraw = true);
	void AddPoint(int32 Path, const FVector& Pos, const FVector& Normal, bool bDraw = true);
	void ClearAll();

	// Yesterday's trails (one tree per stage): at day end today's routes are kept; the next day they load as one faint,
	// ridable set with no lines attached, and they are dropped when that day ends or on a move.
	/** Today's routes (not yesterday's), for the save. */
	void ExportToday(TArray<FSavedTrail>& Out) const;
	/** Clears everything, then adds Routes as yesterday's paths (faint, ridable). Call before any worker starts a path.
	 *  bWithRouteTrails false leaves out the lines' short-route trails (FSavedTrail::bRoute; short routes off). */
	void LoadYesterday(const TArray<FSavedTrail>& Routes, bool bWithRouteTrails = true);
	bool IsYesterdayPath(int32 Path) const;
	int32 NumYesterdayPaths() const;

	int32 NumPaths() const { return Paths.Num(); }
	const TArray<FTrailPoint>& GetPoints(int32 Path) const { return Paths[Path].Points; }

	/**
	 * Nearest point of any path within Reach of P, preferring the path whose outward direction (away from the nest)
	 * best matches PreferredDir. A line's short-route trail in reach always wins over a walk (riding takes the short way,
	 * also when facing down an old detour). Returns false if there is none. MinLeft: only paths with at least that much
	 * left (cm) after their point nearest P count (a ride's start: a short spur at a fork must not hide a longer trail in
	 * reach, and at a trail's end there is nothing to ride, not even from a point a little way back).
	 */
	bool FindRideStart(const FVector& P, float Reach, const FVector& PreferredDir, int32& OutPath, int32& OutIndex, int32 ExcludePath = INDEX_NONE,
		float MinLeft = 0.f, int32 Direction = 1) const;
	/**
	 * A ride's forks (P6): OutForks[i] is 1 at the point of Path where another path (not Path, not ExcludePath) leaves it
	 * or joins it: the last (or first) point within Radius, if that path gets farther than 1.6 x Radius within 3 m after
	 * (or before) it without coming back. So a gentle split counts (about 3 degrees and more), and a trail running
	 * alongside at about Radius never does.
	 */
	void FindForks(int32 Path, int32 ExcludePath, float Radius, TArray<uint8>& OutForks) const;

	/**
	 * The way home from P. Starts at the trail point within Reach (on any path, facing the same way as Normal) that is
	 * nearest the nest along its own path, then follows that path back, skipping loops: wherever an earlier point of the
	 * same path lies within about 35 cm, it jumps there instead of retracing the detour. OutRoute[0] is at the nest, the
	 * last point is P. Empty if OwnPath is invalid and no trail is in reach. CanCross(A, B) says whether the straight
	 * line from A to B stays on the bark; jumps that fail it are not taken (the follower would cut through the air).
	 */
	void BuildReturnRoute(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
		TFunctionRef<bool(const FVector&, const FVector&)> CanCross, TArray<FTrailPoint>& OutRoute) const;

	/**
	 * Short routes (P2, FDayTuning::bShortLines). Only this scout's own walk (OwnPath) is used: never another worker's
	 * trail or yesterday's, so the side the scout chose (shelter) is kept. The shortest way from the nest over the walk's
	 * points, where a step is either along the walk (either way: bark it walked) or a straight step between two of its
	 * points: a loop step (within 35 cm) or, up to Rules.Reach, one whose walk between its ends is a detour
	 * (Rules.Detour). A straight step is laid as points every 5 cm on the walking field at the trail's height, and every
	 * laid segment is checked every 1.25 cm (CheckShortcut): never inside the wood, never more than 3.5 cm off it, on one
	 * branch or across a junction between a branch and its parent, with the surface facing the way the step's ends face.
	 * Anything else is refused. The search runs from the nest over the whole walk and is kept until the walk grows, so the
	 * walk home and the line share it. The route starts at the walk's point nearest P (within 30 cm; else the loops-only
	 * route, logged). OutRoute[0] is at the nest, the last point is P.
	 */
	void BuildShortRoute(const FVector& P, const FVector& Normal, int32 OwnPath, const ATreeActor& Tree, const FShortRouteRules& Rules,
		TArray<FTrailPoint>& OutRoute, FShortRouteStats* OutStats = nullptr) const;

	/**
	 * The strict test for one straight step (BuildShortRoute's, also for Leaf.ShortcutCheck on a made-up field): lays A-B
	 * as points every 5 cm on Field at the trail's height and checks every laid segment, A and B included, every 1.25 cm.
	 * False (OutWhy says why) if a point will not land within 10 cm of the straight line, faces another way than the
	 * ends, or a sample is inside the wood, more than 3.5 cm off it, or on a branch not joined to the one before it
	 * (same branch, parent or child; the ground with a trunk or root). OutLaid gets the points between A and B.
	 */
	static bool CheckShortcut(const FTreeField& Field, const FTreeSkeleton& Skeleton, const FTrailPoint& A, const FTrailPoint& B,
		TArray<FTrailPoint>* OutLaid = nullptr, double* OutLength = nullptr, const TCHAR** OutWhy = nullptr, double* OutMaxAbove = nullptr);

	/** Short routes' start: of Walk's points within 30 cm of P facing the way Normal faces, nearest first, the first that
	 *  is P itself or whose stretch to P passes CheckShortcut (OutConnector: the laid points between). INDEX_NONE if none.
	 *  Only Walk is looked at: no other trail can supply the start. */
	static int32 PlanShortStart(const FTreeField& Field, const FTreeSkeleton& Skeleton, const TArray<FTrailPoint>& Walk,
		const FVector& P, const FVector& Normal, TArray<FTrailPoint>& OutConnector);
	/** Short routes' fallback: Walk as walked, from the nest to its point nearest P, then P only if the stretch to it is P
	 *  or passes CheckShortcut. Never another trail. */
	static void RawWalkRoute(const FTreeField& Field, const FTreeSkeleton& Skeleton, const TArray<FTrailPoint>& Walk,
		const FVector& P, const FVector& Normal, TArray<FTrailPoint>& OutRoute);

	/** A walk may pass from branch A to branch B at point At (INDEX_NONE: the ground): the same branch; a branch and its
	 *  parent, only at their junction ring (within the child's radius plus its blend or fillet radius plus 4 cm of where the
	 *  child's axis comes out of the parent's surface, or inside the inner fillet zone); the ground and a trunk or root,
	 *  only within 1.5 m of the ground. Two branches that are merely close are not joined, however near the junction. */
	static bool BranchesJoined(const FTreeSkeleton& Skeleton, double GroundZ, int32 A, int32 B, const FVector& At);

	/**
	 * A line's route as a path of its own (P2): the merge test leaves it undrawn wherever a trail is already drawn, so
	 * only its straight steps add ribbon. Ridden, followed home and saved as one of yesterday's routes like any other path;
	 * left out of DrawnLength. Returns its index.
	 */
	int32 AddRoutePath(const TArray<FTrailPoint>& Route);
	/** Short routes on (FDayTuning::bShortLines, set by the director every frame): off, the lines' short-route trails are
	 *  left out of ride starts and of the loops-only route's start, as if they were not there. */
	void SetRouteTrails(bool bOn) { bRouteTrails = bOn; }
	bool IsRoutePath(int32 Path) const { return Paths.IsValidIndex(Path) && Paths[Path].bRoute; }

	/** Total drawn trail length (cm). */
	float DrawnLength() const;

	/**
	 * Brightness of the ribbon by line: every drawn stretch within MergeDistance of a line's route takes the brightest
	 * glow of the lines that use it (0..1, vertex alpha in M_Trail); stretches on no line take NoLine. Only chunks whose
	 * brightness changed are rebuilt.
	 */
	void SetLineGlow(const TArray<const TArray<FTrailPoint>*>& Routes, const TArray<float>& Glow, float NoLine);
	/** The same, also colouring each line's stretches (vertex RGB: Colors parallel to Routes; NoLineColor elsewhere and on
	 *  yesterday's trails). Where lines share a stretch, the brightest takes it, the lower-numbered on a tie. */
	void SetLineGlow(const TArray<const TArray<FTrailPoint>*>& Routes, const TArray<float>& Glow, float NoLine,
		const TArray<FLinearColor>& Colors, const FLinearColor& NoLineColor);

	/** Where the way home from P starts (BuildReturnRoute's and BuildShortRoute's start): a path and a point on it. */
	bool FindHomeRouteStart(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
		TFunctionRef<bool(const FVector&, const FVector&)> CanCross, int32& OutPath, int32& OutIndex) const
	{
		return FindRouteStart(P, Normal, OwnPath, Reach, CanCross, OutPath, OutIndex);
	}

	/**
	 * R1 (the cut arc judges the trail): draws the stretches of Path (point ranges, first and last inclusive, as X and Y)
	 * (that path only, never another trail's ribbon nearby) in Color at full brightness until cleared (Path INDEX_NONE or no
	 * stretches). Only the chunks that change are rebuilt.
	 */
	void SetRouteTint(int32 Path, const TArray<FIntPoint>& Stretches, const FLinearColor& Color);

private:
	struct FPath
	{
		TArray<FTrailPoint> Points;
		TArray<uint8> Drawn;
		TArray<float> Dist;              // distance along the path to each point (cm)
		TArray<float> Glow;              // ribbon brightness at each point (SetLineGlow)
		TArray<FLinearColor> Color;      // ribbon colour at each point: its line's (SetLineGlow), vertex RGB
		TSet<int32> GlowDirtyChunks;
		int32 DirtyFromChunk = INDEX_NONE; // only the growing tail is rebuilt
		bool bYesterday = false;         // loaded from the save: faint, drawn lower, ignored by today's merge test
		bool bRoute = false;             // a line's short route (AddRoutePath), not a worker's walk
		TArray<uint8> Bridge;            // route paths: undrawn points drawn anyway to join a shortcut to the old ribbon
		TArray<FTrailPoint> Shown;       // display only: the points lifted onto junction skirts (filled as chunks are built)
		TArray<uint8> Tint;              // R1: drawn in RouteTintColor (SetRouteTint); empty when nothing is tinted
	};
	FLinearColor RouteTintColor = FLinearColor::Red;
	int32 TintPath = INDEX_NONE;
	TArray<FIntPoint> TintStretches;

	FIntVector Cell(const FVector& P) const;
	/** BuildReturnRoute's start: OwnPath's last point, or the trail point within Reach of P (any path, facing the same way
	 *  as Normal, passing CanCross) nearest the nest along its own path. False if neither exists. */
	bool FindRouteStart(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
		TFunctionRef<bool(const FVector&, const FVector&)> CanCross, int32& OutPath, int32& OutIndex) const;
	/** Ribbon geometry for points [Chunk*ChunkSize, (Chunk+1)*ChunkSize] of a path, in its own mesh section. */
	void RebuildChunk(int32 Path, int32 Chunk);

	/** BuildShortRoute's tested straight steps on one walk, kept until the walk grows, the rules or the tree change, so the
	 *  walk home and the line (sent home together) test each step once. */
	struct FShortSearch
	{
		int32 Path = INDEX_NONE;
		int32 NumPoints = 0;
		int32 Shape = INDEX_NONE;
		float Reach = 0.f;
		float Detour = 0.f;
		TMap<uint64, double> Known;                // tested steps: laid length, or < 0 if refused
		TMap<uint64, TArray<FTrailPoint>> Laid;    // accepted steps' laid points, from the lower to the higher point index
		struct FStep { int32 V; double D; };
		TArray<int32> First;                       // the candidate graph: Steps[First[u] .. First[u + 1]) are point u's
		TArray<FStep> Steps;
		bool bScanCapped = false;                  // a point's scan stopped at MaxScanPerPoint
		TArray<int32> LastChain;                   // the last route found on this walk, nest first (shared by the line)
		/** LastChain came from a search that ran to the end (not cut short by MaxMs). A sliced search only reuses such a
		 *  chain: a timed-out one is dropped and searched again (P2/R1). */
		bool bLastChainComplete = true;
		struct FItem { double F; double G; int32 I; int32 From; bool bStep; };
		/** A sliced search's state between frames (SliceMs > 0): the same steps as SearchShortRoute, resumed. */
		struct FResume
		{
			bool bActive = false;
			int32 Start = INDEX_NONE;
			int32 Phase = 0;                       // 0 the candidate graph, 1 loops, 2 A*, 3 testing a route's steps, 4 done
			int32 GraphU = 0;
			TMap<FIntVector, TArray<int32>> Local;
			TArray<int32> First;
			TArray<FStep> Steps;
			bool bScanCapped = false;
			int32 LoopU = 0;
			int32 LoopTried = 0;
			int32 Round = 0;
			bool bHeapInit = false;
			bool bOnlyKnown = false;
			bool bCapped = false;
			TArray<double> Cost;
			TArray<int32> Prev;
			TArray<uint8> Done;
			TArray<FItem> Heap;
			TArray<int32> Chain;
			int32 TestS = 1;
			int32 Fresh = 0;
			TSet<uint64> Untestable;
			int32 KnownBefore = 0;
			int32 Tests = 0, Laid = 0, Rejected = 0, Rounds = 0, Frames = 0;
			double Ms = 0.0, GraphMs = 0.0, TestMs = 0.0;
		};
		FResume Resume;
	};
	mutable FShortSearch ShortSearch;
	/** The shortest way from point Start of the walk to the nest (point 0) over accepted steps, by lazy search: A* with
	 *  untested steps at their chord length, then the steps on the route found are tested, until a route of accepted steps
	 *  comes out. OutChain nest first. */
	void SearchShortRoute(int32 OwnPath, int32 Start, const ATreeActor& Tree, const FShortRouteRules& Rules,
		TArray<int32>& OutChain, FShortRouteStats& Stats) const;
	/** The same search, resumable (Rules.SliceMs > 0): at most SliceMs this call; true and OutChain when done, false while
	 *  it is not (the state stays in ShortSearch.Resume until the walk, the rules or the start change). */
	bool SearchShortRouteSliced(int32 OwnPath, int32 Start, const ATreeActor& Tree, const FShortRouteRules& Rules,
		TArray<int32>& OutChain, FShortRouteStats& Stats) const;
	/** Point u's candidate straight steps (the 24 that save the most), as SearchShortRoute builds its graph. */
	static void FindPointSteps(const TArray<FTrailPoint>& Pts, const TArray<float>& Dist, const TMap<FIntVector, TArray<int32>>& Local,
		double R, double Detour, int32 u, TArray<FShortSearch::FStep>& OutSteps, bool& bScanCapped);

	static constexpr int32 ChunkSize = 200;
	TMap<FIntPoint, int32> ChunkSection;
	int32 NextSection = 0;

	TArray<FPath> Paths;
	TMap<FIntVector, TArray<FIntPoint>> Grid; // cell -> (path, point index), every point
	float CellSize = 60.f;
	float NoLineGlow = 1.f;
	FLinearColor NoLineColor = FLinearColor(0.30f, 0.95f, 1.10f);
	int32 ShownShape = INDEX_NONE;   // the tree shape the Shown points were lifted on (ATreeActor::GetShapeVersion)
	float RebuildTimer = 0.f;
	bool bRouteTrails = true;
	/** Route paths: mark the undrawn points next to each drawn run (up to the merge distance) to draw, so a shortcut's
	 *  ribbon reaches the old ribbon at a fork. */
	void UpdateBridges(int32 PathIndex);

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> MaterialInUse;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FallbackMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> PlainMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> SmokeMaterial;
};
