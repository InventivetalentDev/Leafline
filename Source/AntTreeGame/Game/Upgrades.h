#pragma once

#include "CoreMinimal.h"

/** Stable save/console indices; append new entries rather than reordering. */
enum class ELeaflineUpgrade : uint8
{
	Mandibles,
	Strength,
	Grip,
	Stamina,
	Brood,
	/** Game Off N3, tier 2: guard ants ride recruit pieces (Effects: every Nth trip, 0 none). Hidden until the flies. */
	Guards,
	/** Game Off N2: one level. Puffballs grow on bird days; bursting one sends the bird away for the day (BirdSystem). */
	Puffballs,
	Count
};

struct ANTTREEGAME_API FLeaflineUpgradeInfo
{
	const TCHAR* Name;
	const TCHAR* Description;
	/** Absolute effect at levels 0..6, not compounded per purchase. Brood is the recruit pool. Past RowMaxLevel unused. */
	float Effects[7];
	/** This row's top level (at most LeaflineUpgrades::MaxLevel). A row added later sets its own, e.g. 1 or 3. */
	int32 RowMaxLevel = 6;
	/** Costs of levels 1..RowMaxLevel; null: the shared ladder (Costs in Upgrades.cpp). */
	const int32* RowCosts = nullptr;
};

namespace LeaflineUpgrades
{
	inline constexpr int32 Count = static_cast<int32>(ELeaflineUpgrade::Count);
	/** The highest level any row can have (the shared cost ladder's length). Each row's own top: GetMaxLevel. */
	inline constexpr int32 MaxLevel = 6;
	inline constexpr int32 MilestoneCount = 3;

	ANTTREEGAME_API const FLeaflineUpgradeInfo* Get(int32 Index);
	/** A row's top level (0 for an invalid index). The save clamps each row to its own. */
	ANTTREEGAME_API int32 GetMaxLevel(int32 Index);
	/** Cost of a row's next level; zero means maxed or invalid. */
	ANTTREEGAME_API int32 GetNextCost(int32 Index, int32 CurrentLevel);
	/** Returns zero for an invalid index; valid levels are clamped to the row's 0..GetMaxLevel. */
	ANTTREEGAME_API float GetEffect(int32 Index, int32 Level);
	/** Milestone indices are 0..2; zero means invalid. Four sets: recruits on/off x one tree per stage on/off. */
	ANTTREEGAME_API float GetMilestoneThreshold(int32 Index, bool bRecruits, bool bOneTree = false);
	/** Leaf.Milestones: replaces the one-tree-with-recruits set (the default game) for this session; all zeros clear it.
	 *  Milestones are compared with the total hauled live, so a change takes effect at once. */
	ANTTREEGAME_API void SetMilestoneOverride(float First, float Second, float Third);
	ANTTREEGAME_API bool HasMilestoneOverride();
}
