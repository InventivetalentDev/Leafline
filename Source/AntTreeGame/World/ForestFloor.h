#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ForestFloor.generated.h"

class ATreeActor;
class UProceduralMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** One struct for the floor's numbers (cm). */
USTRUCT(BlueprintType)
struct FForestFloorTuning
{
	GENERATED_BODY()

	/** The bare clearing (nothing at all) is the union of: a disc round the trunk axis (at least this, or 1.6 x the flared
	 *  trunk radius + 200), a disc round every nest spot (NestClear), a corridor of CorridorHalf either side of the line
	 *  from every nest spot to the trunk, and a band of RootBand beyond every root's own radius. Its edge is wavy by up to EdgeWave. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float TrunkClear = 1100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float RootBand = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float NestClear = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float CorridorHalf = 350.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float EdgeWave = 150.f;
	/** Past the clearing, leaves only lie flat (a few mm above the ground) for this much more. Curled and tilted leaves,
	 *  grass and twigs start beyond it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clearing") float FlatRing = 150.f;
	/** Outer edge of the scattered litter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") float LitterRadius = 14000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") int32 RingLeaves = 1800;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") int32 OuterLeaves = 1200;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") float LeafLengthMin = 55.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") float LeafLengthMax = 150.f;
	/** Fraction of the leaves that are small fragments (8 to 24 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") float FragmentFraction = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") int32 Tufts = 2400;
	/** Most grass clumps lie between the clearing and this distance from the trunk axis (cm); 12% reach the litter radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float GrassRadius = 7000.f;
	/** Grass clumps thin out with e^(-d / this) with the distance d beyond the bare ground (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float GrassFalloff = 2200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") int32 FarTufts = 450;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float FarRadius = 30000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float BladeHeightMin = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float BladeHeightMax = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") int32 Twigs = 90;
	/** Flat leaves' height above the ground (cm): below the trail ribbons (1.2 cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Litter") float FlatLift = 0.15f;

	/** L4 (Game Off, 28 Nov; Leaf.FloorL4, off by default): worn paths from every nest spot to the trunk and to the two roots
	 *  beside it. Visual only: litter on a path is mostly left out and the rest lies flat, no grass or twigs grow on it, and
	 *  the ground shows a bare packed tone if M_Ground3 exists (Tools/materials/ground3_path.hlsl). The walking field and
	 *  everything else on the floor are unchanged (drop decisions use a hash, not the floor's random stream). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") bool bWornPaths = false;
	/** Half width of a path's bare core (cm); the edge fades over PathEdge beyond it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathHalf = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathEdge = 80.f;
	/** A path wanders off its straight line by up to this (cm), in waves of PathWave (cm); zero at both ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathWobble = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathWave = 700.f;
	/** Share of the litter left out in a path's core (the rest lies flat); it falls to 0 across the edge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathDrop = 0.85f;
	/** Strength of the ground material's bare tone on the path (M_Ground3's PathAmount). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathTone = 0.8f;
	/** Length (cm) of the trails out through the litter, from each nest spot away from the trunk and on from each root's end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float PathOuter = 2500.f;
	/** U1 round 2 (4b): the path from the nest (spot 0) to the trunk's foot wider, as two more strands beside it
	 *  NestPathSpread x PathHalf to each side (M_Ground3 has one width for every path, so width comes from strands; the
	 *  bare tone cannot be paler per path without a material change). Off by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") bool bNestPathWide = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Paths") float NestPathSpread = 0.8f;

	/** L4: low shrubs (no collision) between the grass and the grove's understory, outside the walking boundary (70 m plus
	 *  8 m), so beyond every corridor, path and route. A few woody stems, a dark core and a shell of leaves each. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") bool bShrubs = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") int32 Shrubs = 44;
	/** Distance of a shrub's foot from the trunk axis (cm). ShrubMin keeps the whole crown beyond the walking boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") float ShrubMin = 8800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") float ShrubMax = 16000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") float ShrubHeightMin = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") float ShrubHeightMax = 1100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") int32 ShrubLeaves = 360;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shrubs") bool bShrubShadows = true;
};

/**
 * The forest floor: a leaf-litter clearing kept open by the colony, with sparse litter, grass tufts and twigs round it.
 * Visual only (no collision, the walking field is not touched), generated once per tree seed in its own procedural
 * meshes (not through LeafSet, so saves and the leaf count are unaffected). Spawned by the game mode; it builds when
 * the tree has grown and rebuilds when the tree's seed changes. Leaf.Floor 0|1 hides or shows it.
 */
UCLASS()
class ANTTREEGAME_API AForestFloor : public AActor
{
	GENERATED_BODY()

public:
	AForestFloor();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor")
	FForestFloorTuning Tuning;

	void SetFloorEnabled(bool bOn);
	/** Rebuild on the next tick (after Leaf.Tune floor or Leaf.FloorL4). */
	void MarkDirty() { BuiltSeed = INT32_MIN; }
	bool IsFloorEnabled() const { return bEnabled; }

	/** Debug (Leaf.FloorView): log how many near tufts lie in a 60 degree cone from a world point along a yaw, by 5 m of distance. */
	void LogView(const FVector& From, float YawDeg) const;

private:
	void Build(const ATreeActor& Tree);
	void Clear();
	void BuildShrubs(const ATreeActor& Tree, float ClearR);
	bool bPathsApplied = false;   // the tree's ground was given this floor's paths (M_Ground3)

	bool bEnabled = true;
	TArray<FVector2D> NearTufts;   // world XY of the near tufts, for Leaf.FloorView
	int32 BuiltSeed = INT32_MIN;

	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Sectors;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mats;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> ShrubComps;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> ShrubMats;
	UPROPERTY() TObjectPtr<UMaterialInterface> BasicMaterial;
};
