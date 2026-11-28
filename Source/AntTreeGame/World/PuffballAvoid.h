#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Game Off N2: recruits and returning scouts walk round puffballs. Display only, like the lift onto junction skirts: the
 *  sim position, the route and everything the sim reads stay as they are (ABirdSystem publishes today's puffballs here
 *  whenever they change; World/BirdPuffballs.cpp). */
namespace LeafPuffballs
{
	/** For an ant drawn at Pos heading Forward on bark with normal Up: the sideways offset (world, cm) and the turn (radians
	 *  about Up) that take it round any puffball near it. Key identifies the ant (its movement component): the side it
	 *  passes on is chosen on its approach and kept. False, outputs zero, when none is near (the usual case). */
	bool WalkRound(const UWorld* World, const void* Key, const FVector& Pos, const FVector& Forward, const FVector& Up, FVector& OutOffset, float& OutYaw);
}
