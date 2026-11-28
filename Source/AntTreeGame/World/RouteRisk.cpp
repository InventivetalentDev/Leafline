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

	/** Facing (AWindSystem::GetExposure's) with the day's direction turned up to the wander toward the normal. */
	float FacingWithWander(const AWindSystem& Wind, const FVector& N)
	{
		const FVector Upwind = -FRotator(0.f, Wind.GetBaseYaw(), 0.f).Vector();
		const double H = FVector2D(N.X, N.Y).Size();
		double Dot = 0.0;
		if (H > 1e-6)
		{
			const double C = FMath::Clamp((N.X * Upwind.X + N.Y * Upwind.Y) / H, -1.0, 1.0);
			const double Angle = FMath::Max(FMath::Acos(C) - FMath::DegreesToRadians((double)Wind.Tuning.DirectionWanderDeg), 0.0);
			Dot = H * FMath::Cos(Angle);
		}
		return FMath::Clamp(float(Dot) * 0.5f + 0.5f, 0.f, 1.f);
	}

	/** Open (AWindSystem::GetExposure's): sheltered only if the bark upwind blocks the base direction and the whole wander. */
	float OpenWithWander(const AWindSystem& Wind, const ATreeActor* Tree, const FVector& P, const FVector& N)
	{
		if (!Tree) return 1.f;
		const FVector Start = P + N * 25.0;
		const float Base = Wind.GetBaseYaw();
		const float W = Wind.Tuning.DirectionWanderDeg;
		const float Offsets[5] = { 0.f, -W, W, -0.5f * W, 0.5f * W };
		for (float O : Offsets)
		{
			const FVector Dir = FRotator(0.f, Base + O, 0.f).Vector();
			double HitT = 1.0;
			if (!Tree->GetField().March(Start, Start - Dir * Wind.Tuning.ShelterDistance, 5.0, HitT) || HitT >= 1.0) return 1.f;
		}
		return Wind.Tuning.ShelterFactor;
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
}

namespace RouteRisk
{
	FPoint Exposure(const AWindSystem& Wind, const ATreeActor* Tree, const FVector& P, const FVector& N)
	{
		FPoint Out;
		if (Tree && Tree->FindKnotAt(P) != INDEX_NONE)
		{
			Out.bKnot = true;
			Out.E = Out.Facing = Out.Open = 0.f;
			return Out;
		}
		Out.Facing = FacingWithWander(Wind, N);
		// On the lee face the open part does not matter for the point; 1 keeps the turn toward it on the safe side.
		Out.Open = Out.Facing > 0.01f ? OpenWithWander(Wind, Tree, P, N) : 1.f;
		Out.E = Out.Facing * Out.Open;
		return Out;
	}

	float Between(const AWindSystem& Wind, const FPoint& A, const FVector& NA, const FPoint& B, const FVector& NB)
	{
		if (A.bKnot || B.bKnot) return 0.f;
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
			Best = FMath::Max(Best, Nk.Normalize() ? FacingWithWander(Wind, Nk) : 1.f);
		}
		return Best * FMath::Max(A.Open, B.Open);
	}

	float Chord(const AWindSystem& Wind, const ATreeActor* Tree, const FTrailPoint& A, const FTrailPoint& B, float Floor)
	{
		if (!Tree) return 0.f;
		constexpr double RideHeight = 1.5; // the ants' (FAntMoveTuning::RideHeight), as the route points are laid
		const double Len = FVector::Dist(A.Pos, B.Pos);
		const int32 N = FMath::CeilToInt(Len / 2.0);
		float Best = 0.f;
		for (int32 k = 1; k < N; ++k)
		{
			FVector Q = FMath::Lerp(A.Pos, B.Pos, double(k) / N), Nq;
			if (!Tree->GetField().Project(Q, Nq, RideHeight)) continue;
			if (Tree->FindKnotAt(Q) != INDEX_NONE) continue;
			const float F = FacingWithWander(Wind, Nq);
			if (F <= FMath::Max(Best, Floor)) continue;
			Best = FMath::Max(Best, F * OpenWithWander(Wind, Tree, Q, Nq));
		}
		return Best;
	}

	float RouteMax(const AWindSystem& Wind, const ATreeActor* Tree, const TArray<FTrailPoint>& Route, int32 First, int32 Last, int32* OutWorst)
	{
		float Best = 0.f;
		int32 Worst = INDEX_NONE;
		FPoint Prev;
		FVector PrevN = FVector::UpVector;
		First = FMath::Max(First, 0);
		Last = FMath::Min(Last, Route.Num() - 1);
		for (int32 i = First; i <= Last; ++i)
		{
			const FPoint X = Exposure(Wind, Tree, Route[i].Pos, Route[i].Normal);
			float V = X.E;
			if (i > First) V = FMath::Max(V, FMath::Max(Between(Wind, Prev, PrevN, X, Route[i].Normal), Chord(Wind, Tree, Route[i - 1], Route[i], Best)));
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

	void FPathExposure::Update(const TArray<FTrailPoint>& Points, const AWindSystem& Wind, const ATreeActor* InTree)
	{
		const float BaseYaw = Wind.GetBaseYaw();
		const float W = Wind.Tuning.DirectionWanderDeg;
		const int32 Shape = InTree ? InTree->GetShapeVersion() : INDEX_NONE;
		const int32 Knots = InTree ? InTree->GetKnots().Num() : 0;
		const bool bStale = Yaw != BaseYaw || Wander != W || TreeShape != Shape || KnotCount != Knots || Tree.Get() != InTree ||
			E.Num() > Points.Num() || (E.Num() > 0 && (!Points[0].Pos.Equals(FirstPos, 0.01) || !Points[E.Num() - 1].Pos.Equals(LastPos, 0.01)));
		if (bStale)
		{
			E.Reset();
			Max.Reset();
			Arg.Reset();
			Yaw = BaseYaw;
			Wander = W;
			TreeShape = Shape;
			KnotCount = Knots;
			Tree = InTree;
		}
		for (int32 i = E.Num(); i < Points.Num(); ++i)
		{
			const FTrailPoint& P = Points[i];
			const FPoint X = Exposure(Wind, InTree, P.Pos, P.Normal);
			float V = X.E;
			if (i > 0) V = FMath::Max(V, Between(Wind, Last, LastNormal, X, P.Normal));
			else FirstPos = P.Pos;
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

	const FPathExposure* GetPath(const ATrailNetwork& Trails, int32 Path, const AWindSystem& Wind, const ATreeActor* Tree)
	{
		if (Path < 0 || Path >= Trails.NumPaths()) return nullptr;
		if (GTrails.Get() != &Trails)
		{
			GTrails = &Trails;
			GPaths.Reset();
		}
		if (GPaths.Num() < Trails.NumPaths()) GPaths.SetNum(Trails.NumPaths());
		GPaths[Path].Update(Trails.GetPoints(Path), Wind, Tree);
		return &GPaths[Path];
	}

	FJudgement Judge(const AAntPawn& Scout, int32 Leaf, float Size, FCutCache& Cache, bool bQuantised, bool bCutLeafBitten)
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

		// The recruits' walks start where the line ends: the cut spot (where the scout stands), on its branch.
		const FVector From = M->GetSurfacePosition();
		const FVector N = M->GetSurfaceNormal();
		int32 FromBranch = M->GetCurrentBranch();
		if (FromBranch == INDEX_NONE) FromBranch = Tree->GetLeaves().Get(Leaf).Branch; // as AAntPawn::DebugCutLeaf records it
		if (Cache.Tree.Get() != Tree || !Cache.From.Equals(From, 1.0) || Cache.FromBranch != FromBranch || Cache.Yaw != Wind->GetBaseYaw() ||
			Cache.TreeShape != Tree->GetShapeVersion())
		{
			Cache.Reset();
			Cache.Tree = Tree;
			Cache.From = From;
			Cache.FromBranch = FromBranch;
			Cache.Yaw = Wind->GetBaseYaw();
			Cache.TreeShape = Tree->GetShapeVersion();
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
		// scout's trail grows): its straight steps cross bark the scout did not walk (a short route's shortcuts, the loops
		// cut out), and one of them can meet more exposure than the walked trail does (seed 1112 day 18: 0.765 against 0.753).
		auto CanCross = [Tree](const FVector& A, const FVector& B) { return Tree->StaysOnBark(A, B); };
		const int32 OwnPointsNow = Trails && OwnPath >= 0 && OwnPath < Trails->NumPaths() ? Trails->GetPoints(OwnPath).Num() : 0;
		if (Trails && (!Cache.bRouteBuilt || Cache.RouteOwnPoints != OwnPointsNow))
		{
			Cache.bRouteBuilt = true;
			Cache.RouteOwnPoints = OwnPointsNow;
			Cache.Route.Reset();
			Cache.RouteE.Reset();
			Cache.RouteOnPath.Reset();
			Cache.RouteMax = 0.f;
			Cache.RouteWorst = INDEX_NONE;
			Cache.RoutePath = Cache.RouteStart = INDEX_NONE;
			if (D && D->AreShortLinesOn())
			{
				// P2's builder, with AddLine's rules: only this scout's own walk, from its point nearest the cut. It shares
				// the walk's search with the walk home and the line (kept until the walk grows).
				FShortRouteRules Rules;
				Rules.Reach = D->Tuning.ShortcutReach;
				Rules.Detour = D->Tuning.ShortcutDetour;
				Trails->BuildShortRoute(From, N, OwnPath, *Tree, Rules, Cache.Route);
				Cache.RoutePath = OwnPath;
				Cache.RouteStart = OwnPointsNow - 1;
				// The arc judges before the bite; the line is built after it, on the walk with the cut spot added, so its last
				// steps may differ within a shortcut's reach of the cut. Cover that stretch: every walk point within reach
				// (with its turn) and the straight step from the cut spot to each, as the follower would walk it.
				if (const FPathExposure* OwnPE = GetPath(*Trails, OwnPath, *Wind, Tree))
				{
					const TArray<FTrailPoint>& Pts = Trails->GetPoints(OwnPath);
					const double Reach = D->Tuning.ShortcutReach + 10.0;
					const FTrailPoint CutPt{ From, N };
					for (int32 j = 0; j < Pts.Num() && j < OwnPE->Num(); ++j)
					{
						if (FVector::DistSquared(Pts[j].Pos, From) > Reach * Reach) continue;
						const float V = FMath::Max(OwnPE->E[j], Chord(*Wind, Tree, CutPt, Pts[j], Cache.NearMax));
						if (V > Cache.NearMax)
						{
							Cache.NearMax = V;
							Cache.NearPos = Pts[j].Pos;
						}
					}
				}
			}
			else
			{
				Trails->FindHomeRouteStart(From, N, OwnPath, 100.f, CanCross, Cache.RoutePath, Cache.RouteStart);
				Trails->BuildReturnRoute(From, N, OwnPath, 100.f, CanCross, Cache.Route);
			}
			if (Cache.Route.Num() >= 2)
			{
				FPoint Prev;
				for (int32 i = 0; i < Cache.Route.Num(); ++i)
				{
					const FTrailPoint& P = Cache.Route[i];
					const FPoint X = Exposure(*Wind, Tree, P.Pos, P.Normal);
					float V = X.E;
					if (i > 0) V = FMath::Max(V, FMath::Max(Between(*Wind, Prev, Cache.Route[i - 1].Normal, X, P.Normal),
						Chord(*Wind, Tree, Cache.Route[i - 1], P, Cache.RouteMax)));
					Cache.RouteE.Add(V);
					if (Cache.RouteWorst == INDEX_NONE || V > Cache.RouteMax)
					{
						Cache.RouteMax = V;
						Cache.RouteWorst = i;
					}
					Prev = X;
				}
				// Which route points are points of the trail it starts on (copied, so the same position), for the tint.
				TMap<FIntVector, int32> OnPath;
				if (Cache.RoutePath != INDEX_NONE)
				{
					const TArray<FTrailPoint>& Pts = Trails->GetPoints(Cache.RoutePath);
					for (int32 k = 0; k <= Cache.RouteStart && k < Pts.Num(); ++k)
					{
						OnPath.Add(FIntVector(FMath::RoundToInt(Pts[k].Pos.X * 10.0), FMath::RoundToInt(Pts[k].Pos.Y * 10.0), FMath::RoundToInt(Pts[k].Pos.Z * 10.0)), k);
					}
				}
				for (const FTrailPoint& P : Cache.Route)
				{
					const int32* K = OnPath.Find(FIntVector(FMath::RoundToInt(P.Pos.X * 10.0), FMath::RoundToInt(P.Pos.Y * 10.0), FMath::RoundToInt(P.Pos.Z * 10.0)));
					Cache.RouteOnPath.Add(K ? *K : INDEX_NONE);
				}
			}
		}

		const FPoint Spot = Exposure(*Wind, Tree, From, N);
		J.TrailMax = Spot.E;
		J.TrailWorstPos = From;
		const FPathExposure* PE = nullptr;
		int32 StartPath = INDEX_NONE, StartIndex = INDEX_NONE;
		if (Cache.Route.Num() >= 2)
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
			PE = GetPath(*Trails, StartPath, *Wind, Tree);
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
				const float Step = Between(*Wind, Spot, N, Exposure(*Wind, Tree, S0.Pos, S0.Normal), S0.Normal);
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

		// The leaves the line would work and the recruits' walks to them from the cut spot (the cut leaf's own included),
		// left out where ALineSystem::AddLine leaves them out (no approach).
		if (Lines)
		{
			TArray<int32> Patch;
			Lines->BuildLinePatch(Leaf, Size, bCutLeafBitten, Patch);
			for (int32 L : Patch)
			{
				FCutCache::FLeafWalk* Walk = Cache.Leaves.Find(L);
				if (!Walk)
				{
					FCutCache::FLeafWalk New;
					TArray<FTrailPoint> Approach;
					New.bOk = Tree->BuildLeafApproach(From, FromBranch, L, Lines->Tuning.PatchMaxWalk + 300.f, Approach);
					if (New.bOk)
					{
						int32 Worst = INDEX_NONE;
						New.Max = RouteMax(*Wind, Tree, Approach, 0, Approach.Num() - 1, &Worst);
						New.WorstPos = Approach.IsValidIndex(Worst) ? Approach[Worst].Pos : From;
					}
					Walk = &Cache.Leaves.Add(L, New);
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
		if (J.Label == ELabel::TooBig)
		{
			J.Where = J.TrailMax >= J.LeafMax ? WhereAt(Tree, J.TrailWorstPos) : EWhere::Leaves;
			const float NeedR = 1.f / FMath::Max(J.Ratio, 1e-3f);
			if (J.bOnRoute && J.TrailPath != INDEX_NONE && J.TrailMax * J.Ratio >= 1.f)
			{
				// The route's points over the line (route ratio 1 or more), mapped onto the trail they were walked on; a
				// straight step's own points are not drawn yet (the line draws them when it is laid).
				TArray<int32> Hot;
				for (int32 k = 0; k < Cache.Route.Num(); ++k)
				{
					if (k > 0) J.TrailLength += FVector::Dist(Cache.Route[k - 1].Pos, Cache.Route[k].Pos);
					if (Cache.RouteE[k] < NeedR) continue;
					if (k > 0 && Cache.RouteE[k - 1] >= NeedR) J.TintLength += FVector::Dist(Cache.Route[k - 1].Pos, Cache.Route[k].Pos);
					if (Cache.RouteOnPath[k] != INDEX_NONE) Hot.Add(Cache.RouteOnPath[k]);
				}
				Hot.Sort();
				for (int32 i : Hot)
				{
					if (J.TintStretches.Num() && J.TintStretches.Last().Y >= i - 1) J.TintStretches.Last().Y = FMath::Max(J.TintStretches.Last().Y, i);
					else J.TintStretches.Add(FIntPoint(i, i));
				}
				// The worst stretch: the one holding the worst point, else the longest.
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
			// Fallback (no route): the walked trail's points around the worst one where a full gust takes the piece.
			else if (PE && J.TrailWorst != INDEX_NONE && J.TrailMax * J.Ratio >= 1.f)
			{
				const float Need = 1.f / FMath::Max(J.Ratio, 1e-3f);
				int32 A = J.TrailWorst, B = J.TrailWorst;
				while (A > 0 && PE->E[A - 1] >= Need) --A;
				while (B < J.TrailEnd && PE->E[B + 1] >= Need) ++B;
				J.TintFirst = A;
				J.TintLast = B;
				// Every run of the trail home over the line, so the tint shows how little of the trail is the problem.
				const TArray<FTrailPoint>& Pts = Trails->GetPoints(J.TrailPath);
				for (int32 i = 0; i <= J.TrailEnd; ++i)
				{
					if (i > 0) J.TrailLength += FVector::Dist(Pts[i - 1].Pos, Pts[i].Pos);
					if (PE->E[i] < Need) continue;
					if (J.TintStretches.Num() && J.TintStretches.Last().Y == i - 1) J.TintStretches.Last().Y = i;
					else J.TintStretches.Add(FIntPoint(i, i));
					if (i > 0 && PE->E[i - 1] >= Need) J.TintLength += FVector::Dist(Pts[i - 1].Pos, Pts[i].Pos);
				}
			}
		}
		J.bValid = true;
		if (bQuantised) Cache.BySize.Add(Key, J);
		return J;
	}

	FString LabelText(const FJudgement& J)
	{
		switch (J.Label)
		{
		case ELabel::AnyGust: return TEXT("Safe in any gust");
		case ELabel::ThisTrail: return TEXT("Safe on this trail");
		case ELabel::TooBig:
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
		return FString::Printf(TEXT("size %.2f, arc %.3f; trail home %s%s max %.3f at %s (%.1f m high); leaves %d, max %.3f%s; route ratio %.3f: label %d (%s%s%s)%s"),
			J.Size, J.Ratio,
			J.bOnRoute ? *FString::Printf(TEXT("the line's route (%d points, from path %d point %d)"), J.RoutePoints, J.TrailPath, J.TrailEnd)
				: (J.TrailPath == INDEX_NONE ? TEXT("unknown (counts as 1)") : *FString::Printf(TEXT("path %d to point %d (no route built)"), J.TrailPath, J.TrailEnd)),
			TEXT(","), J.TrailMax,
			J.bNearCut ? TEXT("the walk near the cut") : (J.TrailWorst == INDEX_NONE ? TEXT("the cut spot") : *FString::Printf(TEXT("point %d"), J.TrailWorst)), J.TrailWorstPos.Z / 100.0,
			J.PatchLeaves, J.LeafMax, J.LeafWorst == INDEX_NONE ? TEXT("") : *FString::Printf(TEXT(" (walk to leaf %d, %.1f m high)"), J.LeafWorst, J.LeafWorstPos.Z / 100.0),
			J.RouteRatio, (int32)J.Label, LabelName(J.Label), J.Label == ELabel::TooBig ? TEXT(", ") : TEXT(""),
			J.Label == ELabel::TooBig ? WhereName(J.Where) : TEXT(""),
			J.TintFirst != INDEX_NONE ? *FString::Printf(TEXT("; worst stretch points %d to %d; over the line %d stretches, %.1f m of the trail's %.1f m"),
				J.TintFirst, J.TintLast, J.TintStretches.Num(), J.TintLength / 100.0, J.TrailLength / 100.0) : TEXT(""));
	}

	void CheckLine(const AWindSystem& Wind, const ATreeActor* Tree, int32 LineNumber, const FJudgement& J,
		const TArray<FTrailPoint>& Route, const TArray<TArray<FTrailPoint>>& Approaches, const FJudgement* Arc)
	{
		int32 Worst = INDEX_NONE;
		const float RouteE = RouteMax(Wind, Tree, Route, 0, Route.Num() - 1, &Worst);
		float ApproachE = 0.f;
		for (const TArray<FTrailPoint>& A : Approaches) ApproachE = FMath::Max(ApproachE, RouteMax(Wind, Tree, A, 0, A.Num() - 1));
		const float Ratio = J.Ratio * FMath::Max(RouteE, ApproachE);
		const bool bBreach = J.Label != ELabel::TooBig && J.Ratio >= 1.f && Ratio >= 1.f;
		// Against the line's own judgement (made after the bite, on the walk AddLine builds from) and, if given, the arc's (what
		// the player saw, before the bite, on the walk without the cut spot).
		const bool bAbove = RouteE > J.TrailMax + 1e-3f || ApproachE > J.LeafMax + 1e-3f ||
			(Arc && Arc->bValid && (RouteE > Arc->TrailMax + 1e-3f || ApproachE > Arc->LeafMax + 1e-3f));
		const FString ArcText = Arc && Arc->bValid && (Arc->Label != J.Label || FMath::Abs(Arc->RouteRatio - J.RouteRatio) > 1e-3f)
			? FString::Printf(TEXT("; the arc showed label %d, route ratio %.3f (trail %.3f, leaves %.3f)"), (int32)Arc->Label, Arc->RouteRatio, Arc->TrailMax, Arc->LeafMax)
			: FString();
		const FString Text = FString::Printf(TEXT("Route risk check line %d: label %d (%s) at the cut, route ratio %.3f (trail %.3f, leaves %.3f)%s; the line's route max %.3f (point %d of %d, %.1f m high), its %d approaches max %.3f: ratio %.3f%s%s"),
			LineNumber, (int32)J.Label, LabelName(J.Label), J.RouteRatio, J.TrailMax, J.LeafMax, *ArcText, RouteE, Worst, Route.Num(),
			Route.IsValidIndex(Worst) ? Route[Worst].Pos.Z / 100.0 : 0.0, Approaches.Num(), ApproachE, Ratio,
			bAbove ? TEXT("; the line meets more exposure than the cut judged") : TEXT(""),
			bBreach ? TEXT("; A FULL GUST CAN TAKE THIS LINE'S PIECES") : TEXT(""));
		if (bBreach)
		{
			UE_LOG(LogLeafline, Warning, TEXT("%s"), *Text);
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("%s"), *Text);
		}
	}
}
