#pragma once

#include "CoreMinimal.h"
#include "TreeTypes.generated.h"

/** One control point of a branch centreline. */
struct FTreeNode
{
	FVector Pos = FVector::ZeroVector;
	float Radius = 10.f;
};

/** A branch: control nodes plus the dense centreline samples that both the field and the mesh use. */
struct FTreeBranch
{
	TArray<FTreeNode> Nodes;

	/** Dense samples of the Catmull-Rom curve through Nodes. Field segments and mesh rings sit on these. */
	TArray<FVector> Samples;
	TArray<float> SampleRadius;
	/** Radius without the trunk's ground flare and without the branch collar, one per sample, for the bark shader (its
	 *  cylinder-coordinate noise must not stretch with either). Empty means "use SampleRadius". */
	TArray<float> BarkRadius;
	/** Arc length from the branch start to each sample (cm). */
	TArray<float> SampleDist;

	int32 Parent = INDEX_NONE;
	float ParentT = 0.f;   // 0..1 along the parent's samples
	int32 Level = 0;       // 0 trunk, 1 limb, 2 bough, 3 twig, -1 root
	FBox Bounds = FBox(ForceInit); // sample bounds expanded by radius
	float BlendK = 0.f;    // smooth-min radius used when this branch joins the field
	/** Fillet where the branch leaves its parent (FTreeParams::bFillets; limbs, boughs and roots; 0 = none). Inside the
	 *  junction zone the field blends the branch in with FilletK instead of BlendK: fully within FilletInner of
	 *  FilletCenter (where the axis leaves the parent), easing back to BlendK at FilletOuter. Set after growth from the
	 *  grown shape (no random numbers). */
	float FilletK = 0.f;
	FVector FilletCenter = FVector::ZeroVector;
	float FilletInner = 0.f;
	float FilletOuter = 0.f;
	float Random = 0.f;    // 0..1, per-branch random for shading
	bool bLeafy = false;   // leaves may grow here (levels 2 and 3 above LowestLeafyHeight)
	bool bStub = false;    // a limb broken off short: no boughs grow on it (a landmark)

	float Length() const { return SampleDist.Num() ? SampleDist.Last() : 0.f; }
};

/** Every knob for growing a tree. Units are cm. */
USTRUCT(BlueprintType)
struct FTreeParams
{
	GENERATED_BODY()

	// Trunk
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkHeight = 30000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkRadius = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkTopRadius = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkTaperExp = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkLeanDeg = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkWobble = 0.04f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float FlareMul = 0.75f;      // extra radius fraction at the ground
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float FlareHeight = 600.f;   // e-folding height of the flare
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trunk") float TrunkSinkDepth = 300.f; // trunk starts below ground

	// Roots
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roots") int32 NumRoots = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roots") float RootLength = 2400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roots") float RootRadiusMul = 0.32f;  // of flared trunk radius
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Roots") float RootDipDeg = 18.f;

	// Limbs (level 1)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") int32 NumLimbs = 22;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbStartHeight = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbEndFrac = 0.93f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbLengthMax = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbLengthMin = 1600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbPitchMinDeg = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbPitchMaxDeg = 42.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbRadiusRatio = 0.36f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") float LimbTipRadius = 22.f;
	/** Landmark: one of the lowest limbs is broken off short, a thick bare stub. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Limbs") bool bBrokenLimb = true;

	// Boughs (level 2)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boughs") int32 BoughsPerLimb = 7;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boughs") float BoughLengthFrac = 0.38f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boughs") float BoughRadiusRatio = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boughs") float BoughTipRadius = 8.f;

	// Twigs (level 3)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") int32 TwigsPerBough = 7;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") float TwigLengthMin = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") float TwigLengthMax = 750.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") float TwigRadiusMin = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") float TwigRadiusMax = 16.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Twigs") float TwigTipRadius = 4.f;

	// Leaves
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LowestLeafyHeight = 4000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafSpacingTwig = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafSpacingBough = 115.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafLengthMin = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafLengthMax = 230.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafWidthRatio = 0.46f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float LeafStalk = 18.f;
	/** Leaf spacing multiplier at the lowest leafy branch: the tree is sparse low down (one tree per stage). It eases back
	 *  to 1 over SparseBlendHeight above LowestLeafyHeight. 1 (the default) leaves placement exactly as before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float SparseSpacingMul = 1.f;
	/** Height above LowestLeafyHeight (cm) over which SparseSpacingMul eases back to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float SparseBlendHeight = 0.f;
	/** Where the spacing multiplier M at a twig's start is above 1, the whole twig is left bare with probability
	 *  SparseTwigDrop * (1 - 1 / M): 1 thins low twigs as much as the spacing does, 0 turns it off. Only used when
	 *  SparseSpacingMul != 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float SparseTwigDrop = 1.f;
	/** Multiplier on every leaf's Richness (later trees have richer leaves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float RichnessMul = 1.f;
	/** How Richness rises with height. 0: linearly over the whole crown (1x at the lowest leaf, the height share of 3x at
	 *  the top). Above 0: metres over which the height bonus builds up from the lowest leaf, 1 - exp(-dz / scale), so the
	 *  first layers above the lowest are worth clearly more and the top still reaches 3x. Set from FDayTuning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Leaves") float RichnessHeightScale = 0.f;

	// Growth
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Growth") float AvoidMargin = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Growth") float Gravitropism = 0.08f;

	// Field
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float BlendFrac = 0.3f;   // k as fraction of child radius
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float BlendMax = 30.f;    // cap on k (1.5 AL)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float GroundBlend = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float SampleSpacingFrac = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float SampleSpacingMin = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field") float SampleSpacingMax = 300.f;

	// Nest: a low soil mound around the entrance. Part of the walking field, so ants walk over it instead of through it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") float NestMoundRadius = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") float NestMoundHeight = 7.f;

	// Grove: plain trunks far off in the haze, so the world reads as a forest instead of a disk with an edge.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") int32 GroveCount = 14;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") float GroveMinDistance = 22000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") float GroveMaxDistance = 70000.f;
	/** Leaf clumps per grove crown (around the top and at the limb ends); 0 leaves the trunks bare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") int32 GroveCrownClumps = 9;
	/** Leaves per clump; each is about a quarter of the clump radius long, so this sets how closed the crown looks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") int32 GroveLeavesPerClump = 260;
	/** Understory (Leaf.GroveUnder): smaller grove trees between and in front of the giants, leafy from a quarter of their
	 *  height, so foliage frames the horizon from the nest and the low trunk (the giants' crowns start above that view).
	 *  Grove only: nothing on the play tree, never walked on. Own random stream, so the giants are the same either way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") bool bGroveUnderstory = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") int32 GroveUnderCount = 16;
	/** Past the forest floor's litter and tufts (to 154 m) and every logged landing of a blown-off ant (at most 80 m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") float GroveUnderMinDistance = 17000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") float GroveUnderMaxDistance = 26000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") int32 GroveUnderLeavesPerClump = 160;
	/** Radius of the ground disk (cm). Far enough that the height fog swallows its edge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grove") float GroundRadius = 500000.f;

	// Mesh
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") float AroundSpacing = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") int32 MaxAroundVerts = 128;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") int32 MinAroundVerts = 7;

	// Collars: a branch swells where it leaves its parent (draws no random numbers; the tree stays the same tree).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") bool bBranchCollars = false;
	/** L1 crown top (Leaf.CrownTop): the trunk no longer ends in a bare rounded knob above the last limb. A leafy leader carries
	 *  the trunk on up out of its tip and a ring of short upward boughs leaves its top part, each with twigs and leaves. Grown
	 *  after every other branch from a random stream of its own, so the rest of the tree is the same tree (appended branches
	 *  and leaves; a leaf near the top that the new wood would pass through is left out, which shifts the leaf indices after
	 *  it, so a one-tree save's bites are dropped when the switch changes mid-stage). Off: the tree as before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") bool bCrownTop = false;
	/** Crown top: boughs in the ring (4 since 28 Nov evening: 6 crowded the follow camera at the ring), and the leader's length (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") int32 CrownTopBoughs = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") float CrownLeaderLength = 1800.f;
	/** Extra radius at the point where the branch leaves its parent, as a fraction of the branch's base radius (roots and
	 *  limbs; boughs get 0.8x, twigs 0.5x). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") float CollarAmount = 0.45f;
	/** How far the swelling fades out along the branch, in base radii. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh") float CollarLength = 1.2f;
	/** Roots' bark radius (FTreeBranch::BarkRadius, the cylinder M_TreeBark2's ridges follow): R_exit + RootBarkTaper * (R - R_exit),
	 *  R_exit being the root's radius where it leaves the trunk. A root narrows by about 0.17 cm per cm along near the trunk, faster
	 *  than the bark's along compression (ALONG 0.13 in bark2_bark.hlsl), so with 1 (the radius itself) its plates broke into
	 *  cobbles; 0.15 keeps the ridges long as on the trunk flare. Bark only: no vertex moves (Leaf.RootBark). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh", meta = (ClampMin = "0", ClampMax = "1")) float RootBarkTaper = 0.15f;

	// Fillets: where a limb, bough, twig or root leaves its parent, the mesh gets a skirt that rounds the corner (a field with a
	// larger blend round the junction, which the skirt lies on). Twigs thinner than FilletTwigMinRadius keep their crease. Draws no random numbers, and
	// leaves are placed against the field without fillets, so the tree, its leaf count and leaf order are the same either
	// way (Leaf.Fillets). With bFilletWalk the sim walks on them; without, they are looks only.
	// 14 Nov: with fillets in the walking field, laden recruits stuck at the same junctions every day (69 hauled in twenty
	// Leaf.AutoPlay days against 470 without, Saved/RefShots/bird-baseline/summary.md): followers crept at 1 cm/s along
	// route steps that run through the wood. Fixed in UAntMovementComponent::TickFollow (488 hauled, no rescues).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") bool bFillets = true;
	/** With fillets on, the sim walks on them: the walking field is the field with fillets, so ants climb over the rounded
	 *  junction they see (owner: the fillets add a lot to the visuals). Off: the skirts are looks only and the ants are drawn
	 *  lifted onto them while the sim walks on the field without fillets (Leaf.FilletWalk). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") bool bFilletWalk = true;
	/** Fillet blend radius as a fraction of the child's base radius (the rounding reaches about this far along each surface). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") float FilletFrac = 0.7f;
	/** Multiplier on FilletFrac for boughs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") float FilletBoughMul = 1.f;
	/** Twigs get fillets too (owner, 14 Nov: "small branches should have fillets too"), sized like the others (FilletFrac of
	 *  their base radius), when their base radius is at least this (cm). Thinner ones keep their crease: their fillet would
	 *  be under a centimetre and there are thousands of them (skirt build time). A huge value turns twig fillets off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") float FilletTwigMinRadius = 3.f;
	/** Cap on the fillet blend radius (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") float FilletMax = 150.f;
	/** Blend radius (cm) where the trunk and roots meet the ground, with fillets on (GroundBlend without), and a skirt there.
	 *  0 keeps GroundBlend and builds no ground skirt. Off by default (13 Nov): where a root meets the trunk at the ground the
	 *  ground skirt and the junction skirt overlap and leave a lip; 80 is the tried value (Leaf.Fillets 1 -1 -1 -1 80). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fillets") float FilletGroundK = 0.f;

	// Shelter knots (N1, docs/briefs/gameoff-new-features.md): shallow hollows in the bark where a branch once was. Inside
	// one an ant's exposure is 0 (AWindSystem::GetExposure), so no gust blows it off and the bird cannot pick it. Placed
	// after the tree has grown, from the tree seed with their own random stream, against the walking field: the tree, its
	// leaves and every other random stream are the same with knots on and off. Not saved. Step 1 draws them in the bark
	// material only (M_TreeBark4); the walking field has no dent (Leaf.Knots).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") bool bKnots = true; // on since its tests passed (27 Nov)
	/** Half the hollow's width across the branch (cm): the safe zone and the drawn hollow (about 35 cm across). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotRadius = 17.5f;
	/** Along the branch the hollow is this much longer than across (1: round). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotAspect = 1.25f;
	/** Bark between one knot and the next along the trunk or a limb (cm), drawn at random in this range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotSpacingMin = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotSpacingMax = 900.f;
	/** Fewer knots high in the crown: the spacing grows by this fraction from LowestLeafyHeight to the treetop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotCrownThin = 1.5f;
	/** Only on the trunk and on limbs at least this thick (cm radius). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotMinRadius = 60.f;
	/** No knot within this distance of a nest spot (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotNestClear = 300.f;
	/** No knot's rim within this distance of another branch's bark: none on roots or in a junction (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotBranchClear = 150.f;
	/** No knot lower than this above the ground (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotMinHeight = 150.f;
	/** No two knots closer than this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotMinGap = 400.f;
	// Step 2 (Leaf.KnotDents): a real dent in the walking field at each knot, so the ant sits in the hollow. A smooth offset
	// added to the field inside the knot's oval and its rim only (zero everywhere else, so the field away from knots and
	// every leaf are unchanged); the bark shows it with M_TreeBark5's pixel depth offset (no mesh change). Off until its
	// walks pass.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") bool bKnotDents = false;
	/** Depth of the dent at the knot's centre (cm; the brief allows about 12). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotDentDepth = 6.f;
	/** Height of the raised rim round it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Knots") float KnotDentRim = 2.f;
};

/** A shelter knot (FTreeParams::bKnots): an oval hollow on the bark of the trunk or a limb. */
struct FTreeKnot
{
	/** On the walking surface (field distance 0), and the field's normal there. */
	FVector Center = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	/** Unit vectors in the surface plane: the branch's direction (the oval's long axis) and Normal x Along. */
	FVector Along = FVector::ForwardVector;
	FVector Side = FVector::RightVector;
	/** Half width across (cm) and the along / across ratio. */
	float Radius = 17.5f;
	float Aspect = 1.f;
	int32 Branch = INDEX_NONE;
	/** 0..1, for the drawn outline. */
	float Random = 0.f;

	/** Whether P (an ant's surface position, up to MaxHeight off the bark) lies inside the hollow's oval. */
	bool Contains(const FVector& P, double MaxHeight = 40.0) const
	{
		const FVector D = P - Center;
		const double H = FVector::DotProduct(D, Normal);
		if (H < -MaxHeight || H > MaxHeight) return false;
		const double A = FVector::DotProduct(D, Along) / (Radius * Aspect);
		const double S = FVector::DotProduct(D, Side) / Radius;
		return A * A + S * S <= 1.0;
	}
};

/** A bitten leaf, for the colony save (one tree per stage). Leaf indices are only stable for the same seed, params and
 *  code; the save also stores the tree's leaf count and drops the bites when it does not match. */
USTRUCT()
struct FSavedLeaf
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) int32 Leaf = INDEX_NONE;
	UPROPERTY(SaveGame) int32 Bites = 0;
	UPROPERTY(SaveGame) float Remaining = 1.f;
	/** Per bite: centre along, centre across (leaf-local cm), radius (cm); 3 floats each, Bites entries. */
	UPROPERTY(SaveGame) TArray<float> BiteData;
};

struct FTreeSkeleton
{
	TArray<FTreeBranch> Branches;
	FTreeParams Params;
	int32 Seed = 0;

	/** Ground-level points between pairs of roots, where a nest can sit. */
	TArray<FVector> NestSpots;
	/** Trunk axis at ground level. */
	FVector TrunkBase = FVector::ZeroVector;
};
