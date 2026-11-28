#include "World/RouteRisk.h"
#include "AntTreeGame.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntPawn.h"
#include "Colony/LineSystem.h"
#include "Colony/TrailNetwork.h"
#include "Engine/World.h"
#include "Game/LeaflineGameInstance.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "Tree/TreeSkeleton.h"
#include "World/DayDirector.h"
#include "World/WindSystem.h"

namespace
{
	/** The bark's turn between two judged points is judged at least this often (radians). */
	constexpr double TurnStep = UE_DOUBLE_PI / 18.0; // 10 degrees

	/**
	 * The worst facing (AWindSystem::GetExposure's Facing) a normal within Alpha of N can have for any wind direction in the
	 * day's wander band (base yaw +- DirectionWanderDeg, horizontal): 0.5 + 0.5 cos of the smallest angle between such a
	 * normal and the upwind direction. Exact for the band (no sampling), so no direction in the band can find more.
	 */
	float FacingBound(const AWindSystem& Wind, const FVector& N, double Alpha)
	{
		const FVector Upwind = -FRotator(0.f, Wind.GetBaseYaw(), 0.f).Vector();
		const double H = FVector2D(N.X, N.Y).Size();
		double CosTheta = 0.0; // N straight up or down: 90 degrees from every horizontal direction
		if (H > 1e-6)
		{
			const double C = FMath::Clamp((N.X * Upwind.X + N.Y * Upwind.Y) / H, -1.0, 1.0);
			const double Azimuth = FMath::Max(FMath::Acos(C) - FMath::DegreesToRadians((double)Wind.Tuning.DirectionWanderDeg), 0.0);
			CosTheta = H * FMath::Cos(Azimuth);
		}
		const double Theta = FMath::Max(FMath::Acos(FMath::Clamp(CosTheta, -1.0, 1.0)) - FMath::Max(Alpha, 0.0), 0.0);
		return FMath::Clamp(float(0.5 + 0.5 * FMath::Cos(Theta)), 0.f, 1.f);
	}

	double Angle(const FVector& A, const FVector& B) { return FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)); }

	/** The ants' ride height (UAntMovementComponent's Tuning.RideHeight, set by the ants as they start). */
	float GRideHeight = 1.5f;
	/** Points that could not be stood on (counted as fully exposed), for the log. */
	int32 GStandFailures = 0;

	/**
	 * Where a follower aiming at P stands, and its normal: P projected onto the bark at ride height, the follower's own step
	 * (FTreeField::Project, which has no distance limit either: a test walk's step through a root projects onto the root's
	 * bark, as the follower crawls over it). Where the field gives no direction at P (the walk's first point is the nest
	 * marker, placed at the nest spot inside the mound), from points stepped out along N. False if none projects; the
	 * caller then counts the point as fully exposed (the safe side).
	 */
	bool StandAt(const FTreeField& F, const FVector& P, const FVector& N, FVector& OutP, FVector& OutN)
	{
		static const double Lifts[] = { 0.0, 2.0, 4.0, 8.0, 16.0 };
		const FVector U = N.GetSafeNormal();
		double FirstErr = -1.0, FirstMove = -1.0;
		for (const double Lift : Lifts)
		{
			FVector Q = P + U * Lift;
			FVector QN;
			double Err = 0.0;
			const bool bOk = F.Project(Q, QN, GRideHeight, &Err);
			if (FirstErr < 0.0)
			{
				FirstErr = Err;
				FirstMove = FVector::Dist(Q, P);
			}
			if (bOk)
			{
				OutP = Q;
				OutN = QN;
				return true;
			}
		}
		++GStandFailures;
		static int32 GStandLogged = 0;
		if (GStandLogged < 40)
		{
			++GStandLogged;
			UE_LOG(LogLeafline, Log, TEXT("Route risk: a point could not be stood on (counted as fully exposed): %s (%.1f m high), field distance %.2f cm, normal %s; from the point itself the projection ended %.2f cm off ride height, %.1f cm away"),
				*P.ToCompactString(), P.Z / 100.0, F.Distance(P), *U.ToCompactString(), FirstErr, FirstMove);
		}
		OutP = P;
		OutN = F.Gradient(P);
		return false;
	}

	/**
	 * The corridor (fix 2): a follower is not always where the route's line projects, so the normals it can have near P are
	 * those of the bark within Corridor cm. Judged directly: the worst facing over the band at the normal N and at the
	 * field's normal of 8 points Corridor cm round P in the bark's plane (where a follower there would be), each widened by
	 * half its angle to its neighbours (the normals of the bark between them). A probe with no normal (a crease) is skipped.
	 */
	float CorridorFacing(const AWindSystem& Wind, const FTreeField& F, const FVector& InP, const FVector& N, double Corridor, bool bStanding = false)
	{
		// The point where a follower stands (a route point can lie off the bark: the nest marker, a chord's middle), and its
		// normal; the given normal (the one the scout had there, or the chord's field normal) is judged too. bStanding: InP
		// and N are already that (a chord's sample).
		FVector P = InP, U = N;
		if (!bStanding && !StandAt(F, InP, N, P, U)) return 1.f; // nowhere to stand: the safe side
		U = U.GetSafeNormal();
		const float Given = FacingBound(Wind, N.GetSafeNormal(), 0.0);
		if (Corridor <= 0.0) return FMath::Max(Given, FacingBound(Wind, U, 0.0));
		const FVector T1 = FVector::CrossProduct(U, FMath::Abs(U.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		const FVector T2 = FVector::CrossProduct(U, T1);
		FVector G[8];
		bool bOk[8];
		for (int32 k = 0; k < 8; ++k)
		{
			const double A = k * UE_DOUBLE_PI / 4.0;
			G[k] = F.Gradient(P + (T1 * FMath::Cos(A) + T2 * FMath::Sin(A)) * Corridor).GetSafeNormal();
			bOk[k] = !G[k].IsNearlyZero();
		}
		double Spread = 0.0;
		float Best = 0.f;
		for (int32 k = 0; k < 8; ++k)
		{
			if (!bOk[k]) continue;
			double Gap = Angle(G[k], U);
			Spread = FMath::Max(Spread, Gap);
			if (bOk[(k + 1) % 8]) Gap = FMath::Max(Gap, Angle(G[k], G[(k + 1) % 8]));
			if (bOk[(k + 7) % 8]) Gap = FMath::Max(Gap, Angle(G[k], G[(k + 7) % 8]));
			Best = FMath::Max(Best, FacingBound(Wind, G[k], 0.5 * Gap));
		}
		return FMath::Max(Given, FMath::Max(Best, FacingBound(Wind, U, 0.5 * Spread)));
	}

	TWeakObjectPtr<const ATrailNetwork> GTrails;
	TArray<RouteRisk::FPathExposure> GPaths;

	RouteRisk::EWhere WhereAt(const ATreeActor* Tree, const FVector& P)
	{
		if (!Tree) return RouteRisk::EWhere::None;
		int32 Branch = INDEX_NONE;
		Tree->GetField().Distance(P, &Branch);
		const FTreeSkeleton& S = Tree->GetSkeleton();
		if (!S.Branches.IsValidIndex(Branch)) return RouteRisk::EWhere::Ground;
		const int32 Level = S.Branches[Branch].Level;
		return Level <= 0 ? RouteRisk::EWhere::Trunk : (Level <= 2 ? RouteRisk::EWhere::Branch : RouteRisk::EWhere::Twig);
	}

	FIntVector PosKey(const FVector& P)
	{
		return FIntVector(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0), FMath::RoundToInt(P.Z * 10.0));
	}

	/** Route point I's value: the point and the step from point I-1 (walk points and steps looked up), its walk index. */
	float EvalRoutePoint(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, int32 I, float Corridor,
		const RouteRisk::FPathExposure* PE, const TMap<FIntVector, int32>& OnWalk, RouteRisk::FPoint& InOutPrev, int32& InOutPrevK, int32& OutK)
	{
		const int32* KP = OnWalk.Num() ? OnWalk.Find(PosKey(Route[I].Pos)) : nullptr;
		const int32 K = KP && PE && *KP < PE->Num() ? *KP : INDEX_NONE;
		RouteRisk::FPoint X;
		if (K != INDEX_NONE)
		{
			X.E = X.Facing = PE->PointE[K];
			X.Alpha = PE->Alpha[K];
		}
		else
		{
			X = RouteRisk::Exposure(Wind, Tree, Route[I].Pos, Route[I].Normal, Corridor);
		}
		float V = X.E;
		if (I > 0)
		{
			float Seg;
			if (K != INDEX_NONE && InOutPrevK != INDEX_NONE && FMath::Abs(K - InOutPrevK) == 1) Seg = PE->SegE[FMath::Max(K, InOutPrevK)];
			else Seg = FMath::Max(RouteRisk::Between(Wind, InOutPrev, Route[I - 1].Normal, X, Route[I].Normal),
				RouteRisk::Chord(Wind, Tree, Route[I - 1], Route[I], Corridor));
			V = FMath::Max(V, Seg);
		}
		InOutPrev = X;
		InOutPrevK = K;
		OutK = K;
		return V;
	}

	/**
	 * The values along a route, every point and every step from the point before. A point of the scout's own walk (the same
	 * position) and a step between two consecutive walk points take the walk's judgement as laid; anything else (a short
	 * route's shortcuts, the cut spot, a loop jump) is judged here. Arc: the arc's route, fully judged with the same
	 * corridor; a point of it after the same point before it (or its first point first) takes the arc's value.
	 */
	float RouteValues(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, float Corridor,
		const RouteRisk::FPathExposure* PE, const TArray<FTrailPoint>* Walk, TArray<float>* OutE, int32* OutWorst, TArray<int32>* OutOnWalk,
		const RouteRisk::FCutCache* Arc = nullptr, int32* OutReused = nullptr)
	{
		TMap<FIntVector, int32> OnWalk;
		if (PE && Walk)
		{
			const int32 Known = FMath::Min(PE->Num(), Walk->Num());
			OnWalk.Reserve(Known);
			for (int32 k = 0; k < Known; ++k) OnWalk.Add(PosKey((*Walk)[k].Pos), k);
		}
		TMap<FIntVector, int32> OnArc;
		if (Arc && Arc->RouteE.Num() == Arc->Route.Num())
		{
			OnArc.Reserve(Arc->Route.Num());
			for (int32 k = 0; k < Arc->Route.Num(); ++k) OnArc.Add(PosKey(Arc->Route[k].Pos), k);
		}
		int32 Reused = 0, PrevA = INDEX_NONE;
		if (OutE) OutE->Reset();
		if (OutOnWalk) OutOnWalk->Reset();
		float Best = 0.f;
		int32 Worst = INDEX_NONE, PrevK = INDEX_NONE;
		RouteRisk::FPoint Prev;
		for (int32 i = 0; i < Route.Num(); ++i)
		{
			const int32* KP = OnWalk.Num() ? OnWalk.Find(PosKey(Route[i].Pos)) : nullptr;
			const int32 K = KP ? *KP : INDEX_NONE;
			const int32* AP = OnArc.Num() ? OnArc.Find(PosKey(Route[i].Pos)) : nullptr;
			const int32 A = AP ? *AP : INDEX_NONE;
			const bool bFromArc = A != INDEX_NONE && (i == 0 ? A == 0 : (PrevA != INDEX_NONE && A == PrevA + 1));
			RouteRisk::FPoint X;
			if (K != INDEX_NONE)
			{
				X.E = X.Facing = PE->PointE[K];
				X.Alpha = PE->Alpha[K];
			}
			else if (!bFromArc)
			{
				X = RouteRisk::Exposure(Wind, Tree, Route[i].Pos, Route[i].Normal, Corridor);
			}
			float V = X.E;
			if (bFromArc)
			{
				// The arc judged this point after the same point (or as its first): the same value, point and step.
				V = Arc->RouteE[A];
				++Reused;
			}
			else if (i > 0)
			{
				float Seg;
				if (K != INDEX_NONE && PrevK != INDEX_NONE && FMath::Abs(K - PrevK) == 1) Seg = PE->SegE[FMath::Max(K, PrevK)];
				else Seg = FMath::Max(RouteRisk::Between(Wind, Prev, Route[i - 1].Normal, X, Route[i].Normal),
					RouteRisk::Chord(Wind, Tree, Route[i - 1], Route[i], Corridor));
				V = FMath::Max(V, Seg);
			}
			if (OutE) OutE->Add(V);
			if (OutOnWalk) OutOnWalk->Add(K);
			if (Worst == INDEX_NONE || V > Best)
			{
				Best = V;
				Worst = i;
			}
			Prev = X;
			PrevK = K;
			PrevA = A;
		}
		if (OutWorst) *OutWorst = Worst;
		if (OutReused) *OutReused = Reused;
		return Best;
	}
}

namespace RouteRisk
{
	float BandFacing(const AWindSystem& Wind, const FVector& N) { return FacingBound(Wind, N.GetSafeNormal(), 0.0); }

	void SetRideHeight(float Height) { GRideHeight = Height; }

	int32 TakeStandFailures()
	{
		const int32 N = GStandFailures;
		GStandFailures = 0;
		return N;
	}

	FPoint Exposure(const AWindSystem& Wind, const ATreeActor* Tree, const FVector& P, const FVector& N, float Corridor)
	{
		// The label promises what no gust can break, so the tree's shelter (the 0.25 where bark lies upwind) and shelter knots
		// are not counted: both can fail between sampled wind directions or beside the point (Codex review, 28 Nov). What is
		// left is the bark's facing, its worst over the wander band and over the normals within the follower's corridor.
		FPoint Out;
		Out.Alpha = 0.f;
		Out.E = Out.Facing = Tree ? CorridorFacing(Wind, Tree->GetField(), P, N, Corridor) : FacingBound(Wind, N.GetSafeNormal(), 0.0);
		Out.Open = 1.f;
		Out.bKnot = false;
		return Out;
	}

	float Between(const AWindSystem& Wind, const FPoint& A, const FVector& NA, const FPoint& B, const FVector& NB)
	{
		const FVector U = NA.GetSafeNormal(), V = NB.GetSafeNormal();
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(U, V), -1.0, 1.0));
		const int32 Steps = FMath::CeilToInt(Angle / TurnStep);
		if (Steps <= 1) return 0.f;
		const double SinA = FMath::Sin(Angle);
		float Best = 0.f;
		for (int32 k = 1; k < Steps; ++k)
		{
			const double T = double(k) / Steps;
			FVector Nk = SinA > 1e-3 ? (U * FMath::Sin((1.0 - T) * Angle) + V * FMath::Sin(T * Angle)) / SinA : FMath::Lerp(U, V, T);
			// Nearly opposite normals (a fold the trail crossed): any facing is possible in between.
			Best = FMath::Max(Best, Nk.Normalize() ? FacingBound(Wind, Nk, FMath::Max(A.Alpha, B.Alpha)) : 1.f);
		}
		return Best;
	}

	float Chord(const AWindSystem& Wind, const ATreeActor* Tree, const FTrailPoint& A, const FTrailPoint& B, float Corridor)
	{
		if (!Tree) return 0.f;
		const FTreeField& F = Tree->GetField();
		const double Len = FVector::Dist(A.Pos, B.Pos);
		if (Len < 2.0) return 0.f;
		struct FPiece { double T0, T1; FVector N0, N1; };
		TArray<FPiece, TInlineAllocator<16>> Stack;
		Stack.Add({ 0.0, 1.0, A.Normal.GetSafeNormal(), B.Normal.GetSafeNormal() });
		float Best = 0.f;
		const double MaxDev = FMath::Cos(FMath::DegreesToRadians(3.0));
		while (Stack.Num())
		{
			const FPiece Pc = Stack.Pop(EAllowShrinking::No);
			const double Tm = 0.5 * (Pc.T0 + Pc.T1);
			// A follower on the chord stands where the chord's point projects (judged there, with that normal).
			const FVector Q0 = FMath::Lerp(A.Pos, B.Pos, Tm);
			FVector Q, G;
			const bool bStood = StandAt(F, Q0, (Pc.N0 + Pc.N1).GetSafeNormal(), Q, G);
			G = G.GetSafeNormal();
			if (!bStood || G.IsNearlyZero())
			{
				// Nowhere to stand: the safe side, and the piece is not split further (nothing to learn there).
				Best = 1.f;
				continue;
			}
			Best = FMath::Max(Best, CorridorFacing(Wind, F, Q, G, Corridor, true));
			const double PieceLen = Len * (Pc.T1 - Pc.T0);
			const FVector Mean = (Pc.N0 + Pc.N1).GetSafeNormal();
			const bool bTurns = Mean.IsNearlyZero() || FVector::DotProduct(G, Mean) < MaxDev;
			if (PieceLen > 4.0 && (PieceLen > 12.0 || bTurns))
			{
				Stack.Add({ Pc.T0, Tm, Pc.N0, G });
				Stack.Add({ Tm, Pc.T1, G, Pc.N1 });
			}
		}
		return Best;
	}

	float RouteMax(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, int32 First, int32 Last, float Corridor,
		int32* OutWorst, TArray<float>* OutE)
	{
		if (OutE) OutE->Reset();
		float Best = 0.f;
		int32 Worst = INDEX_NONE;
		FPoint Prev;
		FVector PrevN = FVector::UpVector;
		First = FMath::Max(First, 0);
		Last = FMath::Min(Last, Route.Num() - 1);
		for (int32 i = First; i <= Last; ++i)
		{
			const FPoint X = Exposure(Wind, Tree, Route[i].Pos, Route[i].Normal, Corridor);
			float V = X.E;
			if (i > First) V = FMath::Max(V, FMath::Max(Between(Wind, Prev, PrevN, X, Route[i].Normal),
				Chord(Wind, Tree, Route[i - 1], Route[i], Corridor)));
			if (OutE) OutE->Add(V);
			if (Worst == INDEX_NONE || V > Best)
			{
				Best = V;
				Worst = i;
			}
			Prev = X;
			PrevN = Route[i].Normal;
		}
		if (OutWorst) *OutWorst = Worst;
		return Best;
	}

	void FPathExposure::Update(const TArray<FTrailPoint>& Points, const AWindSystem& Wind, const ATreeActor* InTree, float InCorridor)
	{
		const float BaseYaw = Wind.GetBaseYaw();
		const float W = Wind.Tuning.DirectionWanderDeg;
		const int32 Shape = InTree ? InTree->GetShapeVersion() : INDEX_NONE;
		const bool bStale = Yaw != BaseYaw || Wander != W || TreeShape != Shape || Tree.Get() != InTree || Corridor != InCorridor ||
			E.Num() > Points.Num() || (E.Num() > 0 && (!Points[0].Pos.Equals(FirstPos, 0.01) || !Points[E.Num() - 1].Pos.Equals(LastPos, 0.01)));
		if (bStale)
		{
			E.Reset();
			Max.Reset();
			Arg.Reset();
			PointE.Reset();
			SegE.Reset();
			Alpha.Reset();
			Yaw = BaseYaw;
			Wander = W;
			TreeShape = Shape;
			Tree = InTree;
			Corridor = InCorridor;
		}
		for (int32 i = E.Num(); i < Points.Num(); ++i)
		{
			const FTrailPoint& P = Points[i];
			const FPoint X = Exposure(Wind, InTree, P.Pos, P.Normal, Corridor);
			float Seg = 0.f;
			if (i > 0) Seg = FMath::Max(Between(Wind, Last, LastNormal, X, P.Normal), Chord(Wind, InTree, Points[i - 1], P, Corridor));
			else FirstPos = P.Pos;
			PointE.Add(X.E);
			SegE.Add(Seg);
			Alpha.Add(X.Alpha);
			const float V = FMath::Max(X.E, Seg);
			E.Add(V);
			if (i == 0 || V > Max.Last())
			{
				Max.Add(V);
				Arg.Add(i);
			}
			else
			{
				// Copies first: adding a reference to one of the array's own elements is not allowed (it may reallocate).
				const float PrevMax = Max.Last();
				const int32 PrevArg = Arg.Last();
				Max.Add(PrevMax);
				Arg.Add(PrevArg);
			}
			Last = X;
			LastNormal = P.Normal;
			LastPos = P.Pos;
		}
	}

	const FPathExposure* GetPath(const ATrailNetwork& Trails, int32 Path, const AWindSystem& Wind, const ATreeActor* Tree, float Corridor)
	{
		if (Path < 0 || Path >= Trails.NumPaths()) return nullptr;
		if (GTrails.Get() != &Trails)
		{
			GTrails = &Trails;
			GPaths.Reset();
		}
		if (GPaths.Num() < Trails.NumPaths()) GPaths.SetNum(Trails.NumPaths());
		GPaths[Path].Update(Trails.GetPoints(Path), Wind, Tree, Corridor);
		return &GPaths[Path];
	}

	FJudgement Judge(const AAntPawn& Scout, int32 Leaf, float Size, FCutCache& Cache, bool bQuantised, bool bCutLeafBitten, double BudgetMs)
	{
		FJudgement J;
		const AWindSystem* Wind = AWindSystem::Get(&Scout);
		const ATreeActor* Tree = ATreeActor::Get(&Scout);
		const ADayDirector* D = ADayDirector::Get(&Scout);
		const ATrailNetwork* Trails = D ? D->GetTrails() : nullptr;
		const ALineSystem* Lines = ALineSystem::Get(&Scout);
		const UAntMovementComponent* M = Scout.GetAntMovement();
		if (!Wind || !Tree || !M || Leaf < 0 || Leaf >= Tree->GetLeaves().Num()) return J;
		if (bQuantised) Size = FMath::RoundToFloat(Size * 100.f) / 100.f;
		const float Corridor = D ? D->CleanCut.RouteCorridor : 3.f;
		// This frame's R1 work so far (the budget is shared by every call in a frame: the label, the arc's steps, the tint).
		if (Cache.BudgetFrame != GFrameCounter)
		{
			Cache.BudgetFrame = GFrameCounter;
			Cache.BudgetUsedMs = 0.0;
		}
		const double CallT0 = FPlatformTime::Seconds();

		// The recruits' walks start where the line ends: the cut spot (where the scout stands), on its branch.
		const FVector From = M->GetSurfacePosition();
		const FVector N = M->GetSurfaceNormal();
		int32 FromBranch = M->GetCurrentBranch();
		if (FromBranch == INDEX_NONE) FromBranch = Tree->GetLeaves().Get(Leaf).Branch; // as AAntPawn::DebugCutLeaf records it
		if (Cache.Tree.Get() != Tree || !Cache.From.Equals(From, 1.0) || Cache.FromBranch != FromBranch || Cache.Yaw != Wind->GetBaseYaw() ||
			Cache.TreeShape != Tree->GetShapeVersion() || Cache.Corridor != Corridor)
		{
			Cache.Reset();
			Cache.Tree = Tree;
			Cache.From = From;
			Cache.FromBranch = FromBranch;
			Cache.Yaw = Wind->GetBaseYaw();
			Cache.TreeShape = Tree->GetShapeVersion();
			Cache.Corridor = Corridor;
		}
		const int32 OwnPath = Scout.GetPathIndex();
		int64 Key = 0;
		if (bQuantised)
		{
			const int32 OwnPoints = Trails && OwnPath >= 0 && OwnPath < Trails->NumPaths() ? Trails->GetPoints(OwnPath).Num() : 0;
			const double Now = Scout.GetWorld() ? Scout.GetWorld()->GetRealTimeSeconds() : 0.0;
			if (Now - Cache.BySizeTime > 1.0 || Cache.BySizePoints != OwnPoints)
			{
				Cache.BySize.Reset();
				Cache.BySizeTime = Now;
				Cache.BySizePoints = OwnPoints;
			}
			Key = (int64(Leaf) << 16) | int64(FMath::RoundToInt(Size * 100.f));
			if (const FJudgement* Hit = Cache.BySize.Find(Key)) return *Hit;
		}

		J.Leaf = Leaf;
		J.Size = Size;
		const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(Scout.GetGameInstance());
		J.Ratio = Wind->PredictRiskRatio(Scout.DiameterForSize(Size), GI ? GI->GetGripMultiplier() : 1.f);

		// The way home is the line's route, built here as ALineSystem::AddLine will build it (once per cut, again if the
		// scout's trail grows). The scout's own walk is judged as it was laid; only new points cost anything here.
		auto CanCross = [Tree](const FVector& A, const FVector& B) { return Tree->StaysOnBark(A, B); };
		const int32 OwnPointsNow = Trails && OwnPath >= 0 && OwnPath < Trails->NumPaths() ? Trails->GetPoints(OwnPath).Num() : 0;
		if (Trails && (!Cache.bRouteBuilt || Cache.RouteOwnPoints != OwnPointsNow))
		{
			const double BuildT0 = FPlatformTime::Seconds();
			double SearchMs = 0.0;
			Cache.bRouteBuilt = true;
			Cache.RouteOwnPoints = OwnPointsNow;
			Cache.Route.Reset();
			Cache.RouteE.Reset();
			Cache.RouteOnPath.Reset();
			Cache.RouteMax = 0.f;
			Cache.RouteWorst = INDEX_NONE;
			Cache.NearMax = 0.f;
			Cache.RoutePath = Cache.RouteStart = INDEX_NONE;
			const FPathExposure* OwnPE = OwnPath >= 0 ? GetPath(*Trails, OwnPath, *Wind, Tree, Corridor) : nullptr;
			const TArray<FTrailPoint>* OwnPts = OwnPE ? &Trails->GetPoints(OwnPath) : nullptr;
			const double SearchT0 = FPlatformTime::Seconds();
			Cache.WalkMs = (SearchT0 - BuildT0) * 1000.0;
			Cache.NearList.Reset();
			Cache.NearDone = 0;
			if (D && D->AreShortLinesOn())
			{
				// P2's builder, with AddLine's rules: only this scout's own walk, from its point nearest the cut. It shares
				// the walk's search with the walk home and the line (kept until the walk grows).
				FShortRouteRules Rules;
				Rules.Reach = D->Tuning.ShortcutReach;
				Rules.Detour = D->Tuning.ShortcutDetour;
				Trails->BuildShortRoute(From, N, OwnPath, *Tree, Rules, Cache.Route);
				SearchMs = (FPlatformTime::Seconds() - SearchT0) * 1000.0;
				Cache.RoutePath = OwnPath;
				Cache.RouteStart = OwnPointsNow - 1;
				// The arc judges before the bite; the line is built after it, on the walk with the cut spot added, so its last
				// steps may differ within a shortcut's reach of the cut. Cover that stretch: every walk point within reach
				// (with its step) and the straight step from the cut spot to each, as the follower would walk it (judged
				// below, within the budget, after the route's points).
				if (OwnPE && OwnPts)
				{
					const double Reach = D->Tuning.ShortcutReach + 10.0;
					for (int32 j = 0; j < OwnPts->Num() && j < OwnPE->Num(); ++j)
					{
						if (FVector::DistSquared((*OwnPts)[j].Pos, From) <= Reach * Reach) Cache.NearList.Add(j);
					}
				}
			}
			else
			{
				Trails->FindHomeRouteStart(From, N, OwnPath, 100.f, CanCross, Cache.RoutePath, Cache.RouteStart);
				Trails->BuildReturnRoute(From, N, OwnPath, 100.f, CanCross, Cache.Route);
				SearchMs = (FPlatformTime::Seconds() - SearchT0) * 1000.0;
			}
			// The route's points are judged below, within the budget (resumed next frame): the walk's own from its judgement.
			Cache.OnWalk.Reset();
			if (OwnPE && OwnPts)
			{
				for (int32 k = 0; k < FMath::Min(OwnPE->Num(), OwnPts->Num()); ++k) Cache.OnWalk.Add(PosKey((*OwnPts)[k].Pos), k);
			}
			Cache.RouteDone = 0;
			Cache.RoutePrevK = INDEX_NONE;
			Cache.EvalMs = 0.0;
			Cache.BuildMs = (FPlatformTime::Seconds() - BuildT0) * 1000.0;
			Cache.SearchMs = SearchMs;
		}
		if (Cache.Route.Num() >= 2 && (Cache.RouteDone < Cache.Route.Num() || Cache.NearDone < Cache.NearList.Num()))
		{
			const FPathExposure* OwnPE = OwnPath >= 0 && Trails ? GetPath(*Trails, OwnPath, *Wind, Tree, Corridor) : nullptr;
			const double EvalT0 = FPlatformTime::Seconds();
			const double Spent0 = Cache.BudgetUsedMs + (EvalT0 - CallT0) * 1000.0;
			auto OverBudget = [&]() { return BudgetMs > 0.0 && Spent0 + (FPlatformTime::Seconds() - EvalT0) * 1000.0 >= BudgetMs; };
			bool bOver = false;
			while (Cache.RouteDone < Cache.Route.Num())
			{
				const int32 I = Cache.RouteDone;
				int32 K = INDEX_NONE;
				const float V = EvalRoutePoint(*Wind, Tree, Cache.Route, I, Corridor, OwnPE, Cache.OnWalk, Cache.RoutePrev, Cache.RoutePrevK, K);
				Cache.RouteE.Add(V);
				Cache.RouteOnPath.Add(K);
				if (Cache.RouteWorst == INDEX_NONE || V > Cache.RouteMax)
				{
					Cache.RouteMax = V;
					Cache.RouteWorst = I;
				}
				++Cache.RouteDone;
				if ((Cache.RouteDone & 7) == 0 && OverBudget())
				{
					bOver = true;
					break;
				}
			}
			const TArray<FTrailPoint>* OwnPts = OwnPE ? &Trails->GetPoints(OwnPath) : nullptr;
			const FTrailPoint CutPt{ From, N };
			while (!bOver && OwnPE && OwnPts && Cache.NearDone < Cache.NearList.Num())
			{
				const int32 j = Cache.NearList[Cache.NearDone++];
				if (j < OwnPts->Num() && j < OwnPE->Num())
				{
					const float V = FMath::Max(OwnPE->E[j], Chord(*Wind, Tree, CutPt, (*OwnPts)[j], Corridor));
					if (V > Cache.NearMax)
					{
						Cache.NearMax = V;
						Cache.NearPos = (*OwnPts)[j].Pos;
					}
				}
				if ((Cache.NearDone & 1) == 0 && OverBudget()) bOver = true;
			}
			if (!OwnPE || !OwnPts) Cache.NearDone = Cache.NearList.Num();
			Cache.EvalMs += (FPlatformTime::Seconds() - EvalT0) * 1000.0;
			if (Cache.RouteDone >= Cache.Route.Num() && Cache.NearDone >= Cache.NearList.Num())
			{
				UE_LOG(LogLeafline, Log, TEXT("Route risk: the arc's route judged (route build %.1f ms in its first frame: P2's route %.1f ms, the walk's points not judged yet %.1f ms (none in play, judged as laid); then points %.1f ms%s; %d route points, %d near the cut, %d walk points judged as laid, corridor %.0f cm; %d points since the last report could not be stood on)"),
					Cache.BuildMs, Cache.SearchMs, Cache.WalkMs, Cache.EvalMs, BudgetMs > 0.0 ? TEXT(" over frames, within the budget") : TEXT(" at once"), Cache.Route.Num(), Cache.NearList.Num(),
					OwnPE ? OwnPE->Num() : 0, Corridor, TakeStandFailures());
			}
		}

		const FPoint Spot = Exposure(*Wind, Tree, From, N, Corridor);
		J.TrailMax = Spot.E;
		J.TrailWorstPos = From;
		const FPathExposure* PE = nullptr;
		int32 StartPath = INDEX_NONE, StartIndex = INDEX_NONE;
		if (Cache.Route.Num() >= 2 && (Cache.RouteDone < Cache.Route.Num() || Cache.NearDone < Cache.NearList.Num()))
		{
			// The route's points are still being judged: the safe side until they are. Only RouteDone points have values yet
			// (RouteE, RouteOnPath); the worst so far can already prove the piece too big.
			J.bProvisional = true;
			J.bOnRoute = true;
			J.RoutePoints = Cache.Route.Num();
			J.TrailPath = Cache.RoutePath;
			J.TrailEnd = Cache.RouteStart;
			J.TrailMax = Cache.RouteMax;
			if (Cache.RouteE.IsValidIndex(Cache.RouteWorst))
			{
				J.TrailWorst = Cache.RouteOnPath.IsValidIndex(Cache.RouteWorst) ? Cache.RouteOnPath[Cache.RouteWorst] : INDEX_NONE;
				J.TrailWorstPos = Cache.Route[Cache.RouteWorst].Pos;
			}
			if (Cache.NearMax > J.TrailMax)
			{
				J.TrailMax = Cache.NearMax;
				J.TrailWorst = INDEX_NONE;
				J.TrailWorstPos = Cache.NearPos;
				J.bNearCut = true;
			}
		}
		else if (Cache.Route.Num() >= 2)
		{
			J.bOnRoute = true;
			J.RoutePoints = Cache.Route.Num();
			J.TrailPath = Cache.RoutePath;
			J.TrailEnd = Cache.RouteStart;
			J.TrailMax = Cache.RouteMax;
			J.TrailWorst = Cache.RouteOnPath.IsValidIndex(Cache.RouteWorst) ? Cache.RouteOnPath[Cache.RouteWorst] : INDEX_NONE;
			J.TrailWorstPos = Cache.Route[Cache.RouteWorst].Pos;
			if (!bCutLeafBitten && Cache.NearMax > J.TrailMax)
			{
				J.TrailMax = Cache.NearMax;
				J.TrailWorst = INDEX_NONE;
				J.TrailWorstPos = Cache.NearPos;
				J.bNearCut = true;
			}
		}
		else if (Trails && Trails->FindHomeRouteStart(From, N, OwnPath, 100.f, CanCross, StartPath, StartIndex))
		{
			PE = GetPath(*Trails, StartPath, *Wind, Tree, Corridor);
			if (PE && StartIndex >= 0 && StartIndex < PE->Num())
			{
				J.TrailPath = StartPath;
				J.TrailEnd = StartIndex;
				if (PE->Max[StartIndex] > J.TrailMax)
				{
					J.TrailMax = PE->Max[StartIndex];
					J.TrailWorst = PE->Arg[StartIndex];
					J.TrailWorstPos = Trails->GetPoints(StartPath)[J.TrailWorst].Pos;
				}
				const FTrailPoint& S0 = Trails->GetPoints(StartPath)[StartIndex];
				const FPoint SP = Exposure(*Wind, Tree, S0.Pos, S0.Normal, Corridor);
				const float Step = FMath::Max(Between(*Wind, Spot, N, SP, S0.Normal), Chord(*Wind, Tree, FTrailPoint{ From, N }, S0, Corridor));
				if (Step > J.TrailMax)
				{
					J.TrailMax = Step;
					J.TrailWorst = INDEX_NONE;
					J.TrailWorstPos = From;
				}
			}
			else
			{
				PE = nullptr;
			}
		}
		if (J.TrailPath == INDEX_NONE && !J.bOnRoute) J.TrailMax = 1.f; // no trail home known: the safe side
		Cache.BudgetUsedMs += (FPlatformTime::Seconds() - CallT0) * 1000.0;

		// The leaves the line would work and the recruits' walks to them from the cut spot (the cut leaf's own included),
		// left out where ALineSystem::AddLine leaves them out (no approach). Within the frame's budget; the rest next frame.
		if (Lines)
		{
			TArray<int32> Patch;
			Lines->BuildLinePatch(Leaf, Size, bCutLeafBitten, Patch);
			for (int32 L : Patch)
			{
				FCutCache::FLeafWalk* Walk = Cache.Leaves.Find(L);
				if (!Walk)
				{
					if (BudgetMs > 0.0 && Cache.BudgetUsedMs >= BudgetMs)
					{
						J.bProvisional = true;
						continue;
					}
					const double LeafT0 = FPlatformTime::Seconds();
					FCutCache::FLeafWalk New;
					TArray<FTrailPoint> Approach;
					New.bOk = Tree->BuildLeafApproach(From, FromBranch, L, Lines->Tuning.PatchMaxWalk + 300.f, Approach);
					if (New.bOk)
					{
						int32 Worst = INDEX_NONE;
						New.Max = RouteMax(*Wind, Tree, Approach, 0, Approach.Num() - 1, Corridor, &Worst);
						New.WorstPos = Approach.IsValidIndex(Worst) ? Approach[Worst].Pos : From;
						New.Num = Approach.Num();
						New.FirstPos = Approach[0].Pos;
						New.LastPos = Approach.Last().Pos;
					}
					Walk = &Cache.Leaves.Add(L, New);
					Cache.BudgetUsedMs += (FPlatformTime::Seconds() - LeafT0) * 1000.0;
				}
				if (!Walk->bOk) continue;
				++J.PatchLeaves;
				if (J.LeafWorst == INDEX_NONE || Walk->Max > J.LeafMax)
				{
					J.LeafMax = Walk->Max;
					J.LeafWorst = L;
					J.LeafWorstPos = Walk->WorstPos;
				}
			}
		}

		J.RouteRatio = J.Ratio * FMath::Max(J.TrailMax, J.LeafMax);
		J.Label = J.Ratio < 1.f ? ELabel::AnyGust : (J.RouteRatio < 1.f ? ELabel::ThisTrail : ELabel::TooBig);
		// Leaves not judged yet: a piece too big for open bark is "too big for a gust" until they are (no place, no tint).
		if (J.bProvisional && J.Ratio >= 1.f && J.Label == ELabel::ThisTrail) J.Label = ELabel::TooBig;
		if (J.Label == ELabel::TooBig && !(J.bProvisional && J.RouteRatio < 1.f))
		{
			J.Where = J.TrailMax >= J.LeafMax ? WhereAt(Tree, J.TrailWorstPos) : EWhere::Leaves;
			const float NeedR = 1.f / FMath::Max(J.Ratio, 1e-3f);
			// The tint marks the scout's own trail only (short routes: always; with them off the route may follow another
			// trail, and then nothing is tinted), by each stretch's own value.
			if (J.bOnRoute && J.TrailPath != INDEX_NONE && J.TrailPath == OwnPath && J.TrailMax * J.Ratio >= 1.f)
			{
				TArray<int32> Hot;
				// Only the points judged so far have values (RouteE and RouteOnPath hold RouteDone entries while the judgement is
				// provisional): the rest are neither tinted nor read.
				const int32 Judged = FMath::Min3(Cache.Route.Num(), Cache.RouteE.Num(), Cache.RouteOnPath.Num());
				for (int32 k = 0; k < Cache.Route.Num(); ++k)
				{
					if (k > 0) J.TrailLength += FVector::Dist(Cache.Route[k - 1].Pos, Cache.Route[k].Pos);
					if (k >= Judged || Cache.RouteE[k] < NeedR) continue;
					if (k > 0 && Cache.RouteE[k - 1] >= NeedR) J.TintLength += FVector::Dist(Cache.Route[k - 1].Pos, Cache.Route[k].Pos);
					if (Cache.RouteOnPath[k] != INDEX_NONE) Hot.Add(Cache.RouteOnPath[k]);
				}
				Hot.Sort();
				for (int32 i : Hot)
				{
					if (J.TintStretches.Num() && J.TintStretches.Last().Y >= i - 1) J.TintStretches.Last().Y = FMath::Max(J.TintStretches.Last().Y, i);
					else J.TintStretches.Add(FIntPoint(i, i));
				}
				int32 Best = INDEX_NONE;
				for (int32 s = 0; s < J.TintStretches.Num(); ++s)
				{
					const FIntPoint& S = J.TintStretches[s];
					if (J.TrailWorst != INDEX_NONE && S.X <= J.TrailWorst && J.TrailWorst <= S.Y) { Best = s; break; }
					if (Best == INDEX_NONE || S.Y - S.X > J.TintStretches[Best].Y - J.TintStretches[Best].X) Best = s;
				}
				if (Best != INDEX_NONE)
				{
					J.TintFirst = J.TintStretches[Best].X;
					J.TintLast = J.TintStretches[Best].Y;
				}
			}
			// Fallback (no route): the walked trail's own points where a full gust takes the piece.
			else if (PE && J.TrailPath == OwnPath && J.TrailWorst != INDEX_NONE && J.TrailMax * J.Ratio >= 1.f)
			{
				const TArray<FTrailPoint>& Pts = Trails->GetPoints(J.TrailPath);
				for (int32 i = 0; i <= J.TrailEnd; ++i)
				{
					if (i > 0) J.TrailLength += FVector::Dist(Pts[i - 1].Pos, Pts[i].Pos);
					if (PE->E[i] < NeedR) continue;
					if (J.TintStretches.Num() && J.TintStretches.Last().Y == i - 1) J.TintStretches.Last().Y = i;
					else J.TintStretches.Add(FIntPoint(i, i));
					if (i > 0 && PE->E[i - 1] >= NeedR) J.TintLength += FVector::Dist(Pts[i - 1].Pos, Pts[i].Pos);
				}
				if (J.TintStretches.Num())
				{
					J.TintFirst = J.TintStretches[0].X;
					J.TintLast = J.TintStretches[0].Y;
				}
			}
		}
		J.bValid = true;
		if (bQuantised && !J.bProvisional) Cache.BySize.Add(Key, J);
		return J;
	}

	FString LabelText(const FJudgement& J, bool bAmber)
	{
		switch (J.Label)
		{
		case ELabel::AnyGust: return TEXT("Safe in any gust");
		// With amber off (bRouteRiskAmber, the fallback): too big for open bark, but no stretch of this trail is proven over
		// the limit, so no place and no tint.
		case ELabel::ThisTrail: return bAmber ? TEXT("Safe on this trail") : TEXT("Too big for a gust");
		case ELabel::TooBig:
			if (J.bProvisional && J.RouteRatio < 1.f) return TEXT("Too big for a gust"); // the leaves' walks not judged yet
			switch (J.Where)
			{
			case EWhere::Trunk: return TEXT("Too big for this trail: the gust takes it on the trunk");
			case EWhere::Branch: return TEXT("Too big for this trail: the gust takes it on a branch");
			case EWhere::Twig: return TEXT("Too big for this trail: the gust takes it on a twig");
			case EWhere::Ground: return TEXT("Too big for this trail: the gust takes it on the ground");
			case EWhere::Leaves: return TEXT("Too big for this trail: the gust takes it at the leaves");
			default: return TEXT("Too big for this trail");
			}
		default: return FString();
		}
	}

	const TCHAR* LabelName(ELabel Label)
	{
		switch (Label)
		{
		case ELabel::AnyGust: return TEXT("safe in any gust");
		case ELabel::ThisTrail: return TEXT("safe on this trail");
		case ELabel::TooBig: return TEXT("too big for this trail");
		default: return TEXT("none");
		}
	}

	const TCHAR* WhereName(EWhere Where)
	{
		switch (Where)
		{
		case EWhere::Ground: return TEXT("ground");
		case EWhere::Trunk: return TEXT("trunk");
		case EWhere::Branch: return TEXT("branch");
		case EWhere::Twig: return TEXT("twig");
		case EWhere::Leaves: return TEXT("leaves");
		default: return TEXT("-");
		}
	}

	FString Describe(const FJudgement& J)
	{
		if (!J.bValid) return TEXT("no judgement (no wind, tree or leaf)");
		return FString::Printf(TEXT("size %.2f, arc %.3f; trail home %s%s max %.3f at %s (%.1f m high); leaves %d, max %.3f%s; route ratio %.3f: label %d (%s%s%s)%s%s"),
			J.Size, J.Ratio,
			J.bOnRoute ? *FString::Printf(TEXT("the line's route (%d points, from path %d point %d)"), J.RoutePoints, J.TrailPath, J.TrailEnd)
				: (J.TrailPath == INDEX_NONE ? TEXT("unknown (counts as 1)") : *FString::Printf(TEXT("path %d to point %d (no route built)"), J.TrailPath, J.TrailEnd)),
			TEXT(","), J.TrailMax,
			J.bNearCut ? TEXT("the walk near the cut") : (J.TrailWorst == INDEX_NONE ? TEXT("the cut spot") : *FString::Printf(TEXT("point %d"), J.TrailWorst)), J.TrailWorstPos.Z / 100.0,
			J.PatchLeaves, J.LeafMax, J.LeafWorst == INDEX_NONE ? TEXT("") : *FString::Printf(TEXT(" (walk to leaf %d, %.1f m high)"), J.LeafWorst, J.LeafWorstPos.Z / 100.0),
			J.RouteRatio, (int32)J.Label, LabelName(J.Label), J.Label == ELabel::TooBig ? TEXT(", ") : TEXT(""),
			J.Label == ELabel::TooBig ? WhereName(J.Where) : TEXT(""),
			J.TintFirst != INDEX_NONE ? *FString::Printf(TEXT("; worst stretch points %d to %d; over the line %d stretches, %.1f m of the trail's %.1f m"),
				J.TintFirst, J.TintLast, J.TintStretches.Num(), J.TintLength / 100.0, J.TrailLength / 100.0) : TEXT(""),
			J.bProvisional ? TEXT("; provisional (leaves still being judged)") : TEXT(""));
	}

	FJudgement JudgeLine(const AWindSystem& Wind, const ATreeActor* Tree, float Ratio, float Corridor, const TArray<FTrailPoint>& Route,
		const TArray<TArray<FTrailPoint>>& Approaches, const FPathExposure* Walk, const TArray<FTrailPoint>* WalkPoints,
		const TArray<int32>* Patch, const FCutCache* Cache)
	{
		FJudgement J;
		J.Ratio = Ratio;
		J.bOnRoute = true;
		J.RoutePoints = Route.Num();
		int32 Worst = INDEX_NONE;
		const bool bArc = Cache && Cache->Tree.Get() == Tree && Tree && Cache->TreeShape == Tree->GetShapeVersion() &&
			Cache->Yaw == Wind.GetBaseYaw() && Cache->Corridor == Corridor && Cache->RouteDone >= Cache->Route.Num() && Cache->Route.Num() >= 2;
		J.TrailMax = Route.Num() ? RouteValues(Wind, Tree, Route, Corridor, Walk, WalkPoints, nullptr, &Worst, nullptr, bArc ? Cache : nullptr, &J.ReusedPoints) : 1.f;
		J.TrailWorstPos = Route.IsValidIndex(Worst) ? Route[Worst].Pos : FVector::ZeroVector;
		J.PatchLeaves = Approaches.Num();
		for (int32 a = 0; a < Approaches.Num(); ++a)
		{
			const TArray<FTrailPoint>& A = Approaches[a];
			if (A.Num() == 0) continue;
			int32 W = INDEX_NONE;
			float M = -1.f;
			FVector MPos = A[0].Pos;
			// The arc judged this leaf's walk from the same spot: reuse it if it is the same walk, point for point.
			if (Cache && Patch && Patch->IsValidIndex(a))
			{
				if (const FCutCache::FLeafWalk* LW = Cache->Leaves.Find((*Patch)[a]); LW && LW->bOk && LW->Num == A.Num() &&
					LW->FirstPos.Equals(A[0].Pos, 0.01) && LW->LastPos.Equals(A.Last().Pos, 0.01))
				{
					M = LW->Max;
					MPos = LW->WorstPos;
				}
			}
			if (M < 0.f)
			{
				M = RouteMax(Wind, Tree, A, 0, A.Num() - 1, Corridor, &W);
				MPos = A.IsValidIndex(W) ? A[W].Pos : A[0].Pos;
			}
			// The recruit's walk joins the route's end to the approach (ALineSystem::Depart): that step too.
			if (Route.Num())
			{
				const FPoint E0 = Exposure(Wind, Tree, Route.Last().Pos, Route.Last().Normal, Corridor);
				const FPoint E1 = Exposure(Wind, Tree, A[0].Pos, A[0].Normal, Corridor);
				M = FMath::Max(M, FMath::Max(Between(Wind, E0, Route.Last().Normal, E1, A[0].Normal), Chord(Wind, Tree, Route.Last(), A[0], Corridor)));
				if (A.Num() > 1)
				{
					const FPoint E2 = Exposure(Wind, Tree, A[1].Pos, A[1].Normal, Corridor);
					M = FMath::Max(M, Chord(Wind, Tree, Route.Last(), A[1], Corridor));
				}
			}
			if (J.LeafWorst == INDEX_NONE || M > J.LeafMax)
			{
				J.LeafMax = M;
				J.LeafWorst = Patch && Patch->IsValidIndex(a) ? (*Patch)[a] : a;
				J.LeafWorstPos = MPos;
			}
		}
		J.RouteRatio = J.Ratio * FMath::Max(J.TrailMax, J.LeafMax);
		J.Label = J.Ratio < 1.f ? ELabel::AnyGust : (J.RouteRatio < 1.f ? ELabel::ThisTrail : ELabel::TooBig);
		if (J.Label == ELabel::TooBig) J.Where = J.TrailMax >= J.LeafMax ? WhereAt(Tree, J.TrailWorstPos) : EWhere::Leaves;
		J.bValid = true;
		return J;
	}
}
