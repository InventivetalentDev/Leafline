#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WindSystem.generated.h"

class ATreeActor;
class UProceduralMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ULeaflineAudioLoop;
class UMaterialParameterCollection;

UENUM(BlueprintType)
enum class EWindPhase : uint8
{
	Calm,
	Warning,
	Rising,
	Holding,
	Falling
};

USTRUCT(BlueprintType)
struct FWindTuning
{
	GENERATED_BODY()

	// Gust cycle (seconds). Calm shortens and the hold lengthens with each day.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float CalmMin = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float CalmMax = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float CalmShrinkPerDay = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float CalmFloor = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float Warning = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float Rising = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float HoldMin = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float HoldMax = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float HoldGrowPerDay = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float Falling = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cycle") float CalmStrength = 0.12f;

	// Force model: Force = Strength * PeakForce * Exposure * (BodyArea + FragmentArea); blown off when Force > Hold.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float PeakForceDay1 = 0.22f;
	/** Fractional rise of the peak force per day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float PeakForcePerDay = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float BodyArea = 1.f;
	/** Fragment diameter (cm) that counts as one area unit; area grows with the square of the diameter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float FragmentAreaDiameter = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float BaseGrip = 1.f;
	/** Hold multiplier while the player grips. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float GripBonus = 2.5f;
	/** Exposure multiplier where the tree blocks the wind upwind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float ShelterFactor = 0.25f;
	/** How far upwind the tree is looked for (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float ShelterDistance = 400.f;
	/** Risk ratio (force / hold at full gust, full exposure) from which the cut arc turns amber. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Force") float RiskyRatio = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float DirectionWanderDeg = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 StreakCount = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float StreakSpeed = 2200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float StreakRadius = 900.f;

	// In-world cues (AWindCues, Leaf.Cues 0|1): looks only, nothing here changes the wind, exposure or the economy.
	/** Streaks in the view (they replace the streaks above while the cues are on). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueStreaks = 240;
	/** Specks (pollen, dust, leaf bits) in the air between the camera and the ant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueSpecks = 60;
	/** Specks and short streaks streaming past the ant itself (within CueLocalRadius). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueLocal = 70;
	/** 0: soft ellipses (M_Exposure, vertex colour); 1: M_WindStreak, as before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueStreakMaterial = 0;
	/** The gust front: where it is, the air behind it already shows the gust. It reaches the ant as the gust rises (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontSpeed = 300.f;
	/** Wind strength the air behind the front shows, times the gust's peak. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontLevel = 0.9f;
	/** Half width of the front's soft edge (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontBand = 250.f;
	/** During the warning the air everywhere stirs up to this share of the gust air, ahead of the front too (seen when
	 *  the front comes from behind the camera). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CuePrecursor = 0.75f;
	/** A wall of dust riding on the front during the warning and the rise: this many big faint puffs in view, their alpha
	 *  and radius (cm). It shows against the sky and the bark alike, where thin streaks far away do not. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueFrontPuffs = 36;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontHaze = 0.13f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontPuffSize = 170.f;
	/** Puffs nearer the camera than this fade out (from half of it), so the wall never fogs the view as it passes (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontPuffNear = 900.f;
	/** Colours (unlit vertex colours; the material is bright, so low values still read light): the dust wall, and streaks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueFrontPuffColor = FLinearColor(0.42f, 0.4f, 0.34f);
	/** Half the puffs take this darker tone, so the wall shows over a bright sky as well as over bark and ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueFrontPuffDark = FLinearColor(0.04f, 0.036f, 0.03f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueStreakColor = FLinearColor(0.5f, 0.5f, 0.47f);
	/** Extra specks gathered at the front's edge (0 none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFrontDust = 0.5f;
	/** Nothing nearer the camera than these is drawn (it fades in over the second half): streaks, specks, the ant's air (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakNear = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueSpeckNear = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLocalNear = 90.f;
	/** Streaks fill the view out to this distance, so the front shows well before it arrives (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueFar = 2600.f;
	/** Streak half width (cm) in calm air; CueStreakThick more in full gust air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakWidth = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakThick = 0.5f;
	/** Streak length (cm) in full gust air (half of it in calm air). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakLength = 650.f;
	/** Streaks are thin curved strips fading in and out along their length: arc height as a share of the length, and a
	 *  speed scale on top of StreakSpeed (streaks carry the gust; specks are only a few warm motes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakCurve = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakSpeed = 1.f;
	/** Alpha at a quad streak's tail relative to its head (CueStreakMaterial 1 only; strips fade at both ends). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakTail = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStreakAlpha = 0.95f;
	/** Nothing is drawn thinner than this many pixels, so far streaks and specks still show. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueMinPixels = 2.f;
	/** Speck radius (cm); leaf bits are CueLeafBitSize and make up CueLeafBitShare of the specks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueSpeckSize = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLeafBitSize = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLeafBitShare = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueSpeckAlpha = 0.55f;
	/** Alpha of the few specks that drift in calm air (0: none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueCalmMotes = 0.03f;
	/** Fast specks are stretched along their path by this many seconds of travel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueStretch = 0.02f;
	/** Specks fill the view out to this distance, more of them near the camera (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueSpeckFar = 1400.f;
	/** Speck colours (unlit and bright: keep them low and warm, never near white, or specks read as snow): pollen and
	 *  dust (each speck between the two), leaf bits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueSpeckColor = FLinearColor(0.13f, 0.095f, 0.035f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueSpeckColor2 = FLinearColor(0.09f, 0.07f, 0.045f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") FLinearColor CueLeafBitColor = FLinearColor(0.07f, 0.06f, 0.022f);
	/** Speck colour scale (the materials are unlit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueBrightness = 1.f;
	/** The ant's own air: specks aimed past the ant start this far upwind of it (cm), spread over a disc across the wind of
	 *  radius CueLocalSpread, more of them near its axis (CueLocalLift above the bark at the ant). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLocalSpread = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLocalLift = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLocalRadius = 200.f;
	/** Calm pocket round a sheltered ant (cm): the air streams round it and motes hang still inside. Shrinks with exposure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueShelterRadius = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueMoteAlpha = 0.35f;
	/** Gripping: bark dust scraped off and blown away, a puff at the grip and a trickle while the wind pulls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") int32 CueGripPuff = 22;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueGripTrickle = 10.f;
	/** Leaf sway with the cues on: M_Leaf moves a leaf's tip 20 cm x MPC_Wind.WindStrength along its normal on a fixed 2 s
	 *  sway, barely visible on 2 m leaves, so gusts write WindStrength x (1 + CueLeafBoost x WindStrength^2) instead (calm
	 *  stays as it was), at most CueLeafMax (3: 60 cm, about 17 degrees at the tip; the stalk end stays put). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLeafBoost = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueLeafMax = 3.f;

	// Ambience volumes (wind_calm_loop, leaves_rustle_loop, wind_gust_loop), from calm (strength 0) to a full gust (1).
	// Owner, 15 Nov: the constant bed was annoying, so the calm values are about 4.5 dB under the old ones (calm 0.32,
	// rustle 0.12, gust 0.9) and a full gust reaches the same level as before (more contrast, not a quieter gust; the
	// gust loop lost its whistle and 0.7 dB of loudness with it, so GustVolume is a little higher).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CalmVolume = 0.19f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CalmVolumeGust = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float RustleVolume = 0.07f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float RustleVolumeGust = 0.47f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float GustVolume = 0.97f;
	/** The soft pad under everything (ambient_pad_loop); while the music plays the pad drops to PadVolumeWithMusic. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float PadVolume = 0.22f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float PadVolumeWithMusic = 0.f;
	/** While the music plays, the calm wind and the rustle's baseline start from these instead of CalmVolume /
	 *  RustleVolume (about 3.5 dB lower: the owner found the wind loud under the music, 15 Nov); gusts still swell to
	 *  CalmVolumeGust / RustleVolumeGust / GustVolume as without music. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CalmVolumeWithMusic = 0.125f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float RustleVolumeWithMusic = 0.047f;
	// Background music (owner, 15 Nov: Tools/audio/make_music.py), one track per day: day d plays
	// MusicSounds[(d - 1) % Num] (A golden pads, B kalimba drift, C music-box arpeggio, then A again), from the colony's
	// day as the HUD shows it. The track changes only when a day starts (StartDay), with a MusicFadeSeconds fade-out and
	// fade-in. A loop like the wind beds, so it follows the master volume. Leaf.Tune wind bMusic False turns it off;
	// Leaf.Tune wind MusicSounds (music_b;music_a;music_c) changes the order (';' for ',').
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music") bool bMusic = true;
	/** File names in Content/Leafline/AudioRaw without .wavraw, one per day in turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music") TArray<FName> MusicSounds = { TEXT("music_a"), TEXT("music_b"), TEXT("music_c") };
	/** The renders are normalised to -20 LUFS; at 0.25 (-12 dB) they play at about -32 LUFS, about 10 dB over the calm
	 *  wind bed at the with-music volumes (calm wind + rustle -42.5 LUFS; -38.9 at the no-music volumes; earshot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music") float MusicVolume = 0.25f;
	/** Fade-out of the old track, then fade-in of the new one, when the day's track changes (also the first fade-in). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music") float MusicFadeSeconds = 2.f;
	/** Gripping pose with the cues on: body height and width scale (claws dug in, legs splayed), and how hard the wind
	 *  tugs the body downwind (times the wind the ant feels). Before: 0.78 and 1.14, no tug. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueGripSquash = 0.62f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueGripSpread = 1.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueGripTug = 1.f;
	/** The gripping body sinks this far into the bark (cm): the feet dig in, which reads at game distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cues") float CueGripSink = 1.2f;

	// Wind you can feel without a piece (P3, docs/briefs/gameoff-weekend.md). The controlled ant, empty and walking on
	// exposed bark in a gust, is carried along the bark the way the wind runs over it: a drift added to its walk
	// (UAntMovementComponent::SetWindPush, a separate term), so it is slowed walking into the wind and pushed sideways
	// otherwise. Drift = EmptyPushSpeed x force over hold (as in the blow-off test: gust part x PeakForce x exposure x
	// BodyArea / hold) x how much of the wind runs along the bark, at most EmptyPushMax; nothing on sheltered bark.
	// Gripping stops it. It never blows the ant off, and an ant without a piece is never blown off (bEmptyNeverBlownOff).
	/** The switch: Leaf.Tune wind bEmptyPush True|False. On since its acceptance test (27 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") bool bEmptyPush = true;
	/** Drift (cm/s) per unit of force over hold. Day 1, full gust, a red spot (exposure 0.75): about 65 cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushSpeed = 400.f;
	/** At most this drift (cm/s; walking is 200). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushMax = 130.f;
	/** The push starts once the wind's strength passes this (the warning tops out at 0.35 of the gust), so calm air and
	 *  most of the warning push nothing: gust part = (strength - this) / (1 - this). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushFrom = 0.3f;
	/** Sheltered bark (exposure under LeafExposure::ShelteredBelow, the HUD's green) pushes nothing; soft edge of this
	 *  half width round that line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushShelterSoft = 0.05f;
	/** Facing the wind square on, it presses the ant to the bark instead of along it: the push fades in as the share of
	 *  the wind running along the bark rises from 0 to this (the sine of the angle off square on). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushAlongFull = 0.3f;
	/** How fast the drift follows the wind (1/s): it builds and eases off over about 1 / this seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushRate = 4.f;
	/** The grip prompt shows for an empty ant while its drift is over this (cm/s), and goes under half of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushPrompt = 20.f;
	/** The drift is at most this share of what full input moves the ant on its branch, along it (the walk, 200) and round
	 *  it (the lap limit: 25 cm/s on a 4 cm twig), so full input always makes headway. 0.65 matches EmptyPushMax against
	 *  the walk, so the trunk is as before; 0 lifts the limit (the first P3 build). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushCounterShare = 0.65f;
	/** In one substep the drift moves the ant at most this share of the branch radius (the walk takes more substeps for
	 *  it); 0 lifts the limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") float EmptyPushStepRadius = 0.25f;
	/** An ant without a piece is never blown off, whatever the day (the gusts grow with each day on a tree, and on a long
	 *  save they pass an empty ant's hold). Laden ants are as before. Leaf.Tune wind bEmptyNeverBlownOff False: the old
	 *  rule, the same force test for every ant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Empty push") bool bEmptyNeverBlownOff = true;

	// Screen-edge warnings (P3, UI/EdgeVignette.*): drawn on the HUD canvas for the controlled ant, both scaled to nothing
	// in shelter, times the Options row "Edge warnings". Leaf.Vignette 0|1 sets bVignette.
	/** The switch for both warnings (Leaf.Vignette). On since its acceptance test (27 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") bool bVignette = true;
	/** Wind: darkness at the screen's edge on the side the wind comes from, at the gust (0..1, as seen: 0.6 makes the edge
	 *  40 % as bright; UI/EdgeVignette converts it to the canvas's linear alpha). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteWindAlpha = 0.6f;
	/** How far it reaches in at the gust, as a share of the screen's height (half of it at the start of the warning). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteWindDepth = 0.3f;
	/** Share of the gust's darkness reached at the end of the warning (it builds over the warning, then to 1 as the gust
	 *  rises, and fades as it falls). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteWarnShare = 0.65f;
	/** Dark streaks running in from that edge along the wind, at the gust (fewer while it builds), their darkness and speed
	 *  (crossings of the band per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") int32 VignetteStreaks = 18;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteStreakAlpha = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteStreakSpeed = 1.4f;
	/** Wind along the view (toward or away from the camera): every edge gets this share, as a faint frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteAlongShare = 0.35f;
	/** Bird: darkness of the wing shadow that sweeps across the top edge when the bird dives at the controlled ant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteBirdAlpha = 0.75f;
	/** The sweep's duration (s) from the dive's start; it comes from the side the bird is on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteBirdSweep = 1.1f;
	/** A soft dark band along the top edge that builds to this darkness at the pass and fades after it, and its depth as a
	 *  share of the screen's height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteBirdBand = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vignette") float VignetteBirdDepth = 0.25f;
};

/**
 * One prevailing wind per day with a gust cycle. Exposure comes from which way a surface faces and whether the tree
 * shelters it upwind. Draws wind streaks while a gust builds, so the player has time to react.
 */
UCLASS()
class ANTTREEGAME_API AWindSystem : public AActor
{
	GENERATED_BODY()

public:
	AWindSystem();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind")
	FWindTuning Tuning;

	/** Optional unlit translucent material for streaks (soft reference, so a missing asset never blocks a build). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind")
	TSoftObjectPtr<UMaterialInterface> StreakMaterial;

	/** ForceScale >= 0 (one tree per stage): peak force = PeakForceDay1 x ForceScale, and the gust cycle ramps with RampDay
	 *  (days on this tree) instead of the day number. Without them the force rises PeakForcePerDay per day, as before. */
	/** Yaw >= 0 sets the day's direction (degrees) instead of a random one; the random draw still happens, so the gust
	 *  timing is the same either way. */
	void StartDay(int32 InDay, int32 Seed, float InForceScale = -1.f, int32 InRampDay = -1, float InYaw = -1.f);
	/** Starts a gust now (Leaf.Gust). */
	void TriggerGust(float Peak = 1.f);
	/** Advances the gust clock (phases, strength, direction). The line system calls it in its fixed sim steps; the
	 *  actor's own tick then only updates sound, materials and streaks. */
	void Advance(float Dt);
	void SetExternalClock(bool bExternal) { bExternalClock = bExternal; }
	/** No warning sound on phase changes (a skipped harvest runs many gusts a second). */
	void SetMuteCues(bool bMute) { bMuteCues = bMute; }

	EWindPhase GetPhase() const { return Phase; }
	float GetStrength() const { return Strength; }
	/** The direction the wind blows toward (horizontal). */
	FVector GetDirection() const { return Direction; }
	/** The day's direction before its wander (DirectionWanderDeg either way), as a yaw in degrees (debug traces). */
	float GetBaseYaw() const { return BaseYaw; }
	/** Blow-off checks run while the gust rises and holds. */
	bool IsGustActive() const { return Phase == EWindPhase::Rising || Phase == EWindPhase::Holding; }
	float GetPhaseTimeLeft() const { return PhaseTimeLeft; }
	float GetPhaseDuration() const { return PhaseDuration; }
	float GetGustPeak() const { return GustPeak; }
	bool AreCuesMuted() const { return bMuteCues; }
	float GetPeakForce() const;

	float GetExposure(const FVector& P, const FVector& Normal) const;
	float FragmentArea(float DiameterCm) const;
	float ComputeForce(const FVector& P, const FVector& Normal, float FragmentDiameterCm, float* OutExposure = nullptr) const;
	float GetHold(float GripMultiplier, bool bGripping) const;
	/** Force over hold for a fragment at full gust and full exposure, without gripping (what an unattended ant faces). */
	float PredictRiskRatio(float FragmentDiameterCm, float GripMultiplier) const;
	/** P3: the drift the wind gives an empty ant on bark with normal N and this exposure (cm/s, along the bark; zero in
	 *  calm, on sheltered bark and with bEmptyPush off). OutRatio: the empty ant's force over hold now. */
	FVector EmptyPushVelocity(const FVector& Normal, float Exposure, float GripMultiplier, float* OutRatio = nullptr) const;

	static AWindSystem* Get(const UObject* WorldContext);

private:
	void EnterPhase(EWindPhase NewPhase);
	void UpdateStreaks(float Dt);

	struct FStreak
	{
		FVector Pos = FVector::ZeroVector;
		float Length = 200.f;
		float Life = 0.f;
		float MaxLife = 1.f;
	};

	UPROPERTY(VisibleAnywhere, Category = "Wind")
	TObjectPtr<UProceduralMeshComponent> StreakMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> StreakMaterialInUse;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FallbackMaterial;

	/** Wind strength and direction for materials (leaf sway). */
	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> WindCollection;

	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> CalmLoop;
	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> GustLoop;
	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> RustleLoop;
	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> PadLoop;
	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> MusicLoop;
	/** The music file last started (or tried: a missing file is tried once per name, not every frame). */
	FName MusicLoopSound;
	/** 0..1 fade of the playing track. */
	float MusicGain = 0.f;
	/** The music waits for the first StartDay (so the title does not start on day 1's track and switch at once);
	 *  without one (a map with no day director) it starts after 2 s on the default day. */
	bool bMusicDayKnown = false;
	float MusicWait = 0.f;
	void UpdateMusic(float DeltaTime);

	TWeakObjectPtr<ATreeActor> Tree;
	FRandomStream Rand;
	FRandomStream StreakRand;
	TArray<FStreak> Streaks;
	EWindPhase Phase = EWindPhase::Calm;
	float PhaseTimeLeft = 10.f;
	float PhaseDuration = 10.f;
	float Strength = 0.12f;
	float GustPeak = 1.f;
	FVector Direction = FVector::ForwardVector;
	float BaseYaw = 0.f;
	float Clock = 0.f;
	int32 Day = 1;
	/** Day count the gust cycle ramps with (the day, or days on this tree). */
	int32 RampDay = 1;
	/** Negative: the old per-day force rise. */
	float ForceScale = -1.f;
	bool bExternalClock = false;
	bool bMuteCues = false;
	float SpareFloat = 0.f;
	int32 SpareInt = 0;
};
