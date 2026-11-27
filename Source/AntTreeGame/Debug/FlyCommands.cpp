// Console commands for the flies (World/FlySystem.*, docs/briefs/gameoff-new-features.md N3). Leaf.Tune flies is in
// LeafDebugCommands.cpp.
#include "AntTreeGame.h"
#include "World/FlySystem.h"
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

	FAutoConsoleCommandWithWorldAndArgs CmdFliesRedTest(
		TEXT("Leaf.FliesRedTest"),
		TEXT("Leaf.FliesRedTest [deg]: run the swarm's stretch rule on a straight climb up the trunk that many degrees round from its windward side (0, default: the red face; 180 the lee), 2 to 32 m, and log its exposure profile and whether a swarm would settle there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AFlySystem* F = FliesOf(World)) F->DebugRouteTest(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdFliesGoto(
		TEXT("Leaf.FliesGoto"),
		TEXT("Leaf.FliesGoto [metres] [swarm] [aim]: put the controlled ant on the swarm's trail that many metres (default 4) on the nest side of its stretch, facing up the trail; 'aim' turns the camera to the swarm (scatter tests, screenshots)."),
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
