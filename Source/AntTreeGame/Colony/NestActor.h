#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Colony/ColonyTypes.h"
#include "NestActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;

/** The nest entrance among the roots. Workers start here and deposit fragments here. */
UCLASS()
class ANTTREEGAME_API ANestActor : public AActor
{
	GENERATED_BODY()

public:
	ANestActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** A fragment arrived: a small pulse so the deposit reads on screen. */
	void PlayDeposit(float Mass);

	/** Match the mound to the walking field's (cm). SM_Nest is scaled from its authored 120 x 7 cm; without it, a
	 *  flattened sphere half in the ground. */
	void SetMoundSize(float Radius, float Height);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest")
	FLinearColor MoundColor = FLinearColor(0.07f, 0.055f, 0.035f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest")
	FLinearColor HoleColor = FLinearColor(0.005f, 0.004f, 0.003f);

	/** The colony grows (Game Off L6): see FNestGrowthTuning. Leaf.Tune nest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest")
	FNestGrowthTuning Tuning;

	/** The nest screen's fungus chamber is drawn (bGrow and bFungusChamber). */
	bool IsFungusChamberOn() const { return Tuning.bGrow && Tuning.bFungusChamber; }
	/** F5: the nest screen shows Codex's "Chamber walls" art instead of the drawn chamber (bGrow and bNestScreenArt2). */
	bool IsNestScreenArtOn() const { return Tuning.bGrow && Tuning.bNestScreenArt2; }
	/** The milestone stage (0..3) and idle ants shown now; -1 while nothing is built. */
	int32 GetShownStage() const { return ShownStage; }
	int32 GetShownIdleAnts() const { return ShownAnts; }
	/** Build what the colony's progress calls for now, in any phase (Leaf.NestGrowth refresh). */
	void RefreshGrowth();
	/** Log what is shown and its clearances: the clearing toward the trunk and each nest spot (Leaf.NestGrowth check). */
	void LogGrowthCheck() const;

protected:
	/** Loads SM_Nest and its materials the first time it is called; false if the mesh is missing (sphere and disc stay). */
	bool EnsureNestMesh();

	UPROPERTY(VisibleAnywhere, Category = "Nest")
	TObjectPtr<UStaticMeshComponent> Mound;

	UPROPERTY(VisibleAnywhere, Category = "Nest")
	TObjectPtr<UStaticMeshComponent> Hole;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BasicMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SoilMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DarkMaterial;

	/** The generated nest (Tools/blender/make_nest.py), null if it is not in the project. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> NestMesh;

	/** The colony grows: polls the colony and the nest's place, rebuilds when they change (stage and Brood changes wait
	 *  until no shift or harvest is running), sways the idle ants and counts ants that walk through a tall added thing. */
	void UpdateGrowth(float DeltaTime);
	/** U1 round 2: the file of ants between the mound and the trunk's foot (Colony/NestFile.cpp, FDayTuning::bNestFile). */
	void UpdateNestFile(float DeltaTime);
	void BuildNestFile();
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FileAntParts;
	UPROPERTY()
	TArray<TObjectPtr<class UMaterialInstanceDynamic>> FileAntMIDs;
	TArray<float> FileAntS;
	double FileCostSum = 0.0;
	int32 FileCostFrames = 0;
	float FileCostClock = 0.f;
	void BuildGrowth(int32 Stage, int32 Ants);
	void ClearGrowth();
	void CountAntsInside();
	UInstancedStaticMeshComponent* MakeGrowthPart(UStaticMesh* Mesh, UMaterialInterface* Material, bool bShadow);
	/** The walking field's surface under a point of the nest's local frame (local z and normal). */
	float SurfaceZ(float X, float Y, FVector* OutNormal = nullptr) const;

	/** Every growth part (instanced, no collision); emptied and rebuilt as a whole. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> GrowthParts;

	/** The idle ants: plain components like the workers' bodies (the ant materials are not set up for instancing). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> IdleAntParts;

	/** A tall added thing's footprint (nest local frame, cm), for the clearance checks. */
	struct FTallThing
	{
		FVector2D XY;
		float Radius = 0.f;
		float Height = 0.f;
		const TCHAR* Kind = TEXT("");
	};
	TArray<FTallThing> TallThings;
	/** All added things' footprints (flat ones too), for the nest-spot check. */
	TArray<FTallThing> AllThings;
	struct FIdleAnt
	{
		FQuat Base = FQuat::Identity;
		float Phase = 0.f;
		float Rate = 0.f;
	};
	TArray<FIdleAnt> IdleAnts;
	int32 ShownStage = -1;
	int32 ShownAnts = -1;
	bool bShownOn = false;
	FVector ShownAt = FVector(1e9);
	float GrowthPoll = 0.f;
	float GrowthTime = 0.f;
	float AntCheckClock = 0.f;
	int32 AntSamples = 0;
	int32 AntHits = 0;
	int32 AntHitLogs = 0;
	uint8 LastPhase = 0;

	bool bNestMeshTried = false;
	float MoundRadius = 120.f;
	float MoundHeight = 7.f;
	float Pulse = 0.f;
	FVector MoundScale = FVector(2.4f, 2.4f, 0.14f);
};
