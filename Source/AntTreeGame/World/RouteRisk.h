#pragma once

#include "CoreMinimal.h"
#include "Colony/ColonyTypes.h"

class AAntPawn;
class ALineSystem;
class ATrailNetwork;
class ATreeActor;
class AWindSystem;

/**
 * R1, "the arc judges your trail" (FCleanCutTuning::bRouteRisk, Leaf.Tune cut bRouteRisk, on by default).
 *
 * The cut arc's ratio R is the piece's force over hold in a full gust on fully exposed bark (exposure 1). A piece on any
 * stretch feels at most strength x exposure x R, so what decides whether a full gust can take it on the way home is the
 * highest exposure the laden ants meet: on the trail from the cut to the nest, and on the recruits' short walks to the
 * leaves their line will work (where a recruit stands still to cut). Route ratio = R x that highest exposure:
 *   1. R < 1:                        safe in any gust (green)
 *   2. R >= 1, route ratio < 1:      safe on this trail (amber: the trail's side of the tree is doing the work)
 *   3. route ratio >= 1:             too big for this trail (red), naming where the gust takes it
 *
 * What it promises (Codex review and overseer, 28 Nov): the line's recruits, and the scout sent home straight from the cut
 * without being taken over, never meet a full gust they cannot hold on a label 1 or 2 line. A scout the player walks or
 * rides on after the cut is not covered.
 *
 * The label's exposure is an upper bound on AWindSystem::GetExposure: the bark's facing only (the tree's shelter factor and
 * shelter knots are not counted, since both can fail between sampled directions or beside a point), at its worst over the
 * whole wind-wander band (exact, no sampled directions) and over the normals of the bark within the follower's corridor
 * (FCleanCutTuning::RouteCorridor, probed round every point). Every point is judged where a follower aiming at it stands
 * (projected onto the bark at ride height, as UAntMovementComponent::TickFollowStep projects it), and every step between
 * points too: the bark's turn and the straight line a follower walks, sampled and projected the same way. A point nothing
 * projects counts as fully exposed. The scout's own walk is judged as it is laid (FPathExposure); at the cut only new
 * points (a short route's shortcuts, the walk near the cut, the leaves' approaches) cost anything, and they are judged
 * within a per-frame budget (the label stays on the safe side, "Too big for a gust", until they are done). The line's label is
 * judged again on the route it commits (JudgeLine). Reads only: nothing here changes the wind, the trails, the ants or any
 * random stream.
 */
namespace RouteRisk
{
	enum class ELabel : uint8 { None = 0, AnyGust = 1, ThisTrail = 2, TooBig = 3 };
	/** Where the worst exposure on the way home is (the line under the arc). */
	enum class EWhere : uint8 { None, Ground, Trunk, Branch, Twig, Leaves };

	struct FPoint
	{
		float E = 0.f;       // the label's exposure: the worst facing over the wander band and the corridor's normals
		float Facing = 0.f;  // the same (the tree's shelter is not counted)
		float Open = 1.f;    // always 1: the tree's shelter is not counted (fix 1, 28 Nov)
		bool bKnot = false;  // always false: shelter knots are not counted
		float Alpha = 0.f;   // unused now (0): the corridor is judged by its probes' own normals
	};

	/** The worst facing over the day's wander band for a normal N (no corridor): the monitors' and Leaf.RouteRiskCheck's reference. */
	float BandFacing(const AWindSystem& Wind, const FVector& N);
	/** The ants' ride height: points are judged where a follower stands, projected onto the bark at this height. */
	void SetRideHeight(float Height);
	/** Points judged since the last call that could not be projected onto the bark (counted as fully exposed), for the log. */
	int32 TakeStandFailures();

	/** The junction rule's switch (FCleanCutTuning::bRouteRiskJunctions), set from the director's tuning before judging. */
	void SetJunctions(bool bOn);
	bool AreJunctionsOn();
	/** bRouteRiskAmber, set from the director's tuning before judging: off, the label is the strict rule alone (green only
	 *  when R < 1) and the judged values (the estimate) only place and tint. */
	void SetAmber(bool bOn);
	/** The place a point is on (trunk, branch, twig or ground), as the label names it. */
	EWhere PlaceAt(const ATreeActor* Tree, const FVector& P);
	/** Points judged inside a junction zone since the last call, and how many of them the band cannot reach (the log). */
	void TakeJunctionCounts(int32& OutZone, int32& OutLee);

	/**
	 * The junction rule (re-review high 2, overseer, 28 Nov). Where branches meet, the bark a follower reaches is a blend of
	 * the branches' surfaces that the corridor's samples cannot bound, so inside a junction zone a point counts as fully
	 * exposed (1.0). A junction zone: the fillet zones the tree knows (FTreeBranch::FilletCenter, FilletOuter) plus the
	 * corridor, and anywhere the field blends two surfaces (two branches, or a branch and the ground, within their blend
	 * radius of the union, plus twice the corridor). The one exception: the wind band cannot reach that side of any surface
	 * blended there. Each such surface's own normal at the point, widened by what the corridor can reach of it (the radial
	 * directions within the corridor, its taper and bend), faces at most 0.5 for every direction of the band, and so does any
	 * blend of them: the field's smooth minimum's gradient is a positive combination of its surfaces' gradients (and, in a
	 * fillet's easing shell, of the outward direction from the junction's centre, which then counts too). Facing is then the
	 * highest of those (at most 0.5). No proof near a knot dent or the nest mound.
	 */
	struct FJunctionInfo
	{
		bool bZone = false;
		bool bFilletZone = false;
		bool bLee = false;
		float Facing = 1.f;
		int32 Surfaces = 0;
	};
	FJunctionInfo JunctionAt(const AWindSystem& Wind, const ATreeActor& Tree, const FVector& P, float Corridor);
	/** Leaf.RouteRiskCheck's diagnosis: the junction rule's surfaces at P (stood on), and every branch near Probe. */
	FString DescribeJunction(const AWindSystem& Wind, const ATreeActor& Tree, const FVector& P, const FVector& N, float Corridor, const FVector& Probe);

	/** The label's exposure at P (bark normal N): the worst facing over the band and the corridor's normals. */
	FPoint Exposure(const AWindSystem& Wind, const ATreeActor* Tree, const FVector& P, const FVector& N, float Corridor);
	/** The highest exposure where the bark turns from NA to NB between two judged points, every 10 degrees of the turn. */
	float Between(const AWindSystem& Wind, const FPoint& A, const FVector& NA, const FPoint& B, const FVector& NB);
	/**
	 * The highest exposure on the straight line a following ant walks from A to B, where its normal is the field's gradient
	 * (the bark nearest each point of the line). Bisected until each piece is under 12 cm and its middle normal is within 3
	 * degrees of its ends' (pieces down to 4 cm), so a turn between two points is never skipped. Every sample is judged
	 * with its own corridor (the probes round it).
	 */
	float Chord(const AWindSystem& Wind, const ATreeActor* Tree, const FTrailPoint& A, const FTrailPoint& B, float Corridor);
	/** The highest exposure along Route[First..Last] (points, the turns between them and the follower's chords), all judged
	 *  fresh. OutWorst: the point's index; OutE: each point's value (with the step from the point before). */
	float RouteMax(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, int32 First, int32 Last,
		float Corridor, int32* OutWorst = nullptr, TArray<float>* OutE = nullptr);

	/** A recruit's walk to a leaf as the line joins it (ALineSystem::Depart): the approach, and the steps from the route's end
	 *  to its first and second points. The arc and the committed line both judge leaves with this, from the same route end. */
	float ApproachValue(const AWindSystem& Wind, const ATreeActor* Tree, float Corridor, const FTrailPoint& RouteEnd,
		const TArray<FTrailPoint>& Approach, int32* OutWorst = nullptr, TArray<float>* OutSegE = nullptr, TArray<float>* OutSegLen = nullptr);

	/**
	 * One trail's exposure, point by point, as it is laid: PointE[i] the point, SegE[i] the step from point i-1 (the turn
	 * and the follower's chord), E[i] the higher of the two, Max[i] the highest of E[0..i] (the running maximum) and Arg[i]
	 * where it is. Brought up to date by Update (new points only); starts again when the wind's day direction, the tree or
	 * the corridor change, or the path was laid again.
	 */
	struct FPathExposure
	{
		TArray<float> E;
		TArray<float> Max;
		TArray<int32> Arg;
		TArray<float> PointE;
		TArray<float> SegE;
		TArray<float> Alpha;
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
		float Corridor = -1.f;
		int32 Junctions = -1;
		int32 Num() const { return E.Num(); }
		void Update(const TArray<FTrailPoint>& Points, const AWindSystem& Wind, const ATreeActor* Tree, float Corridor);
	};

	/** The trail network's path Path, brought up to date (laid points not yet judged are judged now). Null if invalid. */
	const FPathExposure* GetPath(const ATrailNetwork& Trails, int32 Path, const AWindSystem& Wind, const ATreeActor* Tree, float Corridor);

	struct FJudgement
	{
		bool bValid = false;
		/** Not every leaf's approach is judged yet (the per-frame budget): the label is on the safe side ("Too big for a gust"
		 *  for R >= 1) until it is. */
		bool bProvisional = false;
		/** P2/R1: the short-route search is still running over frames (FCleanCutTuning::bRouteSearchSliced): no route, no tint
		 *  yet; the label is the strict rule (by R alone), or "..." with amber on. */
		bool bSearching = false;
		/** The place (fallback (a)): the over-limit length along the laden walk home in the place named, and how much of that
		 *  lies under 1 m high (the trunk's base at the nest), for the log. */
		float PlaceLength = 0.f;
		float PlaceLowLength = 0.f;
		/** The place by each candidate rule, for the log (Tools/r1_places.sh scores them against the real losses): the worst
		 *  point, the longest over-limit length, the first over-limit stretch on the laden walk home (leaves first), and the
		 *  over-limit length weighted by how far over (exposure x R - 1), the one shown. */
		EWhere PlaceWorst = EWhere::None;
		EWhere PlaceLongest = EWhere::None;
		EWhere PlaceFirst = EWhere::None;
		EWhere PlaceExcess = EWhere::None;
		/** JudgeLine: route points whose value came from the arc's judgement of the same route (the log). */
		int32 ReusedPoints = 0;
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
		/** Every such stretch of the scout's own trail home (first and last as X and Y): the tint. */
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
			/** The approach judged (for the committed line's reuse: the same walk, point for point). */
			int32 Num = 0;
			FVector FirstPos = FVector::ZeroVector;
			FVector LastPos = FVector::ZeroVector;
			/** The route end the walk was joined from (Max includes the join). */
			FVector RouteEnd = FVector(1e30);
			/** Each step's value and length (the join first), for the place: how much of the walk is over the limit. */
			TArray<float> SegE;
			TArray<float> SegLen;
		};
		TWeakObjectPtr<const ATreeActor> Tree;
		FVector From = FVector(1e30);
		int32 FromBranch = INDEX_NONE;
		float Yaw = -1000.f;
		int32 TreeShape = INDEX_NONE;
		float Corridor = -1.f;
		/** The rest of the key (re-review medium): the wind's wander, the junction rule, the scout's own path and its last point
		 *  (a takeover swaps in a new path that can have the same length at the same spot). */
		float Wander = -1.f;
		int32 Junctions = -1;
		int32 OwnPath = INDEX_NONE;
		FVector OwnLast = FVector(1e30);
		/** The last route build's time (ms) in the arc's first frame, and its parts: P2's search (BuildShortRoute, the whole
		 *  call), and the scout's walk's points not judged yet (none in play, where they are judged as laid; AutoPlay and
		 *  the test walks lay a walk at once). */
		double BuildMs = 0.0;
		double SearchMs = 0.0;
		double WalkMs = 0.0;
		/** P2/R1: the sliced search is not done (no route yet); the frame it last ran in (one slice a frame, whatever calls
		 *  Judge), the frames it has taken and its whole time (ms). */
		bool bRoutePending = false;
		uint64 SearchFrame = 0;
		int32 SearchFrames = 0;
		double SearchTotalMs = 0.0;
		double SearchWorstMs = 0.0;
		/** The per-frame budget's use (Judge with BudgetMs > 0). */
		uint64 BudgetFrame = 0;
		double BudgetUsedMs = 0.0;
		TMap<int32, FLeafWalk> Leaves;
		/** The line's route home from here, built as ALineSystem::AddLine will build it (short route or loops cut), and its
		 *  exposure point by point (with the turn or straight step from the point before). Built again when the scout's own
		 *  trail grows. RouteOnPath: each point's index on the scout's own walk, INDEX_NONE for points it did not walk. */
		bool bRouteBuilt = false;
		int32 RouteOwnPoints = -1;
		TArray<FTrailPoint> Route;
		TArray<float> RouteE;
		TArray<int32> RouteOnPath;
		int32 RoutePath = INDEX_NONE;
		int32 RouteStart = INDEX_NONE;
		float RouteMax = 0.f;
		int32 RouteWorst = INDEX_NONE;
		/** The route's points judged so far (resumed each frame within the budget), and the evaluation's state. */
		int32 RouteDone = 0;
		FPoint RoutePrev;
		int32 RoutePrevK = INDEX_NONE;
		TMap<FIntVector, int32> OnWalk;
		double EvalMs = 0.0;
		/** Short routes: the walk near the cut (points within a shortcut's reach of it, and the straight step from the cut to
		 *  each), where the line's route, built after the bite on the walk with the cut spot added, can differ from this one. */
		float NearMax = 0.f;
		FVector NearPos = FVector::ZeroVector;
		/** Those walk points (indices), and how many are judged (within the budget, after the route's points). */
		TArray<int32> NearList;
		int32 NearDone = 0;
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
			NearList.Reset();
			NearDone = 0;
			RouteDone = 0;
			RoutePrevK = INDEX_NONE;
			OnWalk.Reset();
			bRoutePending = false;
			SearchFrame = 0;
			SearchFrames = 0;
			SearchTotalMs = 0.0;
			SearchWorstMs = 0.0;
		}
	};

	/**
	 * How the arc judges a piece of Size cut from Leaf by Scout where it stands now. The cut leaf's own pieces are counted as
	 * after the scout's bite (as the line's patch will be). bQuantised: Size is rounded to hundredths and the result cached
	 * for a second (the arc's colour steps); the label uses the exact size. BudgetMs > 0: the leaves' approaches are judged
	 * only while this frame's R1 work stays under it, and the judgement is provisional (the safe side) until all are.
	 */
	FJudgement Judge(const AAntPawn& Scout, int32 Leaf, float Size, FCutCache& Cache, bool bQuantised = false, bool bCutLeafBitten = false,
		double BudgetMs = 0.0);

	/** The label line under the arc ("Safe in any gust", ...); docs/ui-text.md. bAmber false (FCleanCutTuning::bRouteRiskAmber
	 *  off, the fallback), or a provisional judgement: label 2 and an unproven red read "Too big for a gust" (no place), red. */
	FString LabelText(const FJudgement& J, bool bAmber = true);
	/** Short names for the log. */
	const TCHAR* LabelName(ELabel Label);
	const TCHAR* WhereName(EWhere Where);
	/** One log line describing a judgement (the cut, AutoPlay's route cuts). */
	FString Describe(const FJudgement& J);

	/**
	 * The committed line's judgement (fix 3): the route AddLine built and the approaches its recruits walk, exactly the
	 * arrays they follow, judged when the line is laid. Points of the scout's own walk come from its judgement as laid
	 * (Walk, WalkPoints); an approach the arc already judged (Cache, the same walk point for point) is reused. The label the
	 * line keeps, its monitors' maximum and, if worse than what the arc showed, the send-home line's warning come from this.
	 */
	FJudgement JudgeLine(const AWindSystem& Wind, const ATreeActor* Tree, float Ratio, float Corridor, const TArray<FTrailPoint>& Route,
		const TArray<TArray<FTrailPoint>>& Approaches, const FPathExposure* Walk = nullptr, const TArray<FTrailPoint>* WalkPoints = nullptr,
		const TArray<int32>* Patch = nullptr, const FCutCache* Cache = nullptr);
}
