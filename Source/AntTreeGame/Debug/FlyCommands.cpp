// Console commands for the flies (World/FlySystem.*, docs/briefs/gameoff-new-features.md N3). Leaf.Tune flies is in
// LeafDebugCommands.cpp.
#include "AntTreeGame.h"
#include "World/FlySystem.h"
#include "World/DayDirector.h"
#include "Colony/LineSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	AFlySystem* FliesOf(UWorld* World)
	{
		AFlySystem* F = World ? AFlySystem::Get(World) : nullptr;
		if (!F) UE_LOG(LogLeafline, Warning, TEXT("Fly commands need a running game"));
		return F;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdFliesNow(
		TEXT("Leaf.FliesNow"),
		TEXT("Leaf.FliesNow [trail] [here]: at the next sim step put a swarm on that trail (number; default the trail passing nearest the controlled ant), on its least exposed stretch; 'here' centres it on the route point nearest the controlled ant instead (tests; ignores exposure and the 8 m rule). Uses swarm slot 0 and ignores the schedule. 'Leaf.FliesNow ant [up cm]' puts a test swarm over the bark at the controlled ant instead (on no trail; screenshots)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AFlySystem* F = FliesOf(World);
			if (!F) return;
			int32 Line = 0;
			bool bHere = false;
			if (Args.Num() > 0 && Args[0].Equals(TEXT("ant"), ESearchCase::IgnoreCase))
			{
				F->RequestSwarmAtAnt(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f);
				return;
			}
			for (const FString& A : Args)
			{
				if (A.Equals(TEXT("here"), ESearchCase::IgnoreCase)) bHere = true;
				else if (A.IsNumeric()) Line = FCString::Atoi(*A);
			}
			F->RequestSwarmNow(Line, bHere);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFliesInfo(
		TEXT("Leaf.FliesInfo"),
		TEXT("Leaf.FliesInfo: log the flies' state: today's schedule, each swarm (trail, place, exposure), today's dropped pieces and scatters."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AFlySystem* F = FliesOf(World);
			if (!F) return;
			F->LogInfo();
			if (Args.Num() > 0 && Args[0].Equals(TEXT("trail"), ESearchCase::IgnoreCase)) F->LogTrailExposure(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0);
		}));

	// Leaf.FliesPromptTest: waits for the flies' shift prompt, logs the time to spare, and with 'shift' presses the cycle key
	// (as the player would) once it shows; then logs when the scout reaches the swarm's stretch and whether its piece got home.
	struct FPromptTest
	{
		TWeakObjectPtr<UWorld> World;
		bool bShift = false;
		int32 Worker = INDEX_NONE;
		TWeakObjectPtr<AAntPawn> Ant;
		double ShownAt = -1.0;
		double Started = 0.0;
		bool bReached = false;
		bool bPressed = false;
		FTSTicker::FDelegateHandle Handle;
	};
	FPromptTest GPromptTest;

	bool PromptTestTick(float)
	{
		UWorld* World = GPromptTest.World.Get();
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		AFlySystem* F = World ? AFlySystem::Get(World) : nullptr;
		ALineSystem* L = World ? ALineSystem::Get(World) : nullptr;
		if (!D || !F || !L || L->GetSimTime() - GPromptTest.Started > 240.0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest: ends%s"), GPromptTest.Worker == INDEX_NONE ? TEXT(" without a prompt") : TEXT(""));
			GPromptTest.Handle.Reset();
			return false;
		}
		if (GPromptTest.Worker == INDEX_NONE)
		{
			const int32 W = D->GetFliesPromptWorker();
			if (W == INDEX_NONE) return true;
			float Seconds = -1.f;
			F->GetPromptWorker(&Seconds);
			GPromptTest.Worker = W;
			GPromptTest.Ant = D->GetWorkerPawn(W);
			GPromptTest.ShownAt = L->GetSimTime();
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest: the prompt shows for worker %d, %.1f s from the swarm (estimate)"), W, Seconds);
			// A screenshot of the prompt line (the key is pressed a second later, as a player would).
			if (APlayerController* PC = World->GetFirstPlayerController()) PC->ConsoleCommand(TEXT("HighResShot 1920x1080"));
			return true;
		}
		if (GPromptTest.bShift && !GPromptTest.bPressed && L->GetSimTime() - GPromptTest.ShownAt >= 1.0)
		{
			GPromptTest.bPressed = true;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest: presses the cycle key %.1f s after the prompt (prompt now for worker %d)"),
				L->GetSimTime() - GPromptTest.ShownAt, D->GetFliesPromptWorker());
			D->CycleWorker();
		}
		const AAntPawn* A = GPromptTest.Ant.Get();
		if (!A || A->IsVanishing() || !A->GetAntMovement())
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest: worker %d is home (or gone) %.1f s after the prompt"), GPromptTest.Worker, L->GetSimTime() - GPromptTest.ShownAt);
			GPromptTest.Handle.Reset();
			return false;
		}
		if (!GPromptTest.bReached && F->DistToNearestStretch(A->GetAntMovement()->GetSurfacePosition()) < F->Tuning.PesterRadius)
		{
			GPromptTest.bReached = true;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest: worker %d reaches the swarm's stretch %.1f s after the prompt (%s, %s)"), GPromptTest.Worker,
				L->GetSimTime() - GPromptTest.ShownAt, A->IsPlayerControlled() ? TEXT("yours") : TEXT("on its own"), A->IsCarrying() ? TEXT("carrying") : TEXT("empty"));
		}
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdFliesPromptTest(
		TEXT("Leaf.FliesPromptTest"),
		TEXT("Leaf.FliesPromptTest <shift|ignore>: wait for the flies' shift prompt (a laden scout walking home on its own nears a swarm), log the time to spare, and with 'shift' press the cycle key when it shows; then log when the scout reaches the swarm and when it is home."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALineSystem* L = World ? ALineSystem::Get(World) : nullptr;
			if (!L) return;
			if (GPromptTest.Handle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GPromptTest.Handle);
			GPromptTest = FPromptTest();
			GPromptTest.World = World;
			GPromptTest.bShift = Args.Num() > 0 && Args[0].Equals(TEXT("shift"), ESearchCase::IgnoreCase);
			GPromptTest.Started = L->GetSimTime();
			GPromptTest.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&PromptTestTick));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesPromptTest %s: waiting for the prompt"), GPromptTest.bShift ? TEXT("shift") : TEXT("ignore"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFliesRedTest(
		TEXT("Leaf.FliesRedTest"),
		TEXT("Leaf.FliesRedTest [deg]: run the swarm's stretch rule on a straight climb up the trunk that many degrees round from its windward side (0, default: the red face; 180 the lee), 2 to 32 m, and log its exposure profile and whether a swarm would settle there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AFlySystem* F = FliesOf(World)) F->DebugRouteTest(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFliesGoto(
		TEXT("Leaf.FliesGoto"),
		TEXT("Leaf.FliesGoto [metres] [swarm] [aim]: put the controlled ant on the swarm's trail that many metres (default 4) on the nest side of its stretch, facing up the trail (negative: on the patch side, facing home); 'aim' turns the camera to the swarm (scatter tests, screenshots)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AFlySystem* F = FliesOf(World);
			if (!F) return;
			const float Metres = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 4.f;
			const int32 Slot = Args.Num() > 1 && Args[1].IsNumeric() ? FCString::Atoi(*Args[1]) : 0;
			bool bAim = false;
			for (const FString& A : Args) bAim |= A.Equals(TEXT("aim"), ESearchCase::IgnoreCase);
			F->DebugGoto(Slot, Metres, bAim);
		}));
}
