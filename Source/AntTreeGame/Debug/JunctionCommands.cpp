// Leaf.JunctionTest / Leaf.JunctionSweep: scripted walks onto and off limbs where they leave the trunk, holding one stick
// direction, measuring how far the ant's movement on screen strays from the stick's direction (P8, playtest: "controls feel
// terrible at trunk-to-branch transitions"). Findings: docs/reviews/junction-controls.md.
#include "Debug/LeafDebug.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "Game/LeaflinePlayerController.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

namespace
{
	/** The approaches. Onto a limb from the trunk: from below, from 45 degrees below-side, from the side, from above. Off a
	 *  limb onto the trunk: along its top, or along its flank 60 degrees round from the top. Open bark (no junction), as
	 *  controls: the trunk on the side away from the limb (from below, from the side), and the limb walking toward its tip. */
	enum class EJCase : uint8 { Below, Oblique, Side, Above, Off, OffFlank, BarkBelow, BarkSide, LimbOut, Num };
	const TCHAR* GJCaseNames[] = { TEXT("below"), TEXT("oblique"), TEXT("side"), TEXT("above"), TEXT("off"), TEXT("offflank"),
		TEXT("barkbelow"), TEXT("barkside"), TEXT("limbout") };
	bool IsOnto(EJCase C) { return C <= EJCase::Above; }
	bool IsOffCase(EJCase C) { return C == EJCase::Off || C == EJCase::OffFlank; }
	bool IsOpenCase(EJCase C) { return C >= EJCase::BarkBelow; }
	/** Junction cases also count crossings onto the other branch; open cases count any branch change as a failure to stay. */

	bool ParseCase(const FString& S, EJCase& Out)
	{
		for (int32 k = 0; k < (int32)EJCase::Num; ++k)
		{
			if (S.Equals(GJCaseNames[k], ESearchCase::IgnoreCase))
			{
				Out = (EJCase)k;
				return true;
			}
		}
		return false;
	}

	FVector ProjectOnPlaneJ(const FVector& V, const FVector& N) { return V - N * FVector::DotProduct(V, N); }

	/** Closest point on a branch's axis polyline: the point, the tangent, the radius and the arc length there. */
	void ClosestOnBranch(const FTreeBranch& B, const FVector& P, FVector& OutPt, FVector& OutTan, float& OutR, float& OutDist)
	{
		double Best = TNumericLimits<double>::Max();
		OutPt = B.Samples.Num() ? B.Samples[0] : FVector::ZeroVector;
		OutTan = FVector::UpVector;
		OutR = B.SampleRadius.Num() ? B.SampleRadius[0] : 0.f;
		OutDist = 0.f;
		for (int32 i = 0; i + 1 < B.Samples.Num(); ++i)
		{
			const FVector A = B.Samples[i], AB = B.Samples[i + 1] - A;
			const double L2 = AB.SizeSquared();
			const double T = L2 > 1e-6 ? FMath::Clamp(FVector::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
			const FVector Q = A + AB * T;
			const double D2 = FVector::DistSquared(P, Q);
			if (D2 < Best)
			{
				Best = D2;
				OutPt = Q;
				OutTan = AB.GetSafeNormal();
				OutR = FMath::Lerp(B.SampleRadius[i], B.SampleRadius[i + 1], (float)T);
				OutDist = FMath::Lerp(B.SampleDist[i], B.SampleDist[i + 1], (float)T);
			}
		}
	}

	/** Axis point, tangent and radius at an arc length along a branch. */
	void AtDist(const FTreeBranch& B, float Dist, FVector& OutPt, FVector& OutTan, float& OutR)
	{
		const int32 N = B.Samples.Num();
		if (N < 2)
		{
			OutPt = N ? B.Samples[0] : FVector::ZeroVector;
			OutTan = FVector::UpVector;
			OutR = N ? B.SampleRadius[0] : 0.f;
			return;
		}
		int32 i = 0;
		while (i + 2 < N && B.SampleDist[i + 1] < Dist) ++i;
		const float Seg = FMath::Max(B.SampleDist[i + 1] - B.SampleDist[i], 1e-3f);
		const float T = FMath::Clamp((Dist - B.SampleDist[i]) / Seg, 0.f, 1.f);
		OutPt = FMath::Lerp(B.Samples[i], B.Samples[i + 1], (double)T);
		OutTan = (B.Samples[i + 1] - B.Samples[i]).GetSafeNormal();
		OutR = FMath::Lerp(B.SampleRadius[i], B.SampleRadius[i + 1], T);
	}

	struct FJunction
	{
		int32 Child = INDEX_NONE, Parent = INDEX_NONE;
		float ChildR = 0.f, ParentR = 0.f, PitchDeg = 0.f;
		FVector Base = FVector::ZeroVector;     // the child's axis where it leaves the parent's bark
		FVector ChildDir = FVector::ZeroVector; // the child's tangent there (outward)
		FVector PAxisPt = FVector::ZeroVector;  // the parent's axis point nearest Base
		FVector PDir = FVector::ZeroVector;     // the parent's tangent there (toward its tip)
		FVector Radial = FVector::ZeroVector;   // unit, from PAxisPt toward Base, square to PDir
		float PDist = 0.f;                      // the parent's arc length at PAxisPt
		float CDist = 0.f;                      // the child's arc length at Base
	};

	bool MakeJunction(const FTreeSkeleton& S, int32 b, FJunction& J)
	{
		if (!S.Branches.IsValidIndex(b)) return false;
		const FTreeBranch& C = S.Branches[b];
		if (!S.Branches.IsValidIndex(C.Parent) || C.Samples.Num() < 4) return false;
		const FTreeBranch& P = S.Branches[C.Parent];
		for (int32 i = 1; i + 1 < C.Samples.Num(); ++i)
		{
			FVector Pt, Tan;
			float R, D;
			ClosestOnBranch(P, C.Samples[i], Pt, Tan, R, D);
			if (FVector::Dist(C.Samples[i], Pt) <= R) continue;
			J.Child = b;
			J.Parent = C.Parent;
			J.ChildR = C.SampleRadius[i];
			J.ParentR = R;
			J.Base = C.Samples[i];
			J.ChildDir = (C.Samples[i + 1] - C.Samples[i - 1]).GetSafeNormal();
			J.PitchDeg = (float)FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(J.ChildDir.Z, -1.0, 1.0)));
			J.PAxisPt = Pt;
			J.PDir = Tan;
			J.Radial = ProjectOnPlaneJ(J.Base - Pt, Tan).GetSafeNormal();
			J.PDist = D;
			J.CDist = C.SampleDist[i];
			return !J.Radial.IsNearlyZero();
		}
		return false;
	}

	/** One scripted walk: where it starts, what the stick points at, which branch counts as arriving. */
	struct FJPlan
	{
		FVector Start = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		int32 StartBranch = INDEX_NONE;
		int32 GoalBranch = INDEX_NONE;
		float Dist = 0.f; // start to junction along the bark (approximate)
	};

	/** The start (projected onto the field) and the target for a case; false when the start is not on the expected bark or
	 *  the line to the target meets a third branch. */
	bool MakePlan(const ATreeActor* Tree, const FJunction& J, EJCase Case, FJPlan& Out, FString& Why)
	{
		const FTreeSkeleton& S = Tree->GetSkeleton();
		const FTreeField& Field = Tree->GetField();
		const FTreeBranch& P = S.Branches[J.Parent];
		const FTreeBranch& C = S.Branches[J.Child];
		// The child's footprint on the parent is about ChildR / cos wide along the parent; start outside it and outside the
		// fillet zone, with 150 cm of straight walking before the junction.
		const double Cos = FMath::Clamp(FMath::Abs(FVector::DotProduct(J.ChildDir, J.Radial)), 0.4, 1.0);
		const double Foot = J.ChildR / Cos;
		const double D = FMath::Max(Foot + 150.0, (double)C.FilletOuter + 60.0);
		Out.Dist = (float)D;
		auto OnParent = [&](double Axial, double AroundCm, bool bFar, FVector& OutPt, FVector& OutTarget)
		{
			FVector A, T;
			float R;
			AtDist(P, J.PDist + (float)Axial, A, T, R);
			FVector Rad = bFar ? -J.Radial : J.Radial;
			Rad = ProjectOnPlaneJ(Rad, T).GetSafeNormal();
			const double Ang = FMath::Clamp(AroundCm / FMath::Max(R, 1.f), -FMath::DegreesToRadians(100.0), FMath::DegreesToRadians(100.0));
			Rad = FQuat(T, Ang).RotateVector(Rad);
			OutPt = A + Rad * (R + 30.0);
			OutTarget = bFar ? J.PAxisPt - J.Radial * J.ParentR : J.Base;
		};
		auto OnChild = [&](double Along, double RoundDeg, FVector& OutPt)
		{
			FVector A, T;
			float R;
			AtDist(C, J.CDist + (float)Along, A, T, R);
			FVector UpR = ProjectOnPlaneJ(FVector::UpVector, T).GetSafeNormal();
			if (UpR.IsNearlyZero()) UpR = ProjectOnPlaneJ(FVector::ForwardVector, T).GetSafeNormal();
			UpR = FQuat(T, FMath::DegreesToRadians(RoundDeg)).RotateVector(UpR);
			OutPt = A + UpR * (R + 30.0);
		};
		const double ChildRoom = C.Length() - J.CDist;
		const double DOff = FMath::Min(FMath::Max(D, 250.0), ChildRoom * 0.5);
		switch (Case)
		{
		case EJCase::Below:     OnParent(-D, 0.0, false, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Child; break;
		case EJCase::Oblique:   OnParent(-D * 0.7071, D * 0.7071, false, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Child; break;
		case EJCase::Side:      OnParent(0.0, D, false, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Child; break;
		case EJCase::Above:     OnParent(D, 0.0, false, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Child; break;
		case EJCase::BarkBelow: OnParent(-D, 0.0, true, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Parent; break;
		case EJCase::BarkSide:  OnParent(0.0, D, true, Out.Start, Out.Target); Out.StartBranch = J.Parent; Out.GoalBranch = J.Parent; break;
		case EJCase::Off:
		case EJCase::OffFlank:
			OnChild(DOff, Case == EJCase::OffFlank ? 60.0 : 0.0, Out.Start);
			Out.Target = J.Base;
			Out.StartBranch = J.Child;
			Out.GoalBranch = J.Parent;
			Out.Dist = (float)DOff;
			break;
		case EJCase::LimbOut:
		{
			OnChild(DOff, 0.0, Out.Start);
			FVector A, T;
			float R;
			AtDist(C, J.CDist + (float)(DOff + 400.0), A, T, R);
			Out.Target = A;
			Out.StartBranch = J.Child;
			Out.GoalBranch = J.Child;
			Out.Dist = 0.f;
			break;
		}
		default: return false;
		}
		FVector N;
		if (!Field.Project(Out.Start, N, 1.5))
		{
			Why = TEXT("start does not project");
			return false;
		}
		int32 B = INDEX_NONE;
		Field.Distance(Out.Start, &B);
		if (B != Out.StartBranch)
		{
			Why = FString::Printf(TEXT("start is on branch %d, not %d"), B, Out.StartBranch);
			return false;
		}
		if (Out.Start.Z < Field.GroundZ + 400.0)
		{
			Why = TEXT("start too near the ground");
			return false;
		}
		// The straight line to the target must meet only the parent and the child. Open bark: the whole walk (to the target
		// and 700 cm on) stays on the start branch and 50 cm outside every junction zone on it (the junction steer's zones:
		// fillet zones of branches from 20 cm at the base), so no junction rule can act there.
		const FVector Dir = (Out.Target - Out.Start);
		const double Len = Dir.Size() + (IsOpenCase(Case) ? 700.0 : 0.0);
		const FVector U = Dir.GetSafeNormal();
		for (int32 k = 0; k <= 24; ++k)
		{
			FVector Q = Out.Start + U * (Len * k / 24.0), Qn;
			if (!Field.Project(Q, Qn, 1.5)) continue;
			int32 QB = INDEX_NONE;
			Field.Distance(Q, &QB);
			const bool bOk = IsOpenCase(Case) ? QB == Out.StartBranch : (QB == J.Parent || QB == J.Child);
			if (!bOk)
			{
				Why = FString::Printf(TEXT("the way meets branch %d"), QB);
				return false;
			}
			if (IsOpenCase(Case))
			{
				for (int32 b = 0; b < S.Branches.Num(); ++b)
				{
					const FTreeBranch& Z = S.Branches[b];
					if ((b != Out.StartBranch && Z.Parent != Out.StartBranch) || Z.Parent == INDEX_NONE || Z.FilletOuter <= 0.f) continue;
					if (Z.SampleRadius.Num() == 0 || Z.SampleRadius[0] < 20.f) continue;
					if (FVector::Dist(Q, Z.FilletCenter) < Z.FilletOuter + 50.0)
					{
						Why = FString::Printf(TEXT("the walk passes the junction zone of branch %d"), b);
						return false;
					}
				}
			}
		}
		return true;
	}

	/** Limbs leaving the trunk (and, with bAny, boughs leaving limbs) ordered by how near their radius is to Want. When no
	 *  limb leaving the trunk is within 25 % of Want, boughs leaving limbs are taken in too (this tree's thinnest trunk limb
	 *  with room to walk is about 54 cm). */
	TArray<int32> Candidates(const FTreeSkeleton& S, float Want, bool bAny)
	{
		auto Score = [&](bool bBoughs)
		{
			TArray<TPair<float, int32>> Scored;
			for (int32 b = 0; b < S.Branches.Num(); ++b)
			{
				const FTreeBranch& B = S.Branches[b];
				if (!S.Branches.IsValidIndex(B.Parent)) continue;
				const int32 PL = S.Branches[B.Parent].Level;
				const bool bLimb = B.Level == 1 && PL == 0;
				const bool bBough = bBoughs && B.Level == 2 && PL == 1;
				if (!bLimb && !bBough) continue;
				FJunction J;
				if (!MakeJunction(S, b, J)) continue;
				if (B.Length() - J.CDist < 600.f) continue;
				Scored.Add(TPair<float, int32>(FMath::Abs(J.ChildR - Want) / FMath::Max(Want, 1.f) + (bBough ? 0.05f : 0.f), b));
			}
			Scored.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			return Scored;
		};
		TArray<TPair<float, int32>> Scored = Score(bAny);
		if (!bAny && (Scored.Num() == 0 || Scored[0].Key > 0.25f)) Scored = Score(true);
		TArray<int32> Out;
		for (const auto& P : Scored) Out.Add(P.Value);
		return Out;
	}

	struct FJSpec
	{
		float Radius = 60.f;
		EJCase Case = EJCase::Below;
		int32 Cam = 0;
		int32 AB = -1; // the variant (index into FJState::Variants): its fields on, the other variants' fields off; -1 none
		TArray<float> Shots; // HighResShot at these seconds after the press (else the command's shots=)
	};

	struct FJResult
	{
		FString Label;
		double Over45 = 0.0, Over90 = 0.0, WorstDur = 0.0, WorstMax = 0.0, WorstAt = 0.0, MeanOff = 0.0, CrossT = -1.0, OnGoal = 0.0;
		double Over45Behind = 0.0; // of Over45: while the bark under the ant faced away from the camera (seen through the wood)
		double PressOff = 0.0;     // the largest angle off in the first 0.3 s: the reading at the press itself
		int32 Episodes = 0;
		bool bOpen = false;
		int32 AB = -1;
		double SteerMax = 0.0; // the junction steer's largest zone weight in the run
	};

	struct FJState
	{
		FTSTicker::FDelegateHandle Handle;
		TWeakObjectPtr<UWorld> World;
		TArray<FJSpec> Queue;
		int32 Index = -1;
		bool bAny = false;
		bool bQuit = false;
		bool bShotEpisodes = false; // a HighResShot 0.2 s into the first episode over 45 degrees
		bool bTrace = false;        // a line every 0.1 s during each run
		bool bPlace = false;        // set up the walk (ant and camera) and stop before pressing: the player holds the stick
		double TraceAt = 0.0;
		// Variants (ab= or variants=): every field named in any variant, and each variant's name and fields set True.
		TArray<FName> VariantFields;
		TArray<FString> VariantNames;
		TArray<TArray<FName>> Variants;
		// The variant switches as they were when the queue started; put back when it stops (done, stopped or replaced),
		// so a sweep that ends on a variant does not leave its switch on for the rest of the session.
		TArray<TPair<FName, bool>> SavedFields;
		float SecondsOverride = 0.f;
		TArray<float> ShotTimes;
		// The run in progress.
		int32 Phase = 0;
		double PhaseAt = 0.0;
		FJSpec Spec;
		FJunction J;
		FJPlan Plan;
		int32 Pick = 0;
		FVector2D Stick = FVector2D::ZeroVector;
		double Press = 0.0, Last = 0.0, Duration = 4.0;
		int32 NextShot = 0;
		bool bEpShotTaken = false;
		FVector LastPos = FVector::ZeroVector, LastCamUp = FVector::UpVector, LastCamFwd = FVector::ForwardVector;
		// Measures.
		double Over45 = 0.0, Over90 = 0.0, OffSum = 0.0, OffTime = 0.0, CrossT = -1.0, OnGoal = 0.0, Path = 0.0, Over45Behind = 0.0, PressOff = 0.0;
		double EpBehind = 0.0; // seconds of the current stretch with the bark facing away from the camera
		double HeldMax = 0.0, FreshMax = 0.0, DriftMax = 0.0, SteerMax = 0.0;
		int32 Episodes = 0;
		bool bInEp = false;
		double EpStart = 0.0, EpMax = 0.0, EpHeld = 0.0, EpFresh = 0.0, EpDrift = 0.0, EpCam = 0.0;
		int32 EpBranch = INDEX_NONE;
		float EpDistJ = 0.f;
		double WorstDur = 0.0, WorstMax = 0.0, WorstAt = 0.0;
		TArray<int32> Visited;
		TArray<FJResult> Results;
	};
	FJState GJ;

	FVector2D ScreenDirOf(APlayerController* PC, const FVector& P, const FVector& Dir)
	{
		FVector2D S0, S1;
		if (Dir.IsNearlyZero() || !PC->ProjectWorldLocationToScreen(P, S0) || !PC->ProjectWorldLocationToScreen(P + Dir.GetSafeNormal() * 20.0, S1)) return FVector2D::ZeroVector;
		return (S1 - S0).GetSafeNormal();
	}

	double Angle2D(const FVector2D& A, const FVector2D& B)
	{
		if (A.IsNearlyZero() || B.IsNearlyZero()) return -1.0;
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(A, B), -1.0, 1.0)));
	}

	double Angle3D(const FVector& A, const FVector& B)
	{
		if (A.IsNearlyZero() || B.IsNearlyZero()) return -1.0;
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0, 1.0)));
	}

	FString SpecLabel(const FJSpec& S)
	{
		return FString::Printf(TEXT("r%.0f %s cam%d%s"), S.Radius, GJCaseNames[(int32)S.Case], S.Cam,
			GJ.VariantNames.IsValidIndex(S.AB) ? *FString::Printf(TEXT(" [%s]"), *GJ.VariantNames[S.AB]) : TEXT(""));
	}

	void SetABField(UAntMovementComponent* M, FName Field, bool bValue)
	{
		if (!M || Field.IsNone()) return;
		if (FBoolProperty* P = FindFProperty<FBoolProperty>(FAntMoveTuning::StaticStruct(), Field)) P->SetPropertyValue_InContainer(&M->Tuning, bValue);
		else UE_LOG(LogLeafline, Warning, TEXT("Junction: the move tuning has no bool %s"), *Field.ToString());
	}

	UAntMovementComponent* PlayerMovement(UWorld* World)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
		return Ant ? Ant->GetAntMovement() : nullptr;
	}

	void StopJ(const TCHAR* Why)
	{
		LeafDebug::AutoMove = LeafDebug::AutoStrafe = 0.f;
		if (GJ.Handle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GJ.Handle);
		GJ.Handle.Reset();
		if (GJ.SavedFields.Num() > 0)
		{
			UAntMovementComponent* M = PlayerMovement(GJ.World.Get());
			FString Restored;
			for (const TPair<FName, bool>& F : GJ.SavedFields)
			{
				if (FBoolProperty* P = M ? FindFProperty<FBoolProperty>(FAntMoveTuning::StaticStruct(), F.Key) : nullptr)
				{
					P->SetPropertyValue_InContainer(&M->Tuning, F.Value);
					Restored += FString::Printf(TEXT(" %s=%s"), *F.Key.ToString(), F.Value ? TEXT("True") : TEXT("False"));
				}
			}
			GJ.SavedFields.Reset();
			if (!Restored.IsEmpty()) UE_LOG(LogLeafline, Log, TEXT("Junction: switches put back:%s"), *Restored);
		}
		UE_LOG(LogLeafline, Log, TEXT("Junction: stopped (%s)"), Why);
	}

	void EndEpisode(double Now)
	{
		if (!GJ.bInEp) return;
		GJ.bInEp = false;
		const double Dur = Now - GJ.EpStart;
		++GJ.Episodes;
		if (Dur > GJ.WorstDur || (FMath::IsNearlyEqual(Dur, GJ.WorstDur) && GJ.EpMax > GJ.WorstMax))
		{
			GJ.WorstDur = Dur;
			GJ.WorstMax = GJ.EpMax;
			GJ.WorstAt = GJ.EpStart - GJ.Press;
		}
		if (Dur >= 0.05)
		{
			UE_LOG(LogLeafline, Log, TEXT("Junction episode %s: %.0f deg max for %.2f s from %.2f s, branch %d, %.0f cm from the junction; held dir %.0f deg off on screen, a fresh press %.0f, held vs fresh %.0f deg on the bark; camera turning %.0f deg/s; %.2f s of it seen through the wood"),
				*SpecLabel(GJ.Spec), GJ.EpMax, Dur, GJ.EpStart - GJ.Press, GJ.EpBranch, GJ.EpDistJ, GJ.EpHeld, GJ.EpFresh, GJ.EpDrift, GJ.EpCam, GJ.EpBehind);
		}
	}

	void FinishRun(double Now, UAntMovementComponent* M)
	{
		EndEpisode(Now);
		LeafDebug::AutoMove = LeafDebug::AutoStrafe = 0.f;
		FJResult R;
		R.Label = SpecLabel(GJ.Spec);
		R.Over45 = GJ.Over45;
		R.Over90 = GJ.Over90;
		R.Over45Behind = GJ.Over45Behind;
		R.PressOff = GJ.PressOff;
		R.WorstDur = GJ.WorstDur;
		R.WorstMax = GJ.WorstMax;
		R.WorstAt = GJ.WorstAt;
		R.MeanOff = GJ.OffTime > 0.0 ? GJ.OffSum / GJ.OffTime : 0.0;
		R.CrossT = GJ.CrossT;
		R.OnGoal = GJ.OnGoal;
		R.Episodes = GJ.Episodes;
		R.bOpen = IsOpenCase(GJ.Spec.Case);
		R.AB = GJ.Spec.AB;
		R.SteerMax = GJ.SteerMax;
		GJ.Results.Add(R);
		FString Visited;
		for (int32 V : GJ.Visited) Visited += FString::Printf(TEXT("%s%d"), Visited.IsEmpty() ? TEXT("") : TEXT(">"), V);
		const bool bJunction = !IsOpenCase(GJ.Spec.Case);
		UE_LOG(LogLeafline, Log, TEXT("Junction result %s: over 45 deg %.2f s in %d episodes (worst %.0f deg for %.2f s at %.2f s), over 90 deg %.2f s, mean off %.0f deg (seen through the wood %.2f s of the over 45, press %.0f deg off); %s %.2f s, %.0f cm on it; held dir off up to %.0f deg, fresh press up to %.0f, held vs fresh up to %.0f; path %.0f cm, branches %s; junction steer weight up to %.2f; stick (%.2f, %.2f); repro: Leaf.JunctionTest %.0f %s %d"),
			*R.Label, R.Over45, R.Episodes, R.WorstMax, R.WorstDur, R.WorstAt, R.Over90, R.MeanOff, R.Over45Behind, R.PressOff,
			bJunction ? TEXT("crossed at") : TEXT("stayed, from"), bJunction ? R.CrossT : 0.0, R.OnGoal, GJ.HeldMax, GJ.FreshMax, GJ.DriftMax, GJ.Path, *Visited, GJ.SteerMax,
			GJ.Stick.X, GJ.Stick.Y, GJ.Spec.Radius, GJ.Spec.Case == EJCase::Num ? TEXT("") : GJCaseNames[(int32)GJ.Spec.Case], GJ.Spec.Cam);
	}

	void LogSummary()
	{
		if (GJ.Results.Num() == 0) return;
		TArray<FJResult> Sorted = GJ.Results;
		Sorted.Sort([](const FJResult& A, const FJResult& B) { return A.Over45 != B.Over45 ? A.Over45 > B.Over45 : A.WorstMax > B.WorstMax; });
		UE_LOG(LogLeafline, Log, TEXT("Junction summary: %d runs, worst first"), Sorted.Num());
		for (int32 i = 0; i < Sorted.Num(); ++i)
		{
			const FJResult& R = Sorted[i];
			UE_LOG(LogLeafline, Log, TEXT("Junction rank %d: %s over45 %.2f s (%d ep, worst %.0f deg %.2f s at %.2f s) over90 %.2f s mean %.0f deg cross %.2f s on %.0f cm; through wood %.2f s, press %.0f deg"),
				i + 1, *R.Label, R.Over45, R.Episodes, R.WorstMax, R.WorstDur, R.WorstAt, R.Over90, R.MeanOff, R.CrossT, R.OnGoal, R.Over45Behind, R.PressOff);
		}
		// Totals per class and A/B value.
		for (int32 AB = -1; AB < GJ.Variants.Num(); ++AB)
		{
			for (int32 Open = 0; Open <= 1; ++Open)
			{
				double T45 = 0.0, T90 = 0.0, Mean = 0.0, TBehind = 0.0;
				int32 PressBad = 0;
				int32 N = 0, Bad = 0, Steered = 0;
				for (const FJResult& R : GJ.Results)
				{
					if (R.AB != AB || R.bOpen != (Open == 1)) continue;
					++N;
					T45 += R.Over45;
					T90 += R.Over90;
					Mean += R.MeanOff;
					Bad += R.Over45 > 0.25 ? 1 : 0;
					Steered += R.SteerMax > 0.0 ? 1 : 0;
					TBehind += R.Over45Behind;
					PressBad += R.PressOff > 45.0 ? 1 : 0;
				}
				if (N == 0) continue;
				UE_LOG(LogLeafline, Log, TEXT("Junction totals%s %s: %d runs, over 45 deg %.2f s (%.2f s a run), over 90 deg %.2f s, %d runs with more than 0.25 s over 45, mean off %.1f deg, junction steer engaged in %d; %.2f s of the over 45 seen through the wood, %d runs off by over 45 deg at the press"),
					AB < 0 ? TEXT("") : *FString::Printf(TEXT(" [%s]"), *GJ.VariantNames[AB]), Open ? TEXT("open bark") : TEXT("junctions"), N, T45, T45 / N, T90, Bad, Mean / N, Steered, TBehind, PressBad);
			}
		}
	}

	bool JTick(float)
	{
		UWorld* World = GJ.World.Get();
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
		UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		if (!World || !PC || !M || !Cam || !Tree)
		{
			StopJ(TEXT("no world, ant, camera or tree"));
			return false;
		}
		const double Now = World->GetTimeSeconds();
		if (GJ.Phase == 0)
		{
			// Next run: find its junction and start, put the ant there, snap the camera.
			++GJ.Index;
			if (!GJ.Queue.IsValidIndex(GJ.Index))
			{
				LogSummary();
				StopJ(TEXT("done"));
				if (GJ.bQuit) PC->ConsoleCommand(TEXT("Leaf.QuitAfter 2"));
				return false;
			}
			GJ.Spec = GJ.Queue[GJ.Index];
			const FTreeSkeleton& S = Tree->GetSkeleton();
			const TArray<int32> Cands = Candidates(S, GJ.Spec.Radius, GJ.bAny);
			bool bFound = false;
			FString Why;
			for (int32 k = 0; k < Cands.Num() && k < 40 && !bFound; ++k)
			{
				FJunction J;
				FJPlan Plan;
				if (!MakeJunction(S, Cands[k], J)) continue;
				FString W;
				if (MakePlan(Tree, J, GJ.Spec.Case, Plan, W))
				{
					GJ.J = J;
					GJ.Plan = Plan;
					GJ.Pick = k;
					bFound = true;
				}
				else Why += FString::Printf(TEXT(" [branch %d: %s]"), Cands[k], *W);
			}
			if (!bFound)
			{
				UE_LOG(LogLeafline, Log, TEXT("Junction skip %s: no usable junction%s"), *SpecLabel(GJ.Spec), *Why);
				return true; // Phase stays 0: next run
			}
			if (GJ.Variants.IsValidIndex(GJ.Spec.AB))
			{
				for (const FName& F : GJ.VariantFields) SetABField(M, F, false);
				for (const FName& F : GJ.Variants[GJ.Spec.AB]) SetABField(M, F, true);
			}
			LeafDebug::AutoMove = LeafDebug::AutoStrafe = 0.f;
			const FVector Facing = (GJ.Plan.Target - GJ.Plan.Start).GetSafeNormal();
			M->TeleportTo(GJ.Plan.Start, Facing);
			Cam->SetTarget(Ant, false);
			const FTreeBranch& C = S.Branches[GJ.J.Child];
			FString ABText;
			for (const FName& F : GJ.VariantFields)
			{
				const FBoolProperty* BP = FindFProperty<FBoolProperty>(FAntMoveTuning::StaticStruct(), F);
				ABText += FString::Printf(TEXT(", %s %s"), *F.ToString(), BP && BP->GetPropertyValue_InContainer(&M->Tuning) ? TEXT("on") : TEXT("off"));
			}
			UE_LOG(LogLeafline, Log, TEXT("Junction setup %s: limb %d (level %d, r %.0f cm, pitch %.0f deg, fillet out %.0f cm) on branch %d (r %.0f cm), candidate %d; start %.0f cm from the junction at %s; exact %s%s"),
				*SpecLabel(GJ.Spec), GJ.J.Child, C.Level, GJ.J.ChildR, GJ.J.PitchDeg, C.FilletOuter, GJ.J.Parent, GJ.J.ParentR, GJ.Pick, GJ.Plan.Dist,
				*GJ.Plan.Start.ToCompactString(), M->Tuning.bExactScreenDir ? TEXT("on") : TEXT("off"), *ABText);
			GJ.Phase = 1;
			GJ.PhaseAt = Now;
			return true;
		}
		auto AimCamera = [&]()
		{
			const FVector N = M->GetSurfaceNormal();
			const FVector Dir = ProjectOnPlaneJ(GJ.Plan.Target - M->GetSurfacePosition(), N).GetSafeNormal();
			if (Dir.IsNearlyZero()) return;
			const FVector Look = FQuat(N, FMath::DegreesToRadians(90.0 * GJ.Spec.Cam)).RotateVector(Dir);
			Cam->DebugAimDirection(Look, Cam->Tuning.DefaultPitch);
		};
		if (GJ.Phase == 1 && Now - GJ.PhaseAt >= 0.25)
		{
			AimCamera();
			GJ.Phase = 2;
		}
		else if (GJ.Phase == 2 && Now - GJ.PhaseAt >= 3.0)
		{
			// The camera's up has turned to the bark by now (45 deg/s at most): aim again, then let the follow settle.
			AimCamera();
			GJ.Phase = 3;
		}
		else if (GJ.Phase == 3 && Now - GJ.PhaseAt >= 3.6 && GJ.bPlace)
		{
			UE_LOG(LogLeafline, Log, TEXT("Junction placed %s: the ant is %.0f cm from the junction of limb %d (r %.0f cm); hold the stick toward it yourself"),
				*SpecLabel(GJ.Spec), GJ.Plan.Dist, GJ.J.Child, GJ.J.ChildR);
			StopJ(TEXT("placed"));
			return false;
		}
		else if (GJ.Phase == 3 && Now - GJ.PhaseAt >= 3.6)
		{
			// Press: the stick the way the bark toward the junction shows on screen at the ant (aiming at the limb's spot on
			// screen missed it: over a curved trunk the straight bark line from there runs elsewhere).
			const FVector P = M->GetSurfacePosition();
			FVector2D D = ScreenDirOf(PC, P, ProjectOnPlaneJ(GJ.Plan.Target - P, M->GetSurfaceNormal()));
			if (D.IsNearlyZero()) D = ScreenDirOf(PC, P, GJ.Plan.Target - P);
			if (D.IsNearlyZero()) D = FVector2D(0.0, -1.0);
			GJ.Stick = FVector2D(D.X, -D.Y);
			LeafDebug::AutoStrafe = (float)GJ.Stick.X;
			LeafDebug::AutoMove = (float)GJ.Stick.Y;
			GJ.Press = GJ.Last = Now;
			GJ.Duration = GJ.SecondsOverride > 0.f ? GJ.SecondsOverride : GJ.Plan.Dist / FMath::Max(M->Tuning.WalkSpeed, 1.f) + 2.5;
			GJ.NextShot = 0;
			GJ.bEpShotTaken = false;
			GJ.LastPos = P;
			GJ.LastCamUp = Cam->GetViewUp();
			GJ.LastCamFwd = Cam->GetViewForward();
			GJ.Over45 = GJ.Over90 = GJ.OffSum = GJ.OffTime = GJ.OnGoal = GJ.Path = GJ.Over45Behind = GJ.PressOff = 0.0;
			GJ.HeldMax = GJ.FreshMax = GJ.DriftMax = GJ.SteerMax = 0.0;
			GJ.CrossT = -1.0;
			GJ.Episodes = 0;
			GJ.bInEp = false;
			GJ.WorstDur = GJ.WorstMax = GJ.WorstAt = 0.0;
			GJ.Visited.Reset();
			GJ.Visited.Add(M->GetCurrentBranch());
			GJ.TraceAt = 0.0;
			{
				// The view as it really is (on thin wood the aim can't always turn the camera as asked).
				const FVector N0 = M->GetSurfaceNormal();
				const FVector Way = ProjectOnPlaneJ(GJ.Plan.Target - P, N0).GetSafeNormal();
				const FVector Look = ProjectOnPlaneJ(Cam->GetViewForward(), N0).GetSafeNormal();
				const double Az = (Way.IsNearlyZero() || Look.IsNearlyZero()) ? 0.0 : FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Way, Look), N0), FVector::DotProduct(Way, Look)));
				const FVector ToCam = (Cam->GetActorLocation() - P).GetSafeNormal();
				const double Elev = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(ToCam, N0), -1.0, 1.0)));
				UE_LOG(LogLeafline, Log, TEXT("Junction press %s: stick (%.2f, %.2f), %.1f s; camera looks %.0f deg round from the way, %.0f deg above the bark (%s), branch r %.0f cm"),
					*SpecLabel(GJ.Spec), GJ.Stick.X, GJ.Stick.Y, GJ.Duration, Az, Elev, Elev > 0.0 ? TEXT("bark faces it") : TEXT("seen through the wood"),
					M->GetCurrentBranch() == GJ.J.Parent ? GJ.J.ParentR : GJ.J.ChildR);
			}
			GJ.Phase = 4;
		}
		else if (GJ.Phase == 4)
		{
			const double Dt = Now - GJ.Last;
			if (Dt <= 0.0) return true;
			GJ.Last = Now;
			const double T = Now - GJ.Press;
			const FVector P = M->GetSurfacePosition();
			const FVector V = M->GetVelocity();
			const int32 Branch = M->GetCurrentBranch();
			if (GJ.Visited.Num() == 0 || GJ.Visited.Last() != Branch) GJ.Visited.Add(Branch);
			GJ.Path += FVector::Dist(P, GJ.LastPos);
			if (GJ.CrossT < 0.0 && Branch == GJ.Plan.GoalBranch && Branch != GJ.Plan.StartBranch) GJ.CrossT = T;
			if (Branch == GJ.Plan.GoalBranch && (GJ.CrossT >= 0.0 || IsOpenCase(GJ.Spec.Case))) GJ.OnGoal += FVector::Dist(P, GJ.LastPos);
			GJ.LastPos = P;
			const FVector CamUp = Cam->GetViewUp(), CamFwd = Cam->GetViewForward();
			const double CamRate = FMath::Max(Angle3D(CamUp, GJ.LastCamUp), Angle3D(CamFwd, GJ.LastCamFwd)) / Dt;
			GJ.LastCamUp = CamUp;
			GJ.LastCamFwd = CamFwd;
			GJ.SteerMax = FMath::Max(GJ.SteerMax, (double)M->GetJunctionWeightDebug());
			const FVector2D StickScreen = FVector2D(GJ.Stick.X, -GJ.Stick.Y).GetSafeNormal();
			if (V.Size() > 30.0 && M->GetState() == EAntState::Walking)
			{
				const double Off = Angle2D(StickScreen, ScreenDirOf(PC, P, V));
				const bool bBehind = FVector::DotProduct(M->GetSurfaceNormal(), Cam->GetActorLocation() - P) < 0.0;
				if (T <= 0.3) GJ.PressOff = FMath::Max(GJ.PressOff, Off);
				FVector Held, Fresh;
				M->GetWishDebug(Held, Fresh);
				const double HeldOff = Angle2D(StickScreen, ScreenDirOf(PC, P, Held));
				const double FreshOff = Angle2D(StickScreen, ScreenDirOf(PC, P, Fresh));
				const double Drift = Angle3D(Held, Fresh);
				GJ.HeldMax = FMath::Max(GJ.HeldMax, HeldOff);
				if (GJ.bTrace && T >= GJ.TraceAt)
				{
					GJ.TraceAt = T + 0.1;
					const FVector2D MS = ScreenDirOf(PC, P, V);
					UE_LOG(LogLeafline, Log, TEXT("Junction trace %.2f s: branch %d, %.0f cm from the junction, move %.0f deg off (screen %.2f %.2f), held %.0f, fresh %.0f, held vs fresh %.0f; normal %s, cam up %s, cam turning %.0f deg/s, speed %.0f"),
						T, Branch, FVector::Dist(P, GJ.J.Base), Off, MS.X, MS.Y, HeldOff, FreshOff, Drift, *M->GetSurfaceNormal().ToCompactString(), *CamUp.ToCompactString(), CamRate, V.Size());
				}
				GJ.FreshMax = FMath::Max(GJ.FreshMax, FreshOff);
				GJ.DriftMax = FMath::Max(GJ.DriftMax, Drift);
				if (Off >= 0.0)
				{
					GJ.OffSum += Off * Dt;
					GJ.OffTime += Dt;
					if (Off > 90.0) GJ.Over90 += Dt;
					if (Off > 45.0)
					{
						GJ.Over45 += Dt;
						if (bBehind) { GJ.Over45Behind += Dt; GJ.EpBehind += Dt; }
						if (!GJ.bInEp)
						{
							GJ.bInEp = true;
							GJ.EpStart = Now - Dt;
							GJ.EpMax = GJ.EpHeld = GJ.EpFresh = GJ.EpDrift = GJ.EpCam = GJ.EpBehind = 0.0;
						}
						if (Off > GJ.EpMax)
						{
							GJ.EpMax = Off;
							GJ.EpBranch = Branch;
							GJ.EpDistJ = (float)FVector::Dist(P, GJ.J.Base);
						}
						GJ.EpHeld = FMath::Max(GJ.EpHeld, HeldOff);
						GJ.EpFresh = FMath::Max(GJ.EpFresh, FreshOff);
						GJ.EpDrift = FMath::Max(GJ.EpDrift, Drift);
						GJ.EpCam = FMath::Max(GJ.EpCam, CamRate);
						if (GJ.bShotEpisodes && !GJ.bEpShotTaken && Now - GJ.EpStart >= 0.2)
						{
							GJ.bEpShotTaken = true;
							PC->ConsoleCommand(TEXT("HighResShot 1"));
							UE_LOG(LogLeafline, Log, TEXT("Junction shot %s: episode at %.2f s (%.0f deg off)"), *SpecLabel(GJ.Spec), T, Off);
						}
					}
					else EndEpisode(Now);
				}
			}
			const TArray<float>& Shots = GJ.Spec.Shots.Num() ? GJ.Spec.Shots : GJ.ShotTimes;
			if (Shots.IsValidIndex(GJ.NextShot) && T >= Shots[GJ.NextShot])
			{
				PC->ConsoleCommand(TEXT("HighResShot 1"));
				UE_LOG(LogLeafline, Log, TEXT("Junction shot %s: %d at %.2f s, branch %d, %.0f cm from the junction"), *SpecLabel(GJ.Spec), GJ.NextShot + 1, T, Branch, FVector::Dist(P, GJ.J.Base));
				++GJ.NextShot;
			}
			if (T >= GJ.Duration)
			{
				FinishRun(Now, M);
				GJ.Phase = 5;
				GJ.PhaseAt = Now;
			}
		}
		else if (GJ.Phase == 5 && Now - GJ.PhaseAt >= 0.5)
		{
			GJ.Phase = 0;
		}
		return true;
	}

	void StartJ(UWorld* World, const TArray<FJSpec>& Queue)
	{
		if (GJ.Handle.IsValid()) StopJ(TEXT("restarted"));
		GJ.World = World;
		GJ.Queue = Queue;
		GJ.SavedFields.Reset();
		if (UAntMovementComponent* M = PlayerMovement(World))
		{
			for (const FName& F : GJ.VariantFields)
			{
				if (const FBoolProperty* P = FindFProperty<FBoolProperty>(FAntMoveTuning::StaticStruct(), F)) GJ.SavedFields.Add(TPair<FName, bool>(F, P->GetPropertyValue_InContainer(&M->Tuning)));
			}
		}
		GJ.Index = -1;
		GJ.Phase = 0;
		GJ.Results.Reset();
		UE_LOG(LogLeafline, Log, TEXT("Junction: %d runs queued"), Queue.Num());
		GJ.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&JTick), 0.f);
	}

	void ParseCommon(const FString& A, bool& bHandled)
	{
		bHandled = true;
		if (A.Equals(TEXT("any"), ESearchCase::IgnoreCase)) GJ.bAny = true;
		else if (A.Equals(TEXT("quit"), ESearchCase::IgnoreCase)) GJ.bQuit = true;
		else if (A.Equals(TEXT("epshots"), ESearchCase::IgnoreCase)) GJ.bShotEpisodes = true;
		else if (A.Equals(TEXT("trace"), ESearchCase::IgnoreCase)) GJ.bTrace = true;
		else if (A.Equals(TEXT("place"), ESearchCase::IgnoreCase)) GJ.bPlace = true;
		else if (A.StartsWith(TEXT("ab="), ESearchCase::IgnoreCase))
		{
			// ab=Field: the variants "off" (Field False) and "on" (Field True).
			GJ.VariantFields = { FName(*A.Mid(3)) };
			GJ.VariantNames = { TEXT("off"), TEXT("on") };
			GJ.Variants = { {}, { FName(*A.Mid(3)) } };
		}
		else if (A.StartsWith(TEXT("variants="), ESearchCase::IgnoreCase))
		{
			// variants=base/FieldA/FieldA+FieldB: each run once per variant, with its fields True and every other field named False.
			TArray<FString> Sets;
			A.Mid(9).ParseIntoArray(Sets, TEXT("/"));
			GJ.VariantFields.Reset();
			GJ.VariantNames.Reset();
			GJ.Variants.Reset();
			for (const FString& Set : Sets)
			{
				TArray<FString> Fields;
				if (!Set.Equals(TEXT("base"), ESearchCase::IgnoreCase)) Set.ParseIntoArray(Fields, TEXT("+"));
				TArray<FName> On;
				for (const FString& F : Fields)
				{
					On.Add(FName(*F));
					GJ.VariantFields.AddUnique(FName(*F));
				}
				GJ.VariantNames.Add(Set);
				GJ.Variants.Add(On);
			}
		}
		else if (A.StartsWith(TEXT("secs="), ESearchCase::IgnoreCase)) GJ.SecondsOverride = FCString::Atof(*A.Mid(5));
		else if (A.StartsWith(TEXT("shots="), ESearchCase::IgnoreCase))
		{
			TArray<FString> Parts;
			A.Mid(6).ParseIntoArray(Parts, TEXT("/"));
			for (const FString& P : Parts) GJ.ShotTimes.Add(FCString::Atof(*P));
		}
		else bHandled = false;
	}

	void ResetOptions()
	{
		GJ.bAny = GJ.bQuit = GJ.bShotEpisodes = GJ.bTrace = GJ.bPlace = false;
		GJ.VariantFields.Reset();
		GJ.VariantNames.Reset();
		GJ.Variants.Reset();
		GJ.SecondsOverride = 0.f;
		GJ.ShotTimes.Reset();
	}

	TArray<FJSpec> Expand(const TArray<float>& Radii, const TArray<EJCase>& Cases, const TArray<int32>& Cams)
	{
		TArray<FJSpec> Q;
		for (float R : Radii)
			for (EJCase C : Cases)
				for (int32 Cm : Cams)
				{
					FJSpec S;
					S.Radius = R;
					S.Case = C;
					S.Cam = Cm;
					if (GJ.Variants.Num() == 0) Q.Add(S);
					for (int32 V = 0; V < GJ.Variants.Num(); ++V)
					{
						S.AB = V;
						Q.Add(S);
					}
				}
		return Q;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdJunctionTest(
		TEXT("Leaf.JunctionTest"),
		TEXT("Leaf.JunctionTest <radius cm> <below|oblique|side|above|off|offflank|barkbelow|barkside|limbout> <cam 0-3|all> [secs=S] [shots=t1/t2] [epshots] [trace] [place] [ab=Field] [any]: one scripted walk onto or off the limb of about that radius (P8), holding the stick the way the bark toward the junction shows on screen; logs every stretch the movement on screen is over 45 deg off the stick."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 2)
			{
				if (Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase)) StopJ(TEXT("asked"));
				return;
			}
			ResetOptions();
			EJCase Case;
			if (!ParseCase(Args[1], Case))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.JunctionTest: unknown case %s"), *Args[1]);
				return;
			}
			TArray<int32> Cams;
			if (Args.Num() < 3 || Args[2].Equals(TEXT("all"), ESearchCase::IgnoreCase)) Cams = { 0, 1, 2, 3 };
			else Cams.Add(FMath::Clamp(FCString::Atoi(*Args[2]), 0, 3));
			for (int32 k = 3; k < Args.Num(); ++k)
			{
				bool bHandled;
				ParseCommon(Args[k], bHandled);
			}
			StartJ(World, Expand({ FCString::Atof(*Args[0]) }, { Case }, Cams));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdJunctionSweep(
		TEXT("Leaf.JunctionSweep"),
		TEXT("Leaf.JunctionSweep [r=30/60/120/200] [cases=all|onto|off|open|below/side/...] [cams=0/1/2/3] [ab=Field|variants=base/FieldA/FieldA+FieldB] [secs=S] [epshots] [any] [quit]: every combination of Leaf.JunctionTest, then a summary ranked worst first and totals for junctions and open bark per variant (ab=Field: each run with the field False, then True; variants=: once per variant, its fields True and the other named fields False)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World) return;
			if (Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
			{
				StopJ(TEXT("asked"));
				return;
			}
			ResetOptions();
			TArray<float> Radii = { 30.f, 60.f, 120.f, 200.f };
			TArray<EJCase> Cases;
			for (int32 k = 0; k < (int32)EJCase::Num; ++k) Cases.Add((EJCase)k);
			TArray<int32> Cams = { 0, 1, 2, 3 };
			for (const FString& A : Args)
			{
				bool bHandled;
				ParseCommon(A, bHandled);
				if (bHandled) continue;
				TArray<FString> Parts;
				if (A.StartsWith(TEXT("r="), ESearchCase::IgnoreCase))
				{
					A.Mid(2).ParseIntoArray(Parts, TEXT("/"));
					Radii.Reset();
					for (const FString& P : Parts) Radii.Add(FCString::Atof(*P));
				}
				else if (A.StartsWith(TEXT("cams="), ESearchCase::IgnoreCase))
				{
					A.Mid(5).ParseIntoArray(Parts, TEXT("/"));
					Cams.Reset();
					for (const FString& P : Parts) Cams.Add(FMath::Clamp(FCString::Atoi(*P), 0, 3));
				}
				else if (A.StartsWith(TEXT("cases="), ESearchCase::IgnoreCase))
				{
					const FString V = A.Mid(6);
					Cases.Reset();
					for (int32 k = 0; k < (int32)EJCase::Num; ++k)
					{
						const EJCase C = (EJCase)k;
						if ((V.Equals(TEXT("all"), ESearchCase::IgnoreCase)) || (V.Equals(TEXT("onto"), ESearchCase::IgnoreCase) && IsOnto(C)) ||
							(V.Equals(TEXT("off"), ESearchCase::IgnoreCase) && IsOffCase(C)) || (V.Equals(TEXT("open"), ESearchCase::IgnoreCase) && IsOpenCase(C)) ||
							(V.Equals(TEXT("junctions"), ESearchCase::IgnoreCase) && !IsOpenCase(C)))
						{
							Cases.Add(C);
						}
					}
					if (Cases.Num() == 0)
					{
						V.ParseIntoArray(Parts, TEXT("/"));
						for (const FString& P : Parts)
						{
							EJCase C;
							if (ParseCase(P, C)) Cases.Add(C);
						}
					}
				}
			}
			StartJ(World, Expand(Radii, Cases, Cams));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdJunctionList(
		TEXT("Leaf.JunctionList"),
		TEXT("Leaf.JunctionList [add] <radius:case:cam[:t1/t2...][:variant]> ... [ab=Field|variants=...] [secs=S] [any] [quit]: the listed Leaf.JunctionTest runs in turn, each with its own screenshot times (seconds after the press) and variant (a name from ab= (on/off) or variants=). With add, the runs join the end of the queue that is running (a sweep, say), with its options."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World) return;
			const bool bAdd = Args.Num() > 0 && Args[0].Equals(TEXT("add"), ESearchCase::IgnoreCase) && GJ.Handle.IsValid();
			if (!bAdd) ResetOptions();
			TArray<FString> Entries;
			for (int32 k = 0; k < Args.Num(); ++k)
			{
				if (k == 0 && Args[0].Equals(TEXT("add"), ESearchCase::IgnoreCase)) continue;
				bool bHandled = false;
				if (!bAdd) ParseCommon(Args[k], bHandled);
				if (!bHandled) Entries.Add(Args[k]);
			}
			TArray<FJSpec> Q;
			for (const FString& A : Entries)
			{
				TArray<FString> Parts;
				A.ParseIntoArray(Parts, TEXT(":"));
				FJSpec S;
				if (Parts.Num() < 3 || !ParseCase(Parts[1], S.Case))
				{
					UE_LOG(LogLeafline, Warning, TEXT("Leaf.JunctionList: cannot read %s (radius:case:cam[:t1/t2][:variant])"), *A);
					continue;
				}
				S.Radius = FCString::Atof(*Parts[0]);
				S.Cam = FMath::Clamp(FCString::Atoi(*Parts[2]), 0, 3);
				for (int32 k = 3; k < Parts.Num(); ++k)
				{
					const int32 V = GJ.VariantNames.IndexOfByPredicate([&](const FString& N) { return N.Equals(Parts[k], ESearchCase::IgnoreCase); });
					if (V != INDEX_NONE) S.AB = V;
					else
					{
						TArray<FString> Ts;
						Parts[k].ParseIntoArray(Ts, TEXT("/"));
						for (const FString& T : Ts) S.Shots.Add(FCString::Atof(*T));
					}
				}
				Q.Add(S);
			}
			if (bAdd)
			{
				GJ.Queue.Append(Q);
				UE_LOG(LogLeafline, Log, TEXT("Junction: %d runs added, %d in the queue"), Q.Num(), GJ.Queue.Num());
			}
			else StartJ(World, Q);
		}));
}
