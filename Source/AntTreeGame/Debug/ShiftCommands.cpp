// Console commands for shifting to any ant (FDayTuning::bShiftToReturning, Game Off P1): the scripted acceptance test,
// a scout walking home that the bird dives at, with and without the player shifting to it.
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Colony/LineSystem.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "World/BirdSystem.h"
#include "World/DayDirector.h"
#include "World/ExposureBands.h"
#include "World/WindSystem.h"

namespace
{
	enum class EShiftTestMode : uint8 { Shift, Grip, Stay };
	enum class EShiftTestStep : uint8 { Off, WaitDive, Dive, WalkHome };

	struct FShiftTest
	{
		TWeakObjectPtr<UWorld> World;
		EShiftTestMode Mode = EShiftTestMode::Shift;
		EShiftTestStep Step = EShiftTestStep::Off;
		int32 Worker = INDEX_NONE;
		/** Sim seconds from the start of the dive to the shift (the player's reaction). */
		float Delay = 0.4f;
		double StartSim = 0.0;
		double NextTry = 0.0;
		double RequestedAt = -1.0;
		double DiveSim = -1.0;
		int32 Tries = 0;
		/** exp<X>: the dive is asked for only where the scout's exposure is at least this (the exposed band starts at 0.6). */
		float MinExposure = 0.6f;
		/** at<S>: the dive is asked for S sim s into the scout's walk home, wherever it is (repeatable runs); <= 0: by exposure. */
		double AtSeconds = -1.0;
		double NextExposureLog = 0.0;
		bool bLastCarrying = false;
		float LastMass = 0.f;
		int32 BlownBefore = 0;
		int32 TakenBefore = 0;
		bool bQuit = false;
		FTSTicker::FDelegateHandle Handle;
	};
	FShiftTest Test;

	const TCHAR* ModeName(EShiftTestMode M)
	{
		return M == EShiftTestMode::Shift ? TEXT("shift") : M == EShiftTestMode::Grip ? TEXT("grip") : TEXT("stay");
	}

	void RunCommand(UWorld* World, const FString& Cmd)
	{
		if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr) PC->ConsoleCommand(Cmd);
	}

	/** Ends the test: one summary line, then the day ends (the waiting and the standing workers go home). */
	void Finish(UWorld* World, ADayDirector* D, const FString& Result)
	{
		UE_LOG(LogLeafline, Log, TEXT("ShiftTest %s: %s"), ModeName(Test.Mode), *Result);
		Test.Step = EShiftTestStep::Off;
		RunCommand(World, TEXT("Leaf.LineInfo")); // the line's scout piece: home, or lost (dropped as bait, knocked off)
		if (D) D->ForceHarvest();
		if (Test.bQuit && !GIsEditor) RunCommand(World, TEXT("Leaf.QuitAfter 8"));
	}

	bool ShiftTestTick(float)
	{
		UWorld* World = Test.World.Get();
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		ALineSystem* L = World ? ALineSystem::Get(World) : nullptr;
		ABirdSystem* Bird = World ? ABirdSystem::Get(World) : nullptr;
		const AWindSystem* Wind = World ? AWindSystem::Get(World) : nullptr;
		if (!D || !L || !Bird || !Wind || Test.Step == EShiftTestStep::Off)
		{
			Test.Step = EShiftTestStep::Off;
			Test.Handle.Reset();
			return false;
		}
		const double Sim = L->GetSimTime();
		AAntPawn* Scout = D->GetWorkerPawn(Test.Worker);
		const EWorkerState WS = D->GetWorkerState(Test.Worker);
		if (Scout && !Scout->IsVanishing())
		{
			Test.bLastCarrying = Scout->IsCarrying();
			Test.LastMass = Scout->GetCarriedMass();
		}
		if (Sim - Test.StartSim > 300.0)
		{
			Finish(World, D, FString::Printf(TEXT("FAILED: timed out at step %d after %.0f sim s (worker %d %s)"), (int32)Test.Step,
				Sim - Test.StartSim, Test.Worker, *UEnum::GetValueAsString(WS)));
			return false;
		}
		switch (Test.Step)
		{
		case EShiftTestStep::WaitDive:
			if (WS != EWorkerState::Returning || !Scout)
			{
				Finish(World, D, FString::Printf(TEXT("FAILED: worker %d is %s before the bird dived at it (%d tries)"), Test.Worker,
					*UEnum::GetValueAsString(WS), Test.Tries));
				return false;
			}
			if (Bird->IsDivingAt(Scout))
			{
				// A dive asked for at a sim time starts at that step; one the bird chose itself is seen a frame late at most.
				Test.DiveSim = Test.RequestedAt >= 0.0 && Test.RequestedAt <= Sim ? Test.RequestedAt : Sim;
				Test.Step = EShiftTestStep::Dive;
				const UAntMovementComponent* M = Scout->GetAntMovement();
				UE_LOG(LogLeafline, Log, TEXT("ShiftTest %s: the bird dives at worker %d (walking home, carrying %.1f, exposure %.2f) at sim %.2f; shift prompt %s"),
					ModeName(Test.Mode), Test.Worker, Scout->GetCarriedMass(), Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal()),
					Test.DiveSim, D->GetBirdPromptWorker() == Test.Worker ? TEXT("shown") : TEXT("not shown"));
				// The player's answer, at sim times so two runs act at the same step: the prompt's key, then the drop or the grip.
				if (Test.Mode != EShiftTestMode::Stay)
				{
					L->ScheduleAtSim(Test.DiveSim + Test.Delay, TEXT("Leaf.Cycle"));
					L->ScheduleAtSim(Test.DiveSim + Test.Delay + 0.15, Test.Mode == EShiftTestMode::Shift ? TEXT("Leaf.Drop") : TEXT("Leaf.Hold grip 4"));
				}
				break;
			}
			// The hand-off to the next worker comes first (the scout must be unattended; it comes 1.4 s after the send-home, so
			// the search starts 2 sim s after it, the same step of the scout's walk in every run), and another dive runs out.
			if (Bird->IsDiving() || Scout->IsPlayerControlled() || Sim < Test.StartSim + 2.0 || Sim < Test.NextTry || !Scout->IsCarrying()) break;
			{
				const UAntMovementComponent* M = Scout->GetAntMovement();
				const float E = M ? Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal()) : 0.f;
				if (Sim >= Test.NextExposureLog)
				{
					Test.NextExposureLog = Sim + 1.0;
					UE_LOG(LogLeafline, Log, TEXT("ShiftTest %s: worker %d at sim %.2f, exposure %.2f (dive from %.2f)"), ModeName(Test.Mode), Test.Worker, Sim, E, Test.MinExposure);
				}
				if (Test.AtSeconds <= 0.0 && M && LeafExposure::IsExposed(E) && E >= Test.MinExposure)
				{
					Test.RequestedAt = Sim + 0.05;
					L->ScheduleAtSim(Test.RequestedAt, TEXT("Leaf.BirdNow"));
					++Test.Tries;
					Test.NextTry = Sim + 0.5;
				}
			}
			break;
		case EShiftTestStep::Dive:
			if (Bird->IsDiving()) break;
			UE_LOG(LogLeafline, Log, TEXT("ShiftTest %s: the pass is over at sim %.2f: worker %d is %s, %s, under control %d"), ModeName(Test.Mode),
				Sim, Test.Worker, *UEnum::GetValueAsString(WS), Test.bLastCarrying ? *FString::Printf(TEXT("carrying %.1f"), Test.LastMass) : TEXT("empty"),
				Scout && Scout->IsPlayerControlled() ? 1 : 0);
			Bird->LogInfo();
			// Shifted: send it on home from where it stands, as Q (also empty: it was on its way home when taken over).
			if (Test.Mode != EShiftTestMode::Stay)
			{
				if (Test.Mode == EShiftTestMode::Grip) L->ScheduleAtSim(Sim + 0.5, TEXT("Leaf.Hold grip 0"));
				L->ScheduleAtSim(Sim + 1.0, TEXT("Leaf.SendHome"));
			}
			Test.Step = EShiftTestStep::WalkHome;
			break;
		case EShiftTestStep::WalkHome:
			if (WS != EWorkerState::Home) break;
			Finish(World, D, FString::Printf(TEXT("worker %d home %s; blown off today %d (+%d in the test), the bird knocked off %d (+%d in the test), %.0f sim s"),
				Test.Worker, Test.bLastCarrying ? *FString::Printf(TEXT("with its piece (%.1f)"), Test.LastMass) : TEXT("empty-handed"),
				D->GetStats().BlownOff, D->GetStats().BlownOff - Test.BlownBefore, Bird->GetPiecesTaken(), Bird->GetPiecesTaken() - Test.TakenBefore,
				Sim - Test.StartSim));
			return false;
		default:
			break;
		}
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdShiftTest(
		TEXT("Leaf.ShiftTest"),
		TEXT("Leaf.ShiftTest <shift|grip|stay> [size] [side] [seed] [delay] [exp<X>] [at<S>] [quit]: a scout lays a line (Leaf.TestLines 1) and walks home; from 2 sim s on (nobody controls it by then), once its exposure is at least X (default 0.6, the exposed band) the bird dives at it (Leaf.BirdNow); at<S>: the dive is asked for S sim s into its walk instead, wherever it is (repeatable runs). shift: delay sim s into the dive the cycle key (the shift prompt), then the drop, then Q after the pass; grip: the cycle key, then grip through the pass, then Q; stay: nothing. Logs the outcome once the scout is home, then ends the day (Leaf.Harvest). Needs a shift."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADayDirector* D = ADayDirector::Get(World);
			ALineSystem* L = World ? ALineSystem::Get(World) : nullptr;
			ABirdSystem* Bird = World ? ABirdSystem::Get(World) : nullptr;
			if (!D || !L || !Bird || D->GetPhase() != EDayPhase::Shift)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.ShiftTest: needs a running game in a shift"));
				return;
			}
			const FString ModeArg = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("shift"));
			Test.Mode = ModeArg == TEXT("grip") ? EShiftTestMode::Grip : ModeArg == TEXT("stay") ? EShiftTestMode::Stay : EShiftTestMode::Shift;
			const FString Size = Args.Num() > 1 ? Args[1] : FString(TEXT("0.6"));
			const FString Side = Args.Num() > 2 ? Args[2] : FString(TEXT("exposed"));
			const FString Seed = Args.Num() > 3 ? Args[3] : FString(TEXT("7"));
			Test.Delay = Args.Num() > 4 ? FMath::Max(FCString::Atof(*Args[4]), 0.05f) : 0.4f;
			Test.bQuit = Args.Contains(TEXT("quit"));
			Test.MinExposure = 0.6f;
			Test.AtSeconds = -1.0;
			for (const FString& A : Args)
			{
				// exp0.8, not the side "exposed".
				if (A.Len() > 3 && A.StartsWith(TEXT("exp")) && (FChar::IsDigit(A[3]) || A[3] == TEXT('.'))) Test.MinExposure = FCString::Atof(*A.Mid(3));
				if (A.Len() > 2 && A.StartsWith(TEXT("at")) && (FChar::IsDigit(A[2]) || A[2] == TEXT('.'))) Test.AtSeconds = FCString::Atod(*A.Mid(2));
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.ShiftTest %s: size %s, %s side, seed %s, shift %.2f s into the dive, dive from exposure %.2f, at %.2f s, bShiftToReturning %d"),
				ModeName(Test.Mode), *Size, *Side, *Seed, Test.Delay, Test.MinExposure, Test.AtSeconds, D->Tuning.bShiftToReturning ? 1 : 0);
			RunCommand(World, FString::Printf(TEXT("Leaf.TestLines 1 %s %s %s"), *Size, *Side, *Seed));
			Test.Worker = INDEX_NONE;
			for (int32 i = 0; i < D->NumWorkers(); ++i)
			{
				if (D->GetWorkerState(i) == EWorkerState::Returning && D->GetWorkerPawn(i) && D->GetWorkerPawn(i)->IsCarrying()) Test.Worker = i;
			}
			if (Test.Worker == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("ShiftTest %s: FAILED: no scout walking home with a piece after Leaf.TestLines"), ModeName(Test.Mode));
				return;
			}
			Test.World = World;
			Test.Step = EShiftTestStep::WaitDive;
			Test.StartSim = L->GetSimTime();
			Test.NextTry = Test.StartSim;
			Test.RequestedAt = -1.0;
			Test.DiveSim = -1.0;
			Test.Tries = 0;
			Test.NextExposureLog = Test.StartSim;
			if (Test.AtSeconds > 0.0)
			{
				// The scout walks on the fixed clock from the send-home, so this is the same step of its walk in every run.
				Test.RequestedAt = Test.StartSim + Test.AtSeconds;
				L->ScheduleAtSim(Test.RequestedAt, TEXT("Leaf.BirdNow"));
				Test.Tries = 1;
			}
			Test.BlownBefore = D->GetStats().BlownOff;
			Test.TakenBefore = Bird->GetPiecesTaken();
			if (!Test.Handle.IsValid()) Test.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&ShiftTestTick), 0.f);
			UE_LOG(LogLeafline, Log, TEXT("ShiftTest %s: worker %d walks home with %.1f; waiting until nobody controls it and it is on exposed bark"),
				ModeName(Test.Mode), Test.Worker, D->GetWorkerPawn(Test.Worker)->GetCarriedMass());
		}));
}
