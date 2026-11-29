#include "UI/NestArt.h"
#include "UI/Skin.h"
#include "AntTreeGame.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/**
	 * The layout, in pixels of NestBg_Center (2560 x 1440), copied from Codex's Art/UI/nest-art/layout.json (draw order and
	 * rules in the README beside it). Keep the two in step when the art changes.
	 */
	struct FLayout
	{
		FVector2D CenterSize = FVector2D(2560.f, 1440.f);
		// card_rect: the card's outer rectangle the art was drawn around (DrawPanel's rectangle, padding included).
		FBox2D Card = FBox2D(FVector2D(512.f, 168.f), FVector2D(512.f + 1536.f, 168.f + 1104.f));
		// The frame: nine-slice margins (frame image pixels, drawn at the art's scale) and outsets beyond the card.
		int32 SliceL = 237, SliceT = 203, SliceR = 231, SliceB = 193;
		float OutL = 56.f, OutT = 28.f, OutR = 42.f, OutB = 52.f;
		// The garden sprite's rectangle; the crop line rises from FloorY (empty) to FullY (full); the surface strip's row
		// SurfaceBaseline sits on the crop line.
		FBox2D Garden = FBox2D(FVector2D(2080.f, 395.f), FVector2D(2080.f + 424.f, 395.f + 760.f));
		float FloorY = 1138.f, FullY = 454.f, SurfaceBaseline = 26.f;
		// The milestone overlays, in reached order (top to bottom).
		FBox2D Milestones[3] = {
			FBox2D(FVector2D(78.f, 423.f), FVector2D(78.f + 320.f, 423.f + 176.f)),
			FBox2D(FVector2D(44.f, 732.f), FVector2D(44.f + 300.f, 732.f + 165.f)),
			FBox2D(FVector2D(99.f, 1001.f), FVector2D(99.f + 340.f, 1001.f + 187.f)),
		};
		// The side strip's rows repeated above (0..63) and below (1376..1439) the image.
		float PatchH = 64.f;
	};
	const FLayout NestLayout;

	struct FLoaded
	{
		UTexture2D* Tex = nullptr;
		FImage Pixels; // BGRA8, kept for the garden and its surface (the crest's mask)
	};

	const FLoaded* Load(const TCHAR* Name, bool bWrapX, bool bKeepPixels)
	{
		static TMap<FString, FLoaded> Cache;
		if (const FLoaded* Found = Cache.Find(Name)) return Found->Tex ? Found : nullptr;
		FLoaded& Out = Cache.Add(Name);
		TArray<uint8> Bytes;
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/UIRaw"), FString(Name) + TEXT(".pngraw"));
		if (FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) Out.Tex = FImageUtils::ImportBufferAsTexture2D(Bytes);
		if (!Out.Tex)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Nest art: %s could not be loaded from %s; the nest screen keeps its drawn chamber"), Name, *Path);
			return nullptr;
		}
		Out.Tex->Filter = TF_Bilinear;
		Out.Tex->AddressX = bWrapX ? TA_Wrap : TA_Clamp;
		Out.Tex->AddressY = TA_Clamp;
		Out.Tex->UpdateResource();
		Out.Tex->AddToRoot();
		if (bKeepPixels && FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Out.Pixels)) Out.Pixels.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		UE_LOG(LogLeafline, Log, TEXT("Nest art: %s loaded (%d x %d)"), Name, Out.Tex->GetSizeX(), Out.Tex->GetSizeY());
		return &Out;
	}

	const FLoaded* Center() { return Load(TEXT("NestBg_Center"), false, false); }
	const FLoaded* Side() { return Load(TEXT("NestBg_Side"), true, false); }
	const FLoaded* Frame() { return Load(TEXT("NestCard_Frame"), false, false); }
	const FLoaded* GardenFill() { return Load(TEXT("NestGarden_Fill"), false, true); }
	const FLoaded* GardenSurface() { return Load(TEXT("NestGarden_Surface"), false, true); }
	const FLoaded* Milestone() { return Load(TEXT("NestMilestone"), false, false); }

	/**
	 * Art pixels to screen: the art's card centre on the live card's centre, one uniform scale, the smaller of the live
	 * card's width over the art card's and the viewport's width over the centre image's (so the garden fits at 16:10).
	 */
	struct FMap
	{
		float S = 1.f;
		FVector2D O = FVector2D::ZeroVector;
		FMap(const FVector2D& CardMin, const FVector2D& CardMax, float ViewW)
		{
			S = FMath::Min((CardMax.X - CardMin.X) / NestLayout.Card.GetSize().X, ViewW / NestLayout.CenterSize.X);
			O = 0.5f * (CardMin + CardMax) - NestLayout.Card.GetCenter() * S;
		}
		FVector2D operator()(const FVector2D& Art) const { return O + Art * S; }
	};

	void Tile(UCanvas* Canvas, UTexture2D* Tex, const FVector2D& Pos, const FVector2D& Size, const FVector2D& UV0, const FVector2D& UV1)
	{
		if (!Tex || Size.X < 0.5f || Size.Y < 0.5f) return;
		FCanvasTileItem Item(Pos, Tex->GetResource(), Size, UV0, UV1, FLinearColor::White);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}

	/**
	 * The surface strip with its alpha multiplied by the uncropped garden's alpha where it lies (the README's crest rule),
	 * so the scallops follow the chamber walls. Rebuilt only when the crop row changes.
	 */
	UTexture2D* MaskedSurface(int32 CropRow)
	{
		static UTexture2D* Tex = nullptr;
		static int32 BuiltRow = INT_MIN;
		const FLoaded* G = GardenFill();
		const FLoaded* Sf = GardenSurface();
		if (!G || !Sf) return nullptr;
		const FImage& GP = G->Pixels;
		const FImage& SP = Sf->Pixels;
		if (SP.SizeX <= 0 || GP.SizeX <= 0 || SP.Format != ERawImageFormat::BGRA8 || GP.Format != ERawImageFormat::BGRA8) return Sf->Tex; // unmasked
		if (Tex && BuiltRow == CropRow) return Tex;
		if (!Tex)
		{
			Tex = UTexture2D::CreateTransient(SP.SizeX, SP.SizeY, PF_B8G8R8A8);
			if (!Tex) return Sf->Tex;
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = Tex->AddressY = TA_Clamp;
			Tex->SRGB = true;
			Tex->AddToRoot();
		}
		TArray<FColor> Out;
		Out.SetNumUninitialized(SP.SizeX * SP.SizeY);
		const TArrayView64<const FColor> S = SP.AsBGRA8(), Gd = GP.AsBGRA8();
		const int32 Top = CropRow - FMath::RoundToInt(NestLayout.SurfaceBaseline); // garden row of the strip's first row
		for (int32 y = 0; y < SP.SizeY; ++y)
		{
			const int32 GY = Top + y;
			for (int32 x = 0; x < SP.SizeX; ++x)
			{
				FColor C = S[y * SP.SizeX + x];
				const uint8 GA = GY >= 0 && GY < GP.SizeY && x < GP.SizeX ? Gd[GY * GP.SizeX + x].A : 0;
				C.A = uint8((int32(C.A) * GA + 127) / 255);
				Out[y * SP.SizeX + x] = C;
			}
		}
		void* Mip = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Mip, Out.GetData(), Out.Num() * sizeof(FColor));
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
		BuiltRow = CropRow;
		return Tex;
	}
}

namespace LeafNestArt
{
	bool IsReady()
	{
		return Center() && Side() && Frame() && GardenFill() && GardenSurface() && Milestone();
	}

	void DrawBack(UCanvas* Canvas, const FVector2D& CardMin, const FVector2D& CardMax, float Fill, int32 Reached)
	{
		if (!Canvas || !IsReady()) return;
		const float W = Canvas->ClipX, H = Canvas->ClipY;
		const FMap M(CardMin, CardMax, W);
		const FVector2D C0 = M(FVector2D::ZeroVector), C1 = M(NestLayout.CenterSize);

		// The side strip at the art's scale, its tiles phased from the centre image's X = 0: beside the image the whole
		// strip, above it its top 64 rows (the grass) and below it its bottom 64 rows (the soil), repeated as needed.
		UTexture2D* SideTex = Side()->Tex;
		const float TW = SideTex->GetSizeX() * M.S, SrcH = SideTex->GetSizeY(), PH = NestLayout.PatchH * M.S;
		const float U0 = -C0.X / TW, U1 = (W - C0.X) / TW;
		Tile(Canvas, SideTex, FVector2D(0.f, C0.Y), FVector2D(W, C1.Y - C0.Y), FVector2D(U0, 0.f), FVector2D(U1, 1.f));
		for (float Y = C0.Y; Y > 0.f; Y -= PH)
		{
			Tile(Canvas, SideTex, FVector2D(0.f, Y - PH), FVector2D(W, PH), FVector2D(U0, 0.f), FVector2D(U1, NestLayout.PatchH / SrcH));
		}
		for (float Y = C1.Y; Y < H; Y += PH)
		{
			Tile(Canvas, SideTex, FVector2D(0.f, Y), FVector2D(W, PH), FVector2D(U0, 1.f - NestLayout.PatchH / SrcH), FVector2D(U1, 1.f));
		}
		Tile(Canvas, Center()->Tex, C0, C1 - C0, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));

		// The milestone overlays: the first Reached of them (the backdrop has the empty hollows).
		for (int32 m = 0; m < FMath::Clamp(Reached, 0, 3); ++m)
		{
			const FVector2D P0 = M(NestLayout.Milestones[m].Min), P1 = M(NestLayout.Milestones[m].Max);
			Tile(Canvas, Milestone()->Tex, P0, P1 - P0, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));
		}

		// The garden: the sprite visible at and below the crop line (its UVs fixed), the crest pinned on the line.
		const float F = FMath::Clamp(Fill, 0.f, 1.f);
		if (F <= 0.f) return;
		const float CropY = FMath::Lerp(NestLayout.FloorY, NestLayout.FullY, F);
		const FVector2D G0 = M(NestLayout.Garden.Min), G1 = M(NestLayout.Garden.Max), GS = NestLayout.Garden.GetSize();
		const float V0 = (CropY - NestLayout.Garden.Min.Y) / GS.Y;
		const FVector2D Crop = M(FVector2D(NestLayout.Garden.Min.X, CropY));
		Tile(Canvas, GardenFill()->Tex, Crop, FVector2D(G1.X - G0.X, G1.Y - Crop.Y), FVector2D(0.f, V0), FVector2D(1.f, 1.f));
		const int32 CropRow = FMath::RoundToInt(CropY - NestLayout.Garden.Min.Y);
		UTexture2D* Surf = MaskedSurface(CropRow);
		const FVector2D SS(GardenSurface()->Tex->GetSizeX(), GardenSurface()->Tex->GetSizeY());
		const FVector2D S0 = M(FVector2D(NestLayout.Garden.Min.X, NestLayout.Garden.Min.Y + CropRow - NestLayout.SurfaceBaseline));
		Tile(Canvas, Surf, S0, SS * M.S, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));
	}

	bool GetFrame(const FVector2D& CardMin, const FVector2D& CardMax, float ViewW, float Scale, LeafSkin::FImage& OutImage, FVector2D& OutFrameMin, FVector2D& OutFrameMax)
	{
		const FLoaded* Fr = IsReady() ? Frame() : nullptr;
		if (!Fr) return false;
		const FMap M(CardMin, CardMax, ViewW);
		OutImage = LeafSkin::FImage();
		OutImage.Texture = Fr->Tex;
		OutImage.Size = FIntPoint(Fr->Tex->GetSizeX(), Fr->Tex->GetSizeY());
		OutImage.Left = NestLayout.SliceL;
		OutImage.Top = NestLayout.SliceT;
		OutImage.Right = NestLayout.SliceR;
		OutImage.Bottom = NestLayout.SliceB;
		// DrawNineSlice draws corners at margin * Scale / PixelsPerDesign: this gives margin * M.S, the art's scale.
		OutImage.PixelsPerDesign = Scale / FMath::Max(M.S, 0.01f);
		// Across: the projected reference rectangle (the art card's sides plus the outsets); down: the live card's top and
		// bottom plus the outsets at the art's scale.
		OutFrameMin = FVector2D(M(NestLayout.Card.Min).X - NestLayout.OutL * M.S, CardMin.Y - NestLayout.OutT * M.S);
		OutFrameMax = FVector2D(M(NestLayout.Card.Max).X + NestLayout.OutR * M.S, CardMax.Y + NestLayout.OutB * M.S);
		return true;
	}
}
