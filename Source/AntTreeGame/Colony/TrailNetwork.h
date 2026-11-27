#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Colony/ColonyTypes.h"
#include "TrailNetwork.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class FTreeField;

/** How BuildShortRoute takes the wandering out of a walk (FDayTuning::bShortLines, ShortcutReach, ShortcutDetour). */
struct FShortRouteRules
{
	/** Longest straight step over bark the walk did not cover (cm). */
	float Reach = 150.f;
	/** A straight step is only tried where the walk between its two ends is at least this many times as long (and 25 cm
	 *  longer): it cuts out detours, never the player's own curves. */
	float Detour = 2.f;
	/** Most straight steps tested for one route (a very tangled walk then keeps some of its wandering). */
	int32 MaxTests = 6000;
};

/** What BuildShortRoute did, for the log. */
struct FShortRouteStats
{
	double Walked = 0.0;          // the source path from the nest to where the route leaves it, as walked, plus the last step (cm)
	double Length = 0.0;          // the route (cm)
	int32 Shortcuts = 0;          // straight steps taken over bark the walk did not cover
	double LongestShortcut = 0.0; // cm
	int32 Tests = 0;              // straight steps tested
	int32 Rejected = 0;           // steps that passed the test but failed when laid point by point (route searched again)
	bool bCapped = false;         // MaxTests reached
	double Ms = 0.0;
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
	/** Clears everything, then adds Routes as yesterday's paths (faint, ridable). Call before any worker starts a path. */
	void LoadYesterday(const TArray<FSavedTrail>& Routes);
	bool IsYesterdayPath(int32 Path) const;
	int32 NumYesterdayPaths() const;

	int32 NumPaths() const { return Paths.Num(); }
	const TArray<FTrailPoint>& GetPoints(int32 Path) const { return Paths[Path].Points; }

	/**
	 * Nearest point of any path within Reach of P, preferring the path whose outward direction (away from the nest)
	 * best matches PreferredDir. Returns false if there is none.
	 */
	bool FindRideStart(const FVector& P, float Reach, const FVector& PreferredDir, int32& OutPath, int32& OutIndex, int32 ExcludePath = INDEX_NONE) const;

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
	 * Short routes (P2, FDayTuning::bShortLines): the same start as BuildReturnRoute, then the shortest way to the nest over
	 * that path's own points, where a step is either along the walk (either way: bark it walked) or a straight step of up
	 * to Rules.Reach between two points of it whose walk between them is a detour (Rules.Detour). A straight step must
	 * pass CanCross and stay within 10 cm of the bark at every 10 cm with the surface facing the same way as at its ends,
	 * so no step changes the side of a trunk or bough or hops to other bark: loops and side trips go, the side the
	 * player took stays. Straight steps are laid as points every 10 cm on the walking field at the trail's height (Field).
	 * OutRoute[0] is at the nest, the last point is P.
	 */
	void BuildShortRoute(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
		TFunctionRef<bool(const FVector&, const FVector&)> CanCross, const FTreeField& Field, const FShortRouteRules& Rules,
		TArray<FTrailPoint>& OutRoute, FShortRouteStats* OutStats = nullptr) const;

	/**
	 * A line's route as a path of its own (P2): the merge test leaves it undrawn wherever a trail is already drawn, so
	 * only its straight steps add ribbon. Ridden, followed home and saved as one of yesterday's routes like any other path;
	 * left out of DrawnLength. Returns its index.
	 */
	int32 AddRoutePath(const TArray<FTrailPoint>& Route);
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
	 * R1 (the cut arc judges the trail): draws the stretches of Path (point ranges, first and last inclusive, as X and Y),
	 * and every drawn trail within MergeDistance of them, in Color at full brightness until cleared (Path INDEX_NONE or no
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
