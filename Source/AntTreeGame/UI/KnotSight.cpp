#include "UI/KnotSight.h"
#include "AntTreeGame.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	bool IsTrunk(const ATreeActor& Tree, int32 Branch)
	{
		const TArray<FTreeBranch>& B = Tree.GetSkeleton().Branches;
		return B.IsValidIndex(Branch) && B[Branch].Level == 0;
	}

	/** Why knot K is not clearly on screen, or nullptr when it is. */
	const TCHAR* NotInView(const ATreeActor& Tree, const FTreeKnot& K, const APlayerController& PC, const FVector& CamPos,
		const FVector& CamFwd, int32 ViewX, int32 ViewY, double FacingMin)
	{
		// Just off the hollow's floor: the point the player looks at.
		const FVector Target = K.Center + K.Normal * 10.0;
		// The hollow faces away from the camera: the wood is in between, wherever it would be on screen.
		const double Facing = FVector::DotProduct((CamPos - K.Center).GetSafeNormal(), K.Normal);
		if (Facing <= 0.0) return IsTrunk(Tree, K.Branch) ? TEXT("behind the trunk") : TEXT("on the far side of its branch");
		if (FVector::DotProduct(Target - CamPos, CamFwd) < 20.0) return TEXT("behind the camera");
		FVector2D S;
		if (!PC.ProjectWorldLocationToScreen(Target, S, false)) return TEXT("behind the camera");
		const double MX = 0.05 * ViewX, MY = 0.05 * ViewY;
		if (S.X < MX || S.X > ViewX - MX || S.Y < MY || S.Y > ViewY - MY) return TEXT("off screen");
		if (Facing < FacingMin) return TEXT("edge-on");
		// A clear line from the camera to the hollow against the drawn bark (no dents: the mesh has none).
		const FTreeField& Field = Tree.GetField();
		const FTreeField::FNoDentsScope NoDents(&Field);
		const FVector Dir = (Target - CamPos).GetSafeNormal();
		const double L = FVector::Dist(CamPos, Target) - 5.0;
		double Hit = 1.0;
		if (L > 10.0 && Field.March(CamPos, CamPos + Dir * L, 1.0, Hit))
		{
			int32 B = INDEX_NONE;
			Field.Distance(CamPos + Dir * (Hit * L), &B);
			if (B == INDEX_NONE) return TEXT("behind the ground");
			if (B == K.Branch) return IsTrunk(Tree, B) ? TEXT("behind the trunk") : TEXT("behind its branch");
			return IsTrunk(Tree, B) ? TEXT("behind the trunk") : TEXT("behind another branch");
		}
		return nullptr;
	}
}

LeafKnotSight::FResult LeafKnotSight::Find(const ATreeActor* Tree, const APlayerController* PC, const FVector& AntPos, double Range, double FacingMin)
{
	FResult R;
	if (!Tree || !PC || !PC->PlayerCameraManager || !Tree->GetField().IsValid())
	{
		R.Why = TEXT("no tree or camera");
		return R;
	}
	const TArray<FTreeKnot>& Knots = Tree->GetKnots();
	if (Knots.Num() == 0)
	{
		R.Why = TEXT("no knots on this tree");
		return R;
	}
	int32 ViewX = 0, ViewY = 0;
	PC->GetViewportSize(ViewX, ViewY);
	if (ViewX <= 0 || ViewY <= 0)
	{
		R.Why = TEXT("no viewport");
		return R;
	}
	const FVector CamPos = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	// The knots within Range of the ant, nearest first (knots are at least 4 m apart, so a handful at most).
	TArray<TPair<double, int32>, TInlineAllocator<16>> Near;
	double AnyD2 = TNumericLimits<double>::Max();
	int32 Any = INDEX_NONE;
	for (int32 i = 0; i < Knots.Num(); ++i)
	{
		const double D2 = FVector::DistSquared(AntPos, Knots[i].Center);
		if (D2 < AnyD2)
		{
			AnyD2 = D2;
			Any = i;
		}
		if (D2 <= Range * Range) Near.Emplace(FMath::Sqrt(D2), i);
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	for (const TPair<double, int32>& N : Near)
	{
		const TCHAR* Why = NotInView(*Tree, Knots[N.Value], *PC, CamPos, CamFwd, ViewX, ViewY, FacingMin);
		if (!Why)
		{
			R.Knot = N.Value;
			R.DistCm = N.Key;
			return R;
		}
		if (R.Nearest == INDEX_NONE)
		{
			R.Nearest = N.Value;
			R.NearestCm = N.Key;
			R.Why = Why;
		}
	}
	if (Near.Num() == 0)
	{
		R.Nearest = Any;
		R.NearestCm = FMath::Sqrt(AnyD2);
		R.Why = FString::Printf(TEXT("no knot within %.0f m"), Range / 100.0);
	}
	return R;
}

FString LeafKnotSight::Describe(const FResult& R)
{
	if (R.Knot != INDEX_NONE) return FString::Printf(TEXT("knot %d, %.1f m"), R.Knot, R.DistCm / 100.0);
	if (R.Nearest == INDEX_NONE) return FString::Printf(TEXT("no knot in view (%s)"), *R.Why);
	if (R.Why.StartsWith(TEXT("no knot within")))
		return FString::Printf(TEXT("no knot in view (%s; the nearest, knot %d, %.1f m)"), *R.Why, R.Nearest, R.NearestCm / 100.0);
	return FString::Printf(TEXT("no knot in view (knot %d %s, %.1f m)"), R.Nearest, *R.Why, R.NearestCm / 100.0);
}
