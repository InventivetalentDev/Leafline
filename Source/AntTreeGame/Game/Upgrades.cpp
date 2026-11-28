#include "Game/Upgrades.h"

namespace
{
	/** Guards (N3 tier 2): levels 1..3. Priced with Tools/econ_sim.py --flies (docs/economy.md, Flies and guards). */
	const int32 GuardCosts[] = { 32, 68, 144 };
	/** Puffballs (N2): one level. Priced with Tools/econ_sim.py --puffball (docs/economy.md, Puffballs): out of reach before
	 *  the second milestone for the model's player, one saved day buys it after. */
	const int32 PuffballCosts[] = { 80 };
	/** Append rows at the end (the save keeps levels by index). A row with fewer levels or its own prices names them:
	 *  { Name, Description, { effects 0..6 }, top level, costs of levels 1..top }. */
	const FLeaflineUpgradeInfo Table[] =
	{
		{ TEXT("Mandibles"), TEXT("Cut faster (recruits too)."),         { 1.f, 1.25f, 1.5f, 1.8f, 2.15f, 2.55f, 3.f } },
		{ TEXT("Strength"),  TEXT("Big pieces slow you down less."),     { 1.f, 0.75f, 0.55f, 0.4f, 0.3f, 0.22f, 0.16f } },
		{ TEXT("Grip"),      TEXT("Hold on in stronger gusts (recruits too)."),  { 1.f, 1.25f, 1.5f, 1.8f, 2.15f, 2.55f, 3.f } },
		{ TEXT("Stamina"),   TEXT("Sprint for longer."),                 { 1.f, 0.8f, 0.65f, 0.5f, 0.4f, 0.32f, 0.25f } },
		{ TEXT("Brood"),     TEXT("More recruits to fetch pieces along your trails."),  { 2.f, 3.f, 4.f, 6.f, 8.f, 10.f, 12.f } },
		// Every Nth recruit trip carries a guard (3: every third, 1: all); scouts' pieces from level 1.
		{ TEXT("Guards"),    TEXT("Tiny guard ants ride the pieces and keep flies off."), { 0.f, 3.f, 2.f, 1.f, 1.f, 1.f, 1.f }, 3, GuardCosts },
		// Bought or not (1: puffballs grow on bird days).
		{ TEXT("Puffballs"), TEXT("Puffball fungus takes root on the tree. Burst one and the bird stays away all day."), { 0.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f }, 1, PuffballCosts },
	};
	// Recommended by Tools/econ_sim.py; source defaults and estimates are in docs/economy.md.
	const int32 Costs[] = { 14, 32, 68, 144, 304, 640 };
	const float MilestonesWithRecruits[] = { 20.f, 95.f, 240.f };
	const float MilestonesByHand[] = { 5.f, 30.f, 80.f };
	// One tree per stage (FDayTuning::bOneTree). With recruits: variant B of docs/economy.md (recruits from day 1 and
	// RichnessHeightScale 40, the owner's choice of 15 Nov; 25 / 155 / 270 went with the linear richness curve). Milestone 1
	// 20 since 27 Nov (overseer): a careful first day (auto20safe) hauls 21 to 25 and should end on it.
	const float MilestonesOneTreeWithRecruits[] = { 20.f, 190.f, 335.f };
	const float MilestonesOneTreeByHand[] = { 5.f, 60.f, 95.f };
	static_assert(UE_ARRAY_COUNT(Table) == LeaflineUpgrades::Count);
	static_assert(UE_ARRAY_COUNT(GuardCosts) == 3);
	static_assert(UE_ARRAY_COUNT(PuffballCosts) == 1);
	static_assert(UE_ARRAY_COUNT(Costs) == LeaflineUpgrades::MaxLevel);
	static_assert(UE_ARRAY_COUNT(MilestonesWithRecruits) == LeaflineUpgrades::MilestoneCount);
	static_assert(UE_ARRAY_COUNT(MilestonesByHand) == LeaflineUpgrades::MilestoneCount);
	static_assert(UE_ARRAY_COUNT(MilestonesOneTreeWithRecruits) == LeaflineUpgrades::MilestoneCount);
	static_assert(UE_ARRAY_COUNT(MilestonesOneTreeByHand) == LeaflineUpgrades::MilestoneCount);
	/** Leaf.Milestones (session only): the one-tree-with-recruits set while the third value is above zero. */
	float MilestoneOverride[] = { 0.f, 0.f, 0.f };
	static_assert(UE_ARRAY_COUNT(MilestoneOverride) == LeaflineUpgrades::MilestoneCount);
}

const FLeaflineUpgradeInfo* LeaflineUpgrades::Get(int32 Index)
{
	return Index >= 0 && Index < Count ? &Table[Index] : nullptr;
}

int32 LeaflineUpgrades::GetMaxLevel(int32 Index)
{
	const FLeaflineUpgradeInfo* Info = Get(Index);
	return Info ? FMath::Clamp(Info->RowMaxLevel, 0, MaxLevel) : 0;
}

int32 LeaflineUpgrades::GetNextCost(int32 Index, int32 CurrentLevel)
{
	const FLeaflineUpgradeInfo* Info = Get(Index);
	if (!Info || CurrentLevel < 0 || CurrentLevel >= GetMaxLevel(Index)) return 0;
	return Info->RowCosts ? Info->RowCosts[CurrentLevel] : Costs[CurrentLevel];
}

float LeaflineUpgrades::GetEffect(int32 Index, int32 Level)
{
	const FLeaflineUpgradeInfo* Info = Get(Index);
	return Info ? Info->Effects[FMath::Clamp(Level, 0, GetMaxLevel(Index))] : 0.f;
}

float LeaflineUpgrades::GetMilestoneThreshold(int32 Index, bool bRecruits, bool bOneTree)
{
	if (Index < 0 || Index >= MilestoneCount) return 0.f;
	if (bOneTree && bRecruits && HasMilestoneOverride()) return MilestoneOverride[Index];
	if (bOneTree) return bRecruits ? MilestonesOneTreeWithRecruits[Index] : MilestonesOneTreeByHand[Index];
	return bRecruits ? MilestonesWithRecruits[Index] : MilestonesByHand[Index];
}

void LeaflineUpgrades::SetMilestoneOverride(float First, float Second, float Third)
{
	MilestoneOverride[0] = FMath::Max(First, 0.f);
	MilestoneOverride[1] = FMath::Max(Second, 0.f);
	MilestoneOverride[2] = FMath::Max(Third, 0.f);
}

bool LeaflineUpgrades::HasMilestoneOverride()
{
	return MilestoneOverride[2] > 0.f;
}
