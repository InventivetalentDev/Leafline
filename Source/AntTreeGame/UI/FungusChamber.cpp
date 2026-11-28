#include "UI/FungusChamber.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "CanvasItem.h"

namespace
{
	// Colours (as the HUD's other canvas colours). Soil like the nest's, the cavities near black, the fungus a pale cream.
	const FLinearColor Soil(0.052f, 0.036f, 0.022f, 0.94f);
	const FLinearColor SoilBand(0.075f, 0.052f, 0.032f, 0.55f);
	const FLinearColor Topsoil(0.03f, 0.022f, 0.014f, 0.96f);
	const FLinearColor Pebble(0.11f, 0.085f, 0.06f, 0.7f);
	const FLinearColor Rim(0.13f, 0.092f, 0.058f, 0.95f);
	const FLinearColor Cavity(0.012f, 0.009f, 0.006f, 0.97f);
	const FLinearColor Fungus(0.80f, 0.76f, 0.62f, 0.95f);
	const FLinearColor FungusShade(0.62f, 0.58f, 0.46f, 0.95f);
	const FLinearColor FungusDot(0.93f, 0.90f, 0.78f, 0.95f);
	const FLinearColor LeafBit(0.30f, 0.48f, 0.16f, 0.95f);
	// Behind the panel the fungus is this much as opaque, so the list's text keeps its contrast.
	constexpr float BehindPanel = 0.4f;

	struct FTris
	{
		TArray<FCanvasUVTri> T;
		void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Col)
		{
			FCanvasUVTri X;
			X.V0_Pos = A;
			X.V1_Pos = B;
			X.V2_Pos = C;
			X.V0_Color = X.V1_Color = X.V2_Color = Col;
			T.Add(X);
		}
		void Quad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& Col)
		{
			Tri(A, B, C, Col);
			Tri(A, C, D, Col);
		}
		void Ellipse(const FVector2D& C, float RX, float RY, const FLinearColor& Col, int32 Segs = 20)
		{
			for (int32 i = 0; i < Segs; ++i)
			{
				const float A0 = 2.f * PI * i / Segs, A1 = 2.f * PI * (i + 1) / Segs;
				Tri(C, C + FVector2D(RX * FMath::Cos(A0), RY * FMath::Sin(A0)), C + FVector2D(RX * FMath::Cos(A1), RY * FMath::Sin(A1)), Col);
			}
		}
		/** A thick polyline: one quad per segment, round joints. */
		void Path(const TArray<FVector2D>& P, float Width, const FLinearColor& Col)
		{
			for (int32 i = 0; i + 1 < P.Num(); ++i)
			{
				const FVector2D D = (P[i + 1] - P[i]).GetSafeNormal();
				const FVector2D N(-D.Y * Width * 0.5f, D.X * Width * 0.5f);
				Quad(P[i] + N, P[i + 1] + N, P[i + 1] - N, P[i] - N, Col);
				Ellipse(P[i + 1], Width * 0.5f, Width * 0.5f, Col, 12);
			}
		}
		void Flush(UCanvas* Canvas)
		{
			if (T.Num() > 0 && Canvas && Canvas->DefaultTexture)
			{
				FCanvasTriangleItem Item(T, Canvas->DefaultTexture->GetResource());
				Item.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Item);
			}
			T.Reset();
		}
	};

	/** A chamber: a superellipse |x/A|^4 + |y/B|^2.4 = 1, flat-floored and wide. */
	struct FChamber
	{
		FVector2D C;
		float A = 0.f, B = 0.f;
		/** Half height of the cavity at x (0 outside it). */
		float HalfAt(float X) const
		{
			const float U = FMath::Abs(X - C.X) / FMath::Max(A, 1.f);
			return U >= 1.f ? 0.f : B * FMath::Pow(1.f - FMath::Pow(U, 4.f), 1.f / 2.4f);
		}
		bool Inside(const FVector2D& P, float Grow) const
		{
			const float U = FMath::Abs(P.X - C.X) / (A * Grow), V = FMath::Abs(P.Y - C.Y) / (B * Grow);
			return FMath::Pow(U, 4.f) + FMath::Pow(V, 2.4f) < 1.f;
		}
		void Outline(FTris& Out, float Grow, const FLinearColor& Col) const
		{
			constexpr int32 Segs = 72;
			for (int32 i = 0; i < Segs; ++i)
			{
				auto At = [&](int32 k)
				{
					const float T = 2.f * PI * k / Segs, Cs = FMath::Cos(T), Sn = FMath::Sin(T);
					return C + FVector2D(Grow * A * FMath::Sign(Cs) * FMath::Pow(FMath::Abs(Cs), 0.5f), Grow * B * FMath::Sign(Sn) * FMath::Pow(FMath::Abs(Sn), 2.f / 2.4f));
				};
				Out.Tri(C, At(i), At(i + 1), Col);
			}
		}
	};

	float Hash(int32 I) { return FMath::Frac(FMath::Sin(I * 12.9898f + 78.233f) * 43758.5453f); }

	/** Fungus filling the chamber from its floor to Fill of its height, with a lumpy top; faint between PanelX0 and PanelX1. */
	void FillChamber(FTris& Body, FTris& Dots, const FChamber& Ch, float Fill, float PanelX0, float PanelX1, float Scale, int32 Seed)
	{
		if (Fill <= 0.f) return;
		const int32 Cols = FMath::Clamp(FMath::RoundToInt(2.f * Ch.A / (6.f * FMath::Max(Scale, 0.3f))), 12, 240);
		const float Inset = 3.f * Scale, Floor = Ch.C.Y + Ch.B, Level = Floor - Fill * 2.f * Ch.B * 0.94f;
		const float Bump = FMath::Min(0.05f * Ch.B, 14.f * Scale);
		auto TopAt = [&](float X)
		{
			const float L = Level + Bump * (0.6f * FMath::Sin(X * 0.031f / Scale + Seed) + 0.4f * FMath::Sin(X * 0.083f / Scale + 2.f * Seed));
			return FMath::Max(L, Ch.C.Y - Ch.HalfAt(X) + Inset);
		};
		for (int32 i = 0; i < Cols; ++i)
		{
			const float X0 = Ch.C.X - Ch.A + 2.f * Ch.A * i / Cols, X1 = Ch.C.X - Ch.A + 2.f * Ch.A * (i + 1) / Cols;
			const float B0 = Ch.C.Y + Ch.HalfAt(X0) - Inset, B1 = Ch.C.Y + Ch.HalfAt(X1) - Inset;
			const float T0 = FMath::Min(TopAt(X0), B0), T1 = FMath::Min(TopAt(X1), B1);
			if (B0 - T0 < 0.5f && B1 - T1 < 0.5f) continue;
			const float XM = 0.5f * (X0 + X1);
			const float A = XM > PanelX0 && XM < PanelX1 ? BehindPanel : 1.f;
			FLinearColor Top = Fungus, Low = FungusShade;
			Top.A *= A;
			Low.A *= A;
			// The upper part lighter, the lower darker (older, more worked fungus).
			const float S0 = FMath::Lerp(T0, B0, 0.45f), S1 = FMath::Lerp(T1, B1, 0.45f);
			Body.Quad(FVector2D(X0, T0), FVector2D(X1, T1), FVector2D(X1, S1), FVector2D(X0, S0), Top);
			Body.Quad(FVector2D(X0, S0), FVector2D(X1, S1), FVector2D(X1, B1), FVector2D(X0, B0), Low);
			// Swollen tips along the top (the garden's food bodies) and the odd fresh leaf bit laid on it.
			if (Hash(Seed * 1000 + i) < 0.55f && B0 - T0 > 6.f * Scale)
			{
				FLinearColor Dot = Hash(Seed * 1000 + i + 500) < 0.12f ? LeafBit : FungusDot;
				Dot.A *= A;
				const float R = (2.f + 2.5f * Hash(Seed * 77 + i)) * Scale;
				Dots.Ellipse(FVector2D(XM, T0 + R * 0.6f + (B0 - T0) * 0.15f * Hash(Seed * 31 + i)), R, R * 0.8f, Dot, 10);
			}
		}
	}
}

namespace LeafFungus
{
	void Draw(UCanvas* Canvas, const FVector2D& PanelMin, const FVector2D& PanelMax, float Fill, int32 Reached, float Scale)
	{
		if (!Canvas) return;
		const float W = Canvas->ClipX, H = Canvas->ClipY, CX = 0.5f * W;
		const float PanelHalf = FMath::Max(PanelMax.X - CX, CX - PanelMin.X);
		const float Margin = FMath::Max(0.f, CX - PanelHalf);
		FTris Back, Mid, Front, Dots;

		// The soil, from just above the panel's top to the bottom of the screen; the world shows above it.
		const float SurfY = FMath::Max(0.03f * H, PanelMin.Y - 6.f * Scale);
		Back.Quad(FVector2D(0.f, SurfY), FVector2D(W, SurfY), FVector2D(W, H), FVector2D(0.f, H), Soil);
		Back.Quad(FVector2D(0.f, SurfY - 4.f * Scale), FVector2D(W, SurfY - 4.f * Scale), FVector2D(W, SurfY + 10.f * Scale), FVector2D(0.f, SurfY + 10.f * Scale), Topsoil);
		// Faint strata: wavy bands across.
		for (int32 b = 0; b < 4; ++b)
		{
			const float Y = SurfY + (H - SurfY) * (0.18f + 0.22f * b), Th = (10.f + 6.f * Hash(b)) * Scale;
			constexpr int32 Steps = 32;
			for (int32 s = 0; s < Steps; ++s)
			{
				const float X0 = W * s / Steps, X1 = W * (s + 1) / Steps;
				const float Y0 = Y + 9.f * Scale * FMath::Sin(X0 / W * 7.f + b * 1.7f), Y1 = Y + 9.f * Scale * FMath::Sin(X1 / W * 7.f + b * 1.7f);
				Back.Quad(FVector2D(X0, Y0), FVector2D(X1, Y1), FVector2D(X1, Y1 + Th), FVector2D(X0, Y0 + Th), SoilBand);
			}
		}

		// The main chamber, wider than the panel so both of its ends (and its fill) show in the margins.
		FChamber Main;
		Main.C = FVector2D(CX, 0.5f * (SurfY + H) + 0.02f * H);
		Main.A = FMath::Min(PanelHalf + 0.55f * Margin, 0.49f * W);
		Main.B = 0.31f * H;
		// Small full chambers, one per milestone reached: low left, low right, high right (in the margins).
		const float RA = FMath::Min(0.36f * Margin, 0.11f * H), RB = FMath::Min(0.5f * RA, 0.055f * H);
		const FVector2D SmallAt[3] = { FVector2D(0.5f * Margin, 0.885f * H), FVector2D(W - 0.5f * Margin, 0.885f * H), FVector2D(W - 0.5f * Margin, SurfY + 0.11f * H) };
		const int32 NumSmall = RA > 12.f * Scale ? FMath::Clamp(Reached, 0, 3) : 0;

		// Pebbles in the soil, never inside a chamber.
		for (int32 k = 0; k < 90; ++k)
		{
			const FVector2D P(W * Hash(k * 3 + 1), SurfY + 14.f * Scale + (H - SurfY) * Hash(k * 3 + 2));
			if (Main.Inside(P, 1.12f)) continue;
			const float R = (2.5f + 5.f * Hash(k * 3 + 3)) * Scale;
			Back.Ellipse(P, R, R * 0.7f, Pebble, 8);
		}

		// Tunnels: the entrance mound at the surface down to the main chamber's left end, and one to each small chamber.
		const float TW = FMath::Max(0.022f * H, 8.f);
		const float EntX = FMath::Max(0.45f * Margin, 0.06f * W);
		Mid.Ellipse(FVector2D(EntX, SurfY), 0.05f * W, 0.03f * H, Topsoil, 24);
		TArray<FVector2D> Down = { FVector2D(EntX, SurfY - 0.012f * H), FVector2D(EntX + 0.15f * Margin, SurfY + 0.10f * H),
			FVector2D(EntX + 0.05f * Margin, Main.C.Y - 0.55f * Main.B), FVector2D(Main.C.X - Main.A + 0.12f * Main.A, Main.C.Y - 0.2f * Main.B) };
		Mid.Path(Down, TW, Rim);
		TArray<FVector2D> Inner = Down;
		Mid.Path(Inner, TW * 0.6f, Cavity);
		for (int32 s = 0; s < NumSmall; ++s)
		{
			const FVector2D To(FMath::Clamp(SmallAt[s].X, Main.C.X - 0.8f * Main.A, Main.C.X + 0.8f * Main.A), Main.C.Y + (SmallAt[s].Y > Main.C.Y ? 0.5f : -0.5f) * Main.B);
			const TArray<FVector2D> Link = { SmallAt[s], To };
			Mid.Path(Link, TW, Rim);
			Mid.Path(Link, TW * 0.6f, Cavity);
		}

		// Chambers: a lighter rim, the dark cavity, then the fungus.
		Main.Outline(Front, 1.f + 6.f * Scale / Main.B, Rim);
		Main.Outline(Front, 1.f, Cavity);
		TArray<FChamber> Smalls;
		for (int32 s = 0; s < NumSmall; ++s)
		{
			FChamber Ch;
			Ch.C = SmallAt[s];
			Ch.A = RA;
			Ch.B = RB;
			Ch.Outline(Front, 1.f + 5.f * Scale / RB, Rim);
			Ch.Outline(Front, 1.f, Cavity);
			Smalls.Add(Ch);
		}
		FTris Body;
		FillChamber(Body, Dots, Main, FMath::Clamp(Fill, 0.f, 1.f), PanelMin.X, PanelMax.X, Scale, 3);
		for (int32 s = 0; s < Smalls.Num(); ++s) FillChamber(Body, Dots, Smalls[s], 0.9f, PanelMin.X, PanelMax.X, Scale, 11 + s);

		Back.Flush(Canvas);
		Mid.Flush(Canvas);
		Front.Flush(Canvas);
		Body.Flush(Canvas);
		Dots.Flush(Canvas);
	}
}
