#include "UI/EdgeVignette.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/DayDirector.h"
#include "World/WindSystem.h"
#include "World/BirdSystem.h"
#include "World/ExposureBands.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "CanvasItem.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	/** Eased levels, the bird's sweep and what was logged. One local player, so file-local; reset when the world changes. */
	struct FVignetteState
	{
		TWeakObjectPtr<const UWorld> World;
		double Clock = 0.0;
		float SampleTimer = 0.f;
		float Exposure = 0.f;
		bool bHaveExposure = false;
		/** 0 on sheltered bark, 1 on exposed bark, eased. */
		float WindShelter = 0.f;
		float BirdShelter = 0.f;
		bool bDiving = false;
		float DiveTime = 0.f;
		float AfterTime = 100.f;
		/** Seconds since the wing shadow started across (it finishes even if the dive breaks off). */
		float SweepTime = 100.f;
		/** +1: the wing shadow sweeps from the left to the right. */
		float SweepSign = 1.f;
		/** The band's build (0..1) when the dive ended, fading from there. */
		float BandAtEnd = 0.f;
		float BirdPeak = 0.f;
		EWindPhase LastPhase = EWindPhase::Calm;
		float GustPeak = 0.f;
		float EdgePeak[4] = { 0.f, 0.f, 0.f, 0.f };
	};
	FVignetteState GState;

	/** The shade: near black with a trace of warm brown, so it reads as shadow over sky and bark alike. */
	const FLinearColor Shade(0.012f, 0.010f, 0.008f, 1.f);

	float Hash01(int32 A, int32 B, int32 C)
	{
		uint32 H = (uint32)A * 73856093u ^ (uint32)B * 19349663u ^ (uint32)C * 83492791u;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return float(H & 0xFFFFFFu) / float(0xFFFFFFu);
	}

	/** The canvas blends in linear light, so black at alpha a only darkens what is seen by 1 - (1 - a)^(1/2.2) (0.36
	 *  read as about 18 % darker in the first shots). Darkness in this file is what is seen; this gives the alpha. */
	float SeenToAlpha(float Seen)
	{
		return 1.f - FMath::Pow(1.f - FMath::Clamp(Seen, 0.f, 0.98f), 2.2f);
	}

	/** Triangles with a colour per vertex (the shade, alpha per vertex), drawn translucent in one canvas item. */
	struct FShadeTris
	{
		TArray<FCanvasUVTri> Tris;

		void Tri(const FVector2D& A, float Aa, const FVector2D& B, float Ab, const FVector2D& C, float Ac)
		{
			FCanvasUVTri T;
			T.V0_Pos = A;
			T.V1_Pos = B;
			T.V2_Pos = C;
			T.V0_UV = T.V1_UV = T.V2_UV = FVector2D(0.5, 0.5);
			T.V0_Color = FLinearColor(Shade.R, Shade.G, Shade.B, SeenToAlpha(Aa));
			T.V1_Color = FLinearColor(Shade.R, Shade.G, Shade.B, SeenToAlpha(Ab));
			T.V2_Color = FLinearColor(Shade.R, Shade.G, Shade.B, SeenToAlpha(Ac));
			Tris.Add(T);
		}

		/** A quad with corners A, B, C, D in order round its edge. */
		void Quad(const FVector2D& A, float Aa, const FVector2D& B, float Ab, const FVector2D& C, float Ac, const FVector2D& D, float Ad)
		{
			if (Aa + Ab + Ac + Ad <= 0.002f) return;
			Tri(A, Aa, B, Ab, C, Ac);
			Tri(A, Aa, C, Ac, D, Ad);
		}

		void Flush(UCanvas* Canvas)
		{
			if (Tris.Num() > 0 && Canvas && Canvas->DefaultTexture)
			{
				FCanvasTriangleItem Item(Tris, Canvas->DefaultTexture->GetResource());
				Item.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Item);
			}
			Tris.Reset();
		}
	};

	/** Darkness across the band, from the edge (0) to its reach (1): soft, darkest at the edge. */
	constexpr int32 NumRings = 4;
	const float RingAt[NumRings] = { 0.f, 0.28f, 0.62f, 1.f };
	const float RingAlpha[NumRings] = { 1.f, 0.55f, 0.17f, 0.f };

	/**
	 * A soft band along one screen edge. Origin is where the edge starts, Along runs along it (Len pixels), In points into
	 * the screen. Each row reaches in by its own amount and drifts slowly (Streaky 0: a plain band, 1: streaked).
	 * Streaks: dark strips running in from the edge (the way the wind blows on screen), each fading in and out.
	 */
	void DrawEdgeBand(FShadeTris& T, const FVector2D& Origin, const FVector2D& Along, const FVector2D& In, float Len, float Depth,
		float Alpha, float Streaky, int32 EdgeId, double Clock, int32 NumStreaks, float StreakAlpha, float StreakSpeed, float Scale)
	{
		if (Depth < 1.f || (Alpha <= 0.002f && StreakAlpha <= 0.002f)) return;
		auto P = [&](double S, double Dd) { return Origin + Along * S + In * Dd; };
		if (Alpha > 0.002f)
		{
			constexpr int32 Rows = 64;
			float PrevS = 0.f, PrevReach = 0.f, PrevA = 0.f;
			for (int32 i = 0; i <= Rows; ++i)
			{
				const float X = float(i) / Rows;
				const float S = Len * X;
				// Two slow waves along the edge, drifting in opposite directions: soft streaks that never repeat exactly.
				const float Wave = 0.5f + 0.27f * FMath::Sin(X * 37.f + (float)Clock * 0.9f + EdgeId * 1.7f)
					+ 0.23f * FMath::Sin(X * 15.f - (float)Clock * 0.55f + EdgeId * 3.1f);
				const float Reach = Depth * FMath::Lerp(1.f, 0.55f + 0.6f * Wave, Streaky);
				const float A = Alpha * FMath::Lerp(1.f, 0.62f + 0.38f * Wave, Streaky);
				if (i > 0)
				{
					for (int32 r = 0; r + 1 < NumRings; ++r)
					{
						T.Quad(P(PrevS, PrevReach * RingAt[r]), PrevA * RingAlpha[r], P(S, Reach * RingAt[r]), A * RingAlpha[r],
							P(S, Reach * RingAt[r + 1]), A * RingAlpha[r + 1], P(PrevS, PrevReach * RingAt[r + 1]), PrevA * RingAlpha[r + 1]);
					}
				}
				PrevS = S;
				PrevReach = Reach;
				PrevA = A;
			}
		}
		if (StreakAlpha <= 0.002f) return;
		const float Travel = Depth * 1.3f;
		for (int32 k = 0; k < NumStreaks; ++k)
		{
			const float Speed = FMath::Max(StreakSpeed, 0.05f) * (0.7f + 0.6f * Hash01(k, EdgeId, 7));
			const double Phase = Clock * Speed + Hash01(k, EdgeId, 3);
			const int32 Cycle = FMath::FloorToInt(Phase);
			const float U = float(Phase - Cycle);
			const float S = Len * (0.02f + 0.96f * Hash01(k, Cycle, EdgeId + 31));
			const float StreakLen = Depth * (0.45f + 0.5f * Hash01(k, Cycle, EdgeId + 11));
			const float Head = U * (Travel + StreakLen);
			const float Tail = FMath::Max(0.f, Head - StreakLen);
			const float A = StreakAlpha * FMath::Sin(PI * U) * (0.6f + 0.4f * Hash01(k, Cycle, 5))
				* (1.f - FMath::SmoothStep(0.45f * Travel, Travel, Tail + 0.5f * (Head - Tail)));
			if (A <= 0.002f || Head - Tail < 1.f) continue;
			// A dark core with soft sides and ends: 4 x 4 points, fading in from the tail and out at the head.
			const float Half = (3.f + 5.f * Hash01(k, Cycle, 9)) * Scale;
			const float AlongAt[4] = { Tail, Tail + 0.25f * (Head - Tail), Tail + 0.7f * (Head - Tail), Head };
			const float AlongA[4] = { 0.f, 1.f, 1.f, 0.f };
			const float AcrossAt[4] = { -Half, -0.35f * Half, 0.35f * Half, Half };
			const float AcrossA[4] = { 0.f, 1.f, 1.f, 0.f };
			for (int32 a = 0; a < 3; ++a)
			{
				for (int32 c = 0; c < 3; ++c)
				{
					auto Q = [&](int32 i, int32 j) { return P(S, AlongAt[i]) + Along * AcrossAt[j]; };
					auto Qa = [&](int32 i, int32 j) { return A * AlongA[i] * AcrossA[j]; };
					T.Quad(Q(a, c), Qa(a, c), Q(a + 1, c), Qa(a + 1, c), Q(a + 1, c + 1), Qa(a + 1, c + 1), Q(a, c + 1), Qa(a, c + 1));
				}
			}
		}
	}

	/** A soft dark wing shadow across the top edge: a swept-back wing shape centred at CX, blurred at its rim. */
	void DrawWingShadow(FShadeTris& T, float CX, float W, float H, float Alpha, float SweepSign)
	{
		if (Alpha <= 0.002f) return;
		constexpr int32 Segs = 32;
		const float Span = 0.6f * W, Y0 = 0.06f * H, Thick = 0.13f * H, Soft = 0.07f * H, Back = 0.1f * W;
		FVector2D PrevC;
		float PrevTh = 0.f, PrevA = 0.f;
		for (int32 i = 0; i <= Segs; ++i)
		{
			const float U = -1.f + 2.f * float(i) / Segs;
			const float AU = FMath::Abs(U);
			// The tips trail behind the motion and dip a little; the wing thins and fades toward them.
			const FVector2D C(CX + U * 0.5f * Span - SweepSign * Back * FMath::Pow(AU, 1.6f), Y0 + 0.02f * H * AU);
			const float Th = Thick * (1.f - 0.8f * U * U);
			const float A = Alpha * FMath::Pow(FMath::Max(1.f - U * U, 0.f), 0.35f);
			if (i > 0)
			{
				const FVector2D Up0(0.f, -0.5f * PrevTh), Up1(0.f, -0.5f * Th), S0(0.f, Soft), S1(0.f, Soft);
				T.Quad(PrevC + Up0, PrevA, C + Up1, A, C - Up1, A, PrevC - Up0, PrevA);
				T.Quad(PrevC + Up0 - S0, 0.f, C + Up1 - S1, 0.f, C + Up1, A, PrevC + Up0, PrevA);
				T.Quad(PrevC - Up0, PrevA, C - Up1, A, C - Up1 + S1, 0.f, PrevC - Up0 + S0, 0.f);
			}
			PrevC = C;
			PrevTh = Th;
			PrevA = A;
		}
	}

	/** How far the gust has come for the warning: building over the warning to WarnShare, then to 1 as it rises, gone as it falls. */
	float WindBuild(const AWindSystem* Wind, float WarnShare)
	{
		const float T = 1.f - FMath::Clamp(Wind->GetPhaseTimeLeft() / FMath::Max(Wind->GetPhaseDuration(), 0.01f), 0.f, 1.f);
		float Build = 0.f;
		switch (Wind->GetPhase())
		{
		case EWindPhase::Calm: Build = 0.f; break;
		case EWindPhase::Warning: Build = WarnShare * FMath::SmoothStep(0.f, 1.f, T); break;
		case EWindPhase::Rising: Build = FMath::Lerp(WarnShare, 1.f, FMath::SmoothStep(0.f, 1.f, T)); break;
		case EWindPhase::Holding: Build = 1.f; break;
		case EWindPhase::Falling: Build = 1.f - FMath::SmoothStep(0.f, 1.f, T); break;
		}
		return Build * FMath::Clamp(Wind->GetGustPeak(), 0.f, 1.f);
	}

	const TCHAR* EdgeName(int32 E)
	{
		static const TCHAR* Names[4] = { TEXT("left"), TEXT("right"), TEXT("top"), TEXT("bottom") };
		return Names[FMath::Clamp(E, 0, 3)];
	}
}

void LeafVignette::Draw(UCanvas* Canvas, const APlayerController* PC, const AAntPawn* Ant, const ADayDirector* D, float Strength)
{
	const UWorld* World = Ant ? Ant->GetWorld() : nullptr;
	if (!World || !Canvas) return;
	if (GState.World.Get() != World)
	{
		GState = FVignetteState();
		GState.World = World;
	}
	const AWindSystem* Wind = AWindSystem::Get(Ant);
	const UAntMovementComponent* M = Ant->GetAntMovement();
	const bool bOn = Wind && Wind->Tuning.bVignette && Strength > 0.f && M && PC && PC->PlayerCameraManager && D
		&& D->GetPhase() == EDayPhase::Shift && !Wind->AreCuesMuted();
	if (!bOn)
	{
		GState.bDiving = false;
		GState.AfterTime = 100.f;
		GState.SweepTime = 100.f;
		GState.LastPhase = Wind ? Wind->GetPhase() : EWindPhase::Calm;
		return;
	}
	const FWindTuning& Tu = Wind->Tuning;
	const float Dt = FMath::Min(World->GetDeltaSeconds(), 0.1f);
	GState.Clock += Dt;

	// The ant's exposure, five times a second (a march through the field), and how much of each warning it lets through.
	GState.SampleTimer -= Dt;
	if (GState.SampleTimer <= 0.f || !GState.bHaveExposure)
	{
		GState.SampleTimer = 0.2f;
		GState.Exposure = Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal());
		if (!GState.bHaveExposure)
		{
			GState.WindShelter = FMath::SmoothStep(LeafExposure::ShelteredBelow - 0.05f, LeafExposure::ShelteredBelow + 0.25f, GState.Exposure);
			GState.BirdShelter = FMath::SmoothStep(LeafExposure::PartlyBelow - 0.15f, LeafExposure::PartlyBelow, GState.Exposure);
		}
		GState.bHaveExposure = true;
	}
	// Wind: nothing on the HUD's sheltered (green) bark, full from about the middle of amber. Bird: its pass misses out of
	// the exposed band, so its warning fades as the ant leaves the red.
	GState.WindShelter = FMath::FInterpTo(GState.WindShelter,
		FMath::SmoothStep(LeafExposure::ShelteredBelow - 0.05f, LeafExposure::ShelteredBelow + 0.25f, GState.Exposure), Dt, 4.f);
	GState.BirdShelter = FMath::FInterpTo(GState.BirdShelter,
		FMath::SmoothStep(LeafExposure::PartlyBelow - 0.15f, LeafExposure::PartlyBelow, GState.Exposure), Dt, 4.f);

	const float W = Canvas->ClipX, H = Canvas->ClipY, Scale = H / 1080.f;
	const FRotationMatrix CamM(PC->PlayerCameraManager->GetCameraRotation());
	const FVector CamRight = CamM.GetUnitAxis(EAxis::Y), CamUp = CamM.GetUnitAxis(EAxis::Z);
	FShadeTris Tris;

	// ---- Wind ----
	const float Build = WindBuild(Wind, FMath::Clamp(Tu.VignetteWarnShare, 0.f, 1.f));
	const float WindLevel = Build * GState.WindShelter * FMath::Clamp(Strength, 0.f, 1.f);
	// Where the wind comes from on screen (x right, y up): that edge darkens. Wind along the view gives every edge
	// VignetteAlongShare, a faint frame.
	const FVector From = -Wind->GetDirection();
	const float Fx = (float)FVector::DotProduct(From, CamRight), Fy = (float)FVector::DotProduct(From, CamUp);
	const float Across = FMath::Sqrt(Fx * Fx + Fy * Fy);
	const float DirShare = FMath::SmoothStep(0.15f, 0.6f, Across);
	const float Nx = Across > 1e-3f ? Fx / Across : 0.f, Ny = Across > 1e-3f ? Fy / Across : 0.f;
	const float Facing[4] = { FMath::Max(-Nx, 0.f), FMath::Max(Nx, 0.f), FMath::Max(Ny, 0.f), FMath::Max(-Ny, 0.f) };
	float EdgeAlpha[4] = { 0.f, 0.f, 0.f, 0.f };
	if (WindLevel > 0.002f)
	{
		const float Depth = Tu.VignetteWindDepth * H * (0.5f + 0.5f * Build);
		// Left, right, top, bottom: origin, along, in, length.
		const FVector2D Origins[4] = { FVector2D(0, 0), FVector2D(W, 0), FVector2D(0, 0), FVector2D(0, H) };
		const FVector2D Alongs[4] = { FVector2D(0, 1), FVector2D(0, 1), FVector2D(1, 0), FVector2D(1, 0) };
		const FVector2D Ins[4] = { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) };
		const float Lens[4] = { H, H, W, W };
		for (int32 e = 0; e < 4; ++e)
		{
			const float Wt = FMath::Lerp(FMath::Clamp(Tu.VignetteAlongShare, 0.f, 1.f), FMath::Pow(Facing[e], 1.5f), DirShare);
			EdgeAlpha[e] = Tu.VignetteWindAlpha * WindLevel * Wt;
			if (EdgeAlpha[e] <= 0.002f) continue;
			DrawEdgeBand(Tris, Origins[e], Alongs[e], Ins[e], Lens[e], Depth, EdgeAlpha[e], 1.f, e, GState.Clock,
				FMath::Max(Tu.VignetteStreaks, 0), Tu.VignetteStreakAlpha * WindLevel * Wt, Tu.VignetteStreakSpeed, Scale);
		}
	}
	// The log: which edge warns as the gust's warning starts, and how dark it got at the gust.
	const EWindPhase Phase = Wind->GetPhase();
	if (Phase != GState.LastPhase)
	{
		if (Phase == EWindPhase::Warning)
		{
			int32 Best = 0;
			for (int32 e = 1; e < 4; ++e) if (Facing[e] > Facing[Best]) Best = e;
			UE_LOG(LogLeafline, Log, TEXT("Vignette: gust warning, the %s edge darkens (wind across the view %.2f, %s), exposure %.2f, shelter scale %.2f, strength %.2f"),
				DirShare > 0.5f ? EdgeName(Best) : TEXT("whole"), Across, DirShare > 0.5f ? TEXT("from that side") : TEXT("along the view: a faint frame"),
				GState.Exposure, GState.WindShelter, Strength);
			GState.GustPeak = 0.f;
			for (float& P : GState.EdgePeak) P = 0.f;
		}
		else if (Phase == EWindPhase::Falling)
		{
			UE_LOG(LogLeafline, Log, TEXT("Vignette: the gust's edge darkness peaked at %.2f (left %.2f, right %.2f, top %.2f, bottom %.2f), exposure %.2f"),
				GState.GustPeak, GState.EdgePeak[0], GState.EdgePeak[1], GState.EdgePeak[2], GState.EdgePeak[3], GState.Exposure);
		}
		GState.LastPhase = Phase;
	}
	for (int32 e = 0; e < 4; ++e)
	{
		GState.EdgePeak[e] = FMath::Max(GState.EdgePeak[e], EdgeAlpha[e]);
		GState.GustPeak = FMath::Max(GState.GustPeak, EdgeAlpha[e]);
	}

	// ---- Bird ----
	const ABirdSystem* Bird = ABirdSystem::Get(Ant);
	const bool bDivingNow = Bird && Bird->IsDivingAt(Ant);
	const float WarnSeconds = Bird ? FMath::Max(Bird->Tuning.WarnSeconds, 0.5f) : 2.5f;
	if (bDivingNow && !GState.bDiving)
	{
		// The shadow comes from the bird's side of the screen.
		const FVector ToBird = Bird->GetVisiblePosition() - PC->PlayerCameraManager->GetCameraLocation();
		GState.SweepSign = FVector::DotProduct(ToBird, CamRight) > 0.0 ? -1.f : 1.f;
		GState.DiveTime = 0.f;
		GState.AfterTime = 100.f;
		GState.SweepTime = 0.f;
		GState.BirdPeak = 0.f;
		UE_LOG(LogLeafline, Log, TEXT("Vignette: the bird dives at the controlled ant; its wing shadow sweeps the top edge from the %s (exposure %.2f, bird scale %.2f, strength %.2f)"),
			GState.SweepSign > 0.f ? TEXT("left") : TEXT("right"), GState.Exposure, GState.BirdShelter, Strength);
	}
	else if (!bDivingNow && GState.bDiving)
	{
		GState.BandAtEnd = FMath::SmoothStep(0.f, 1.f, GState.DiveTime / WarnSeconds);
		GState.AfterTime = 0.f;
		UE_LOG(LogLeafline, Log, TEXT("Vignette: the bird's dive is over after %.1f s (darkest %.2f, exposure %.2f)"), GState.DiveTime, GState.BirdPeak, GState.Exposure);
	}
	GState.bDiving = bDivingNow;
	if (bDivingNow) GState.DiveTime += Dt;
	else GState.AfterTime += Dt;
	GState.SweepTime += Dt;
	const float BirdScale = GState.BirdShelter * FMath::Clamp(Strength, 0.f, 1.f);
	const float BandBuild = bDivingNow ? FMath::SmoothStep(0.f, 1.f, GState.DiveTime / WarnSeconds)
		: GState.BandAtEnd * (1.f - FMath::SmoothStep(0.f, 0.8f, GState.AfterTime));
	const float BandAlpha = Tu.VignetteBirdBand * BandBuild * BirdScale;
	if (BandAlpha > 0.002f)
	{
		DrawEdgeBand(Tris, FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1), W, Tu.VignetteBirdDepth * H, BandAlpha, 0.3f, 7, GState.Clock,
			0, 0.f, 0.f, Scale);
	}
	const float SweepT = GState.SweepTime / FMath::Max(Tu.VignetteBirdSweep, 0.1f);
	float SweepAlpha = 0.f;
	if (SweepT < 1.f)
	{
		SweepAlpha = Tu.VignetteBirdAlpha * BirdScale * FMath::Sqrt(FMath::Max(FMath::Sin(PI * SweepT), 0.f));
		const float CX = GState.SweepSign > 0.f ? FMath::Lerp(-0.35f * W, 1.35f * W, SweepT) : FMath::Lerp(1.35f * W, -0.35f * W, SweepT);
		DrawWingShadow(Tris, CX, W, H, SweepAlpha, GState.SweepSign);
	}
	GState.BirdPeak = FMath::Max(GState.BirdPeak, FMath::Max(BandAlpha, SweepAlpha));

	Tris.Flush(Canvas);
}
