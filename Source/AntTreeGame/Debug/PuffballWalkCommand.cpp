// O3 follow-up test: Leaf.PuffballWalk [walk|sprint] [seconds] steers the controlled ant toward the puffball the pointer
// shows (the nearest whole one, re-read every frame), as a player following the arrow would: straight at it over the
// bark, with a sidestep when it makes no progress. It logs progress every 5 s and stops when that puffball bursts, when
// none is left, or at the time limit, with the walk time. The logic is in named functions (CLAUDE.md: Live Coding and
// console command lambdas).
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/BirdSystem.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace PuffballWalkTest
{
	struct FState
	{
		bool bActive = false;
		bool bTicker = false;
		bool bSprint = false;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AAntPawn> Ant;
		double Start = 0.0, Limit = 120.0, LastLog = 0.0, BestTime = 0.0, SideUntil = -1.0;
		float Best = 1e9f, Walked = 0.f, StartDist = 0.f;
		FVector Last = FVector::ZeroVector, Target = FVector::ZeroVector;
		float SideSign = 1.f;
		int32 Sidesteps = 0;
	};
	FState G;

	void Finish(const TCHAR* Why, bool bPass)
	{
		if (AAntPawn* Ant = G.Ant.Get())
		{
			if (UAntMovementComponent* M = Ant->GetAntMovement()) M->SetDebugSteer(FVector::ZeroVector, false);
		}
		const UWorld* World = G.World.Get();
		const double T = World ? World->GetTimeSeconds() - G.Start : 0.0;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: %s after %.1f s (sim), walked %.1f m (straight distance at the start %.1f m), %d sidesteps: %s"),
			Why, T, G.Walked / 100.f, G.StartDist / 100.f, G.Sidesteps, bPass ? TEXT("PASS") : TEXT("FAIL"));
		G.bActive = false;
	}

	bool Tick(float)
	{
		if (!G.bActive) { G.bTicker = false; return false; }
		UWorld* World = G.World.Get();
		AAntPawn* Ant = G.Ant.Get();
		const ABirdSystem* Bird = World ? ABirdSystem::Get(World) : nullptr;
		UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		if (!World || !M || !Bird)
		{
			Finish(TEXT("the world, the ant or the bird is gone"), false);
			G.bTicker = false;
			return false;
		}
		const double Now = World->GetTimeSeconds();
		const FVector Pos = M->GetSurfacePosition();
		const FVector N = M->GetSurfaceNormal();
		G.Walked += (float)FVector::Dist(Pos, G.Last);
		G.Last = Pos;
		// A burst ends the walk (the bird's step took it: walking into it, or the cut button's reach).
		if (Bird->IsGoneForDay())
		{
			Finish(TEXT("a puffball burst and the bird is gone for the day"), true);
			G.bTicker = false;
			return false;
		}
		FVector Top;
		float Dist = 0.f;
		if (!Bird->GetNearestWholePuffball(Pos, Top, Dist))
		{
			Finish(TEXT("no whole puffball left"), false);
			G.bTicker = false;
			return false;
		}
		if (!Top.Equals(G.Target, 1.0))
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: heading for the puffball at %s, %.1f m away"), *Top.ToCompactString(), Dist / 100.f);
			G.Target = Top;
			G.Best = Dist;
			G.BestTime = Now;
		}
		if (Dist < G.Best - 20.f)
		{
			G.Best = Dist;
			G.BestTime = Now;
		}
		// The cut button's reach: press it (as a player at the prompt would).
		const int32 InReach = Bird->GetPuffballInReach(Ant);
		if (InReach != INDEX_NONE)
		{
			if (ABirdSystem* B = ABirdSystem::Get(World)) B->RequestBurst(Ant);
		}
		// Straight at it, in the bark's plane; no progress for 3 s: 2.5 s sideways (alternating sides), then on.
		FVector Dir = Top - Pos;
		Dir -= N * FVector::DotProduct(Dir, N);
		if (Now - G.BestTime > 3.0 && G.SideUntil < Now)
		{
			G.SideUntil = Now + 2.5;
			G.SideSign = -G.SideSign;
			G.BestTime = Now + 2.5;
			++G.Sidesteps;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: no progress for 3 s at %s (%.1f m to go); a sidestep"), *Pos.ToCompactString(), Dist / 100.f);
		}
		if (G.SideUntil > Now) Dir = FVector::CrossProduct(N, Dir.GetSafeNormal()) * G.SideSign + Dir.GetSafeNormal() * 0.3f;
		M->SetDebugSteer(Dir.GetSafeNormal(), G.bSprint);
		if (Now - G.LastLog >= 5.0)
		{
			G.LastLog = Now;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: %.0f s, at %s (%.0f m up), %.1f m to the puffball, walked %.1f m, %s"), Now - G.Start,
				*Pos.ToCompactString(), Pos.Z / 100.f, Dist / 100.f, G.Walked / 100.f, *UEnum::GetValueAsString(M->GetState()));
		}
		if (Now - G.Start > G.Limit) Finish(TEXT("timed out"), false);
		return true;
	}

	void Begin(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
		{
			if (G.bActive) Finish(TEXT("stopped"), false);
			return;
		}
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
		const ABirdSystem* Bird = World ? ABirdSystem::Get(World) : nullptr;
		if (!Ant || !Ant->GetAntMovement() || !Bird)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: needs a running game with a controlled ant"));
			return;
		}
		G = FState();
		G.bActive = true;
		G.World = World;
		G.Ant = Ant;
		G.bSprint = Args.Num() > 0 && Args[0].Equals(TEXT("sprint"), ESearchCase::IgnoreCase);
		if (Args.Num() > 1) G.Limit = FMath::Max(FCString::Atof(*Args[1]), 5.f);
		G.Start = G.LastLog = World->GetTimeSeconds();
		G.Last = Ant->GetAntMovement()->GetSurfacePosition();
		FVector Top;
		if (Bird->GetNearestWholePuffball(G.Last, Top, G.StartDist)) G.Target = Top;
		G.Best = G.StartDist;
		G.BestTime = G.Start;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballWalk: worker %d sets off from %s toward the puffball at %s, %.1f m away (%s, limit %.0f s); pointer shown %d"),
			Ant->GetWorkerIndex(), *G.Last.ToCompactString(), *Top.ToCompactString(), G.StartDist / 100.f, G.bSprint ? TEXT("sprint") : TEXT("walk"), G.Limit,
			Bird->ShouldPointToPuffball() ? 1 : 0);
		if (!G.bTicker)
		{
			G.bTicker = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballWalk(
		TEXT("Leaf.PuffballWalk"),
		TEXT("Leaf.PuffballWalk [walk|sprint|stop] [seconds]: steer the controlled ant toward the puffball the pointer shows until it bursts (O3 test; logs the walk time)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Begin));
}
