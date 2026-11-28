#pragma once

#include "CoreMinimal.h"
#include "Tree/TreeTypes.h"

/** A shelter knot's dent in the field (FTreeParams::bKnotDents): an offset added to the distance near the knot. */
struct FTreeFieldDent
{
	FVector Center = FVector::ZeroVector; // on the field without dents
	FVector Normal = FVector::UpVector;
	FVector Along = FVector::ForwardVector;
	FVector Side = FVector::RightVector;
	double RadiusAlong = 21.875; // the oval's half axes (cm)
	double RadiusSide = 17.5;
	double Depth = 8.0;           // cm into the wood at the centre
	double Rim = 2.5;             // cm out of the wood on the rim
};

/**
 * Signed distance to the tree surface (branches smooth-unioned with the ground plane).
 * Everything that touches the tree asks this instead of using collision.
 */
class FTreeField
{
public:
	/** bWithFillets false ignores the branches' fillet zones (every branch blends with BlendK): the field as it was before
	 *  fillets, which the whole sim uses (ATreeActor::GetField); with them, the surface the skirts lie on. */
	void Build(const FTreeSkeleton& Skeleton, bool bWithFillets = true);
	void Reset();
	bool IsValid() const { return Branches.Num() > 0; }
	bool HasFillets() const { return bAnyFillets || bGroundFillet; }
	bool HasGroundFillet() const { return bGroundFillet; }
	/** The blend radius of the ground with the tree (FTreeParams::FilletGroundK with fillets, else GroundBlend). */
	double GetGroundK() const { return GroundK; }

	/** D(p). OutBranch receives the nearest branch, or INDEX_NONE when the ground is nearest. */
	double Distance(const FVector& P, int32* OutBranch = nullptr) const;

	/** D(p) without touching EvalCount: safe to call from several threads at once. */
	double DistanceMT(const FVector& P) const { return Eval(P, nullptr); }
	/** The tree alone (branches blended, no ground), thread-safe. */
	double TreeDistanceMT(const FVector& P) const { return Eval(P, nullptr, false); }
	/** The ground plane with the nest mound, thread-safe. */
	double GroundDistanceMT(const FVector& P) const { return GroundDistance(P); }

	/** Normalised outward gradient. */
	FVector Gradient(const FVector& P) const;

	/** Unnormalised gradient estimate (tetrahedral differences). OutD receives an estimate of D(P). */
	FVector RawGradient(const FVector& P, double* OutD = nullptr) const;

	/** Moves P onto the level set D = Height. Returns false if it did not converge to within 1 cm. */
	bool Project(FVector& P, FVector& OutNormal, double Height, double* OutError = nullptr) const;

	/** Sphere-traces from From to To with a probe radius. OutT is the hit fraction (0..1) along the segment. */
	bool March(const FVector& From, const FVector& To, double Radius, double& OutT) const;

	/** Distance to one branch's own surface (no blending). SegLo..SegHi limits it to those pieces (inclusive); the branch's
	 *  true ends keep their rounded caps, and points outside the window's end planes get a huge distance. */
	double BranchDistance(int32 Branch, const FVector& P, int32 SegLo = 0, int32 SegHi = MAX_int32) const;
	int32 NumBranchSegments(int32 Branch) const { return Branches.IsValidIndex(Branch) ? Branches[Branch].Num : 0; }

	/** The blend radius the branch joins the field with at P: BlendK, or its fillet radius inside its junction zone. */
	double BlendKAt(int32 Branch, const FVector& P) const;

	/** Polynomial smooth minimum. k = blend radius; k <= 0 is a hard min. */
	static FORCEINLINE double SMin(double A, double B, double K)
	{
		if (K <= 0.0) return FMath::Min(A, B);
		const double H = FMath::Max(K - FMath::Abs(A - B), 0.0) / K;
		return FMath::Min(A, B) - H * H * K * 0.25;
	}

	double GroundZ = 0.0;

	/** Knot dents (FTreeParams::bKnotDents): from now on Eval adds each dent's offset near its knot; empty clears them.
	 *  Outside a dent's support the field is exactly as without. */
	void SetDents(const TArray<FTreeFieldDent>& InDents);
	bool HasDents() const { return Dents.Num() > 0; }
	/** The dent offset at P (cm, positive into the wood); 0 away from every knot. bOutNear: P is inside a dent's support. */
	double DentOffset(const FVector& P, bool* bOutNear = nullptr) const;
	/** True if any dent's support may come within Reach of P (a sphere of DentReach round each knot: conservative). */
	bool IsNearDent(const FVector& P, double Reach) const;
	/** The dent's profile at oval radius r (1 = the edge of the knot's safe zone): Depth (1 - (r / 1.2)^2)^3 inside 1.2,
	 *  minus a rim bump of Rim (1 - x^2)^3 with x = (r - 1.5) / 0.65; zero beyond 2.15. Smooth to the second derivative,
	 *  so the walker's normals turn without jolts. */
	static double DentProfile(double R, double Depth, double Rim);
	/** While one of these lives, Eval and March leave the dents out (the camera: it keeps clear of the drawn bark, which
	 *  has no dent, and its probes grazing a rim made the boom jump). Game thread only; DentOffset itself is unaffected. */
	struct FNoDentsScope
	{
		explicit FNoDentsScope(const FTreeField* InField) : Field(InField) { if (Field) ++Field->NoDentsDepth; }
		~FNoDentsScope() { if (Field) --Field->NoDentsDepth; }
		FNoDentsScope(const FNoDentsScope&) = delete;
		FNoDentsScope& operator=(const FNoDentsScope&) = delete;
	private:
		const FTreeField* Field;
	};

	/** Number of Distance() calls since the counter was last reset (for profiling). */
	mutable int64 EvalCount = 0;

private:
	/** A piece of branch between two mesh rings: it runs from the ring plane at A (normal NA) to the one at B (NB). */
	struct FSeg
	{
		FVector A;
		FVector BA;
		FVector NA;
		FVector NB;
		double InvLenSq;
		float RA;
		float RB;
	};
	struct FBranchRange
	{
		int32 First = 0;
		int32 Num = 0;
		FBox Bounds = FBox(ForceInit);
		float K = 0.f;
		/** Fillet zone (KBig > K): K eases from KBig within RIn of J to K at ROut. */
		float KBig = 0.f;
		FVector J = FVector::ZeroVector;
		float RIn = 0.f;
		float ROut = 0.f;
	};
	struct FGroup
	{
		FBox Bounds = FBox(ForceInit);
		TArray<int32> Branches; // in blend order
		/** Branches of the group with a fillet zone, and the box round those zones. */
		TArray<int32> Fillets;
		FBox FilletBounds = FBox(ForceInit);
	};

	double Eval(const FVector& P, int32* OutBranch, bool bGround = true) const;
	/** The ground plane with the nest mound on it. */
	double GroundDistance(const FVector& P) const;

	TArray<FSeg> Segs;
	TArray<FBranchRange> Branches;
	TArray<FGroup> Groups;
	double GroundK = 60.0;
	/** Nest mound: a half-buried ellipsoid on the ground (radii zero when there is no nest). */
	FVector MoundCenter = FVector::ZeroVector;
	FVector MoundRadii = FVector::ZeroVector;
	/** 3 x the largest blend radius outside fillet zones; inside one, 3 x that zone's fillet radius if larger. */
	double CullMargin = 200.0;
	bool bAnyFillets = false;
	bool bGroundFillet = false;
	/** Knot dents, lowest first (a binary search on height), and how far a dent reaches from its centre (cm). */
	TArray<FTreeFieldDent> Dents;
	double DentReach = 0.0;
	/** FNoDentsScope depth (dents left out of Eval and March while above 0). */
	mutable int32 NoDentsDepth = 0;
};
