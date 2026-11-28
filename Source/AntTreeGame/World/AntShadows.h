#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AntShadows.generated.h"

class AAntPawn;
class UProceduralMeshComponent;
class UMaterialInterface;

/** L3 contact shadow (docs/briefs/gameoff-weekend.md, docs/briefs/ant-and-ground.md). Sizes in cm, alphas 0..1. */
USTRUCT(BlueprintType)
struct FAntShadowTuning
{
	GENERATED_BODY()

	/** The whole feature (Leaf.AntShadow 0|1, Leaf.Tune shadow bAntShadow). Off: nothing is drawn, as before L3. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bAntShadow = false;

	/** The disc's full length along the ant's body and its full width across it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shape") float Length = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shape") float Width = 14.f;
	/** The disc's centre moved along the body (negative: toward the gaster, the largest part). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shape") float CentreShift = -1.5f;
	/** Height of the disc above the bark (the ant's feet are drawn about 0.3 cm above it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shape") float Lift = 0.6f;

	/** Darkness at the centre (the disc's vertex alpha; drawn black). The profile falls through InnerAlpha and MidAlpha
	 *  (fractions of Alpha at a third and two thirds of the way out) to nothing at the rim. 0.95 / 0.7 (variant C) under
	 *  M_ContactShadow (Modulate: the scene times 1 - alpha) matches the look judged on 28 Nov with M_Exposure at 0.8 /
	 *  0.55 (B): M_Exposure saturates its opacity (about 1.45 times alpha, clamped), so B under Modulate read like A there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float Alpha = 0.95f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float InnerAlpha = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float MidAlpha = 0.7f;
	/** The disc's colour (linear). Black: M_Exposure multiplies vertex colour by a large gain, so even 0.006 / 0.004 /
	 *  0.002 drew a mid brown about as bright as shaded bark (a reddish film, hardly darker; shots of 28 Nov). With
	 *  M_ContactShadow (Modulate) the scene is multiplied toward this colour by the disc's alpha. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor Color = FLinearColor(0.f, 0.f, 0.f, 1.f);

	/** Height above the surface below (falls): full up to FadeStart, gone at FadeEnd; the disc grows by GrowWithHeight
	 *  times its size at FadeEnd. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Height") float FadeStart = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Height") float FadeEnd = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Height") float GrowWithHeight = 0.6f;
	/** How fast a disc fades in and out (1/s) when its ant appears, vanishes into the nest or starts to fall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Height") float FadeRate = 6.f;

	/** Thin branches: the disc wraps round the branch, never further round than WrapAngle (radians) from the top; wider
	 *  than that, it narrows across the branch. Below ThinRadius it fades, down to ThinAlpha at ThinRadiusMin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch") float WrapAngle = 1.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch") float ThinRadius = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch") float ThinRadiusMin = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch") float ThinAlpha = 0.5f;
	/** Branches wider than this (cm) are treated as flat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch") float FlatRadius = 400.f;

	/** No disc for ants farther than this from the camera (they are a few pixels there). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost") float MaxDistance = 4000.f;
};

/**
 * L3: a soft dark disc on the bark under every ant pawn (scouts and recruits), so the ant sits on the bark instead of
 * floating, above all in shade. Looks only; reads the ants' movement, changes nothing.
 *
 * One procedural mesh, one section, one draw call for every ant: per ant a disc of a centre and three rings of
 * Segments vertices, alpha falling from the centre to nothing at the rim (Gouraud), drawn with M_Exposure at UV 0 (its
 * own soft rim is not used). The disc lies on the plane of the surface normal, oriented along the body; on a branch it
 * wraps round the branch's axis (the offset across the branch becomes an arc of the same length), so it neither floats
 * off nor sinks into a twig. Falling ants: the disc lies on the ground below and fades with the height. Capacity grows
 * in blocks; unused discs collapse to a point.
 */
UCLASS()
class ANTTREEGAME_API AAntShadows : public AActor
{
	GENERATED_BODY()

public:
	AAntShadows();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shadow")
	FAntShadowTuning Tuning;

	static AAntShadows* Get(const UObject* WorldContext);

	/** Leaf.AntShadow info: the last frame's discs and the update's mean cost over the last second. */
	void LogInfo() const;

private:
	struct FAntState
	{
		float Shown = 0.f; // eased 0..1
		int32 Branch = INDEX_NONE;
		int32 Sample = 0;
	};

	void EnsureCapacity(int32 Discs);
	void HideAll();

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
	/** M_ContactShadow when main has built it (docs/tech.md, L3), else M_Exposure. */
	UPROPERTY() TObjectPtr<UMaterialInterface> SoftMaterial;
	bool bOwnMaterial = false;

	TMap<TWeakObjectPtr<AAntPawn>, FAntState> States;
	TArray<FVector> Verts;
	TArray<FLinearColor> Colors;
	int32 Capacity = 0;
	bool bHidden = true;

	// Cost and count (Leaf.AntShadow info).
	int32 LastDrawn = 0;
	int32 LastAnts = 0;
	double CostSum = 0.0;
	int32 CostFrames = 0;
	double CostWindowStart = 0.0;
	double LastMeanUs = 0.0;
	double LastMaxUs = 0.0;
	double CostMax = 0.0;
};
