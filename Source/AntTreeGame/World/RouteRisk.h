#pragma once

#include "CoreMinimal.h"
#include "Colony/ColonyTypes.h"

class AAntPawn;
class ALineSystem;
class ATrailNetwork;
class ATreeActor;
class AWindSystem;

/**
 * R1, "the arc judges your trail" (FCleanCutTuning::bRouteRisk, Leaf.Tune cut bRouteRisk, off by default).
 *
 * The cut arc's ratio R is the piece's force over hold in a full gust on fully exposed bark (exposure 1). A piece on any
 * stretch feels at most strength x exposure x R, so what decides whether a full gust can take it on the way home is the
 * highest exposure the laden ants meet: on the trail from the cut to the nest, and on the recruits' short walks to the
 * leaves their line will work (where a recruit stands still to cut). Route ratio = R x that highest exposure:
 *   1. R < 1:                        safe in any gust (green)
 *   2. R >= 1, route ratio < 1:      safe on this trail (amber: the trail's shelter is doing the work)
 *   3. route ratio >= 1:             too big for this trail (red), naming where the gust takes it
 *
 * Exposure here is AWindSystem::GetExposure with a margin for the wind's wander (DirectionWanderDeg either way of the day's
 * base direction): the facing of the bark turned toward the wind by up to that angle, and open air unless the bark upwind
 * shelters the point along the base direction and across the whole wander (five rays). A point in a shelter knot counts
 * 0, but only that point: every laid point is judged (the trail's 10 cm spacing), and between two points the bark's turn
 * is judged every 10 degrees, so a knot never stands in for the bark around it. Reads only: nothing here changes the wind,
 * the trails, the ants or any random stream.
 */
namespace RouteRisk
{
	enum class ELabel : uint8 { None = 0, AnyGust = 1, ThisTrail = 2, TooBig = 3 };
	/** Where the worst exposure on the way home is (the line under the arc). */
	enum class EWhere : uint8 { None, Ground, Trunk, Branch, Twig, Leaves };

	struct FPoint
	{
		float E = 0.f;       // exposure with the wander margin (0 in a knot)
		float Facing = 0.f;  // its facing part (the highest across the wander)
		float Open = 1.f;    // its open part (ShelterFactor or 1)
		bool bKnot = false;
	};

	/** Exposure at P (bark normal N) for today's wind, with the wander margin. */
	FPoint Exposure(const AWindSystem& Wind, const ATreeActor* Tree, const FVector& P, const FVector& N);
	/** The highest exposure where the bark turns from NA to NB between two judged points (0 if either is in a knot or the
	 *  turn is under 10 degrees: the points themselves are judged on their own). */
	float Between(const AWindSystem& Wind, const FPoint& A, const FVector& NA, const FPoint& B, const FVector& NB);
	/**
	 * The highest exposure on the way a following ant walks from A to B (UAntMovementComponent::TickFollowStep): it moves
	 * along the straight line between the two points and is projected onto the walking field at the ride height, so its
	 * normal can turn past both ends' (seed 1 day 17: 0.94 felt between points judged 0.93). Sampled every 2 cm; a sample
	 * whose facing cannot beat Floor skips the shelter rays.
	 */
	float Chord(const AWindSystem& Wind, const ATreeActor* Tree, const FTrailPoint& A, const FTrailPoint& B, float Floor);
	/** The highest exposure along Route[First..Last] (points, the turns between them and the follower's chords). OutWorst:
	 *  the point's index. */
	float RouteMax(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, int32 First, int32 Last,
		int32* OutWorst = nullptr);

	/**
	 * One trail's exposure, point by point, as it is laid: E[i] is the higher of point i and the turn from point i-1, Max[i]
	 * the highest of E[0..i] (the running maximum) and Arg[i] where it is. Brought up to date by Update (new points only);
	 * starts again when the wind's day direction, the tree or its knots change.
	 */
	struct FPathExposure
	{
		TArray<float> E;
		TArray<float> Max;
		TArray<int32> Arg;
		FPoint Last;
		FVector LastNormal = FVector::UpVector;
		FVector FirstPos = FVector::ZeroVector;
		/** The last judged point: a path cleared and laid again (a new day) is judged again from its start. */
		FVector LastPos = FVector::ZeroVector;
		float Yaw = -1000.f;
		float Wander = -1.f;
		int32 TreeShape = INDEX_NONE;
		int32 KnotCount = -1;
		TWeakObjectPtr<const ATreeActor> Tree;
		int32 Num() const { return E.Num(); }
		void Update(const TArray<FTrailPoint>& Points, const AWindSystem& Wind, const ATreeActor* Tree);
	};

	/** The trail network's path Path, brought up to date (laid points not yet judged are judged now). Null if invalid. */
	const FPathExposure* GetPath(const ATrailNetwork& Trails, int32 Path, const AWindSystem& Wind, const ATreeActor* Tree);

	struct FJudgement
	{
		bool bValid = false;
		int32 Leaf = INDEX_NONE;
		float Size = 0.f;
		/** The arc's ratio: full gust, exposure 1, without gripping. */
		float Ratio = 0.f;
		/** The way home: the line's route as AddLine will build it (bOnRoute), else (no route could be built) the path the
		 *  route starts on (FindHomeRouteStart) up to its start point and the cut spot. TrailPath is that path and TrailEnd
		 *  the start point; TrailPath INDEX_NONE: no trail at all (counts as 1). TrailWorst: index on TrailPath, INDEX_NONE for
		 *  the cut spot or a straight step the scout did not walk. */
		bool bOnRoute = false;
		int32 RoutePoints = 0;
		/** The arc's trail maximum came from the walk near the cut (the cover for the line's last steps), not the route. */
		bool bNearCut = false;
		int32 TrailPath = INDEX_NONE;
		int32 TrailEnd = INDEX_NONE;
		float TrailMax = 0.f;
		int32 TrailWorst = INDEX_NONE;   // index on TrailPath, INDEX_NONE: the cut spot
		FVector TrailWorstPos = FVector::ZeroVector;
		/** The leaves the line would work (as ALineSystem::AddLine builds the patch) and the recruits' walks to them. */
		int32 PatchLeaves = 0;
		float LeafMax = 0.f;
		int32 LeafWorst = INDEX_NONE;
		FVector LeafWorstPos = FVector::ZeroVector;
		/** Ratio x max(TrailMax, LeafMax). */
		float RouteRatio = 0.f;
		ELabel Label = ELabel::None;
		EWhere Where = EWhere::None;
		/** The worst stretch of the trail home (TrailPath points, inclusive) where exposure x Ratio >= 1, around TrailWorst;
		 *  INDEX_NONE when the trail is not what makes the piece too big. */
		int32 TintFirst = INDEX_NONE;
		int32 TintLast = INDEX_NONE;
		/** Every such stretch of the trail home (points 0..TrailEnd of TrailPath; first and last as X and Y): the tint. */
		TArray<FIntPoint> TintStretches;
		/** Their length and the trail home's (cm). */
		float TintLength = 0.f;
		float TrailLength = 0.f;
	};

	/** What a scout keeps for the cut it is making: the leaves' walks from where it stands, and judgements by size. */
	struct FCutCache
	{
		struct FLeafWalk
		{
			bool bOk = false;
			float Max = 0.f;
			FVector WorstPos = FVector::ZeroVector;
		};
		TWeakObjectPtr<const ATreeActor> Tree;
		FVector From = FVector(1e30);
		int32 FromBranch = INDEX_NONE;
		float Yaw = -1000.f;
		int32 TreeShape = INDEX_NONE;
		TMap<int32, FLeafWalk> Leaves;
		/** The line's route home from here, built as ALineSystem::AddLine will build it (short route or loops cut), and its
		 *  exposure point by point (with the turn or straight step from the point before). Built again when the scout's own
		 *  trail grows. RouteOnPath: each point's index on RoutePath (the trail the route starts on), INDEX_NONE for a straight
		 *  step's points (bark the scout did not walk). */
		bool bRouteBuilt = false;
		int32 RouteOwnPoints = -1;
		TArray<FTrailPoint> Route;
		TArray<float> RouteE;
		TArray<int32> RouteOnPath;
		int32 RoutePath = INDEX_NONE;
		int32 RouteStart = INDEX_NONE;
		float RouteMax = 0.f;
		int32 RouteWorst = INDEX_NONE;
		/** Short routes: the walk near the cut (points within a shortcut's reach of it, and the straight step from the cut to
		 *  each), where the line's route, built after the bite on the walk with the cut spot added, can differ from this one. */
		float NearMax = 0.f;
		FVector NearPos = FVector::ZeroVector;
		/** Judgements by leaf and size in hundredths (the arc's steps), for a second. */
		TMap<int64, FJudgement> BySize;
		double BySizeTime = -1.0;
		int32 BySizePoints = -1;
		void Reset()
		{
			Leaves.Reset();
			BySize.Reset();
			BySizeTime = -1.0;
			BySizePoints = -1;
			bRouteBuilt = false;
			RouteOwnPoints = -1;
			Route.Reset();
			RouteE.Reset();
			RouteOnPath.Reset();
			RoutePath = RouteStart = RouteWorst = INDEX_NONE;
			RouteMax = 0.f;
			NearMax = 0.f;
		}
	};

	/**
	 * How the arc judges a piece of Size cut from Leaf by Scout where it stands now. The cut leaf's own pieces are counted as
	 * after the scout's bite (as the line's patch will be). bQuantised: Size is rounded to hundredths and the result cached
	 * for a second (the arc's colour steps); the label uses the exact size.
	 */
	FJudgement Judge(const AAntPawn& Scout, int32 Leaf, float Size, FCutCache& Cache, bool bQuantised = false, bool bCutLeafBitten = false);

	/** The label line under the arc ("Safe in any gust", ...); proposal wording, see docs/ui-text.md. */
	FString LabelText(const FJudgement& J);
	/** Short names for the log. */
	const TCHAR* LabelName(ELabel Label);
	const TCHAR* WhereName(EWhere Where);
	/** One log line describing a judgement (the cut, AutoPlay's route cuts). */
	FString Describe(const FJudgement& J);

	/**
	 * A line was laid from a judged cut: the exposure along the line's real route and the recruits' approaches, against the
	 * judgement (logged; a Warning when the line meets more than a label 1 or 2 allowed).
	 */
	void CheckLine(const AWindSystem& Wind, const ATreeActor* Tree, int32 LineNumber, const FJudgement& J,
		const TArray<FTrailPoint>& Route, const TArray<TArray<FTrailPoint>>& Approaches, const FJudgement* Arc = nullptr);
}
