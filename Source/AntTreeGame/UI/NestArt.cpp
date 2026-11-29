#include "UI/NestArt.h"
#include "UI/Skin.h"
#include "AntTreeGame.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/**
	 * The layout, in pixels of NestBg_Center (2560 x 1440), from Codex's Art/UI/nest-art/layout.json. Keep the two in step
	 * when the art changes.
	 */
	struct FLayout
	{
		FVector2D CenterSize = FVector2D(2560.f, 1440.f);
		// The card's outer rectangle the art was drawn around (DrawPanel's rectangle, padding included).
		FBox2D Card = FBox2D(FVector2D(512.f, 173.f), FVector2D(2048.f, 1280.f));
		// The frame image's outer rectangle and its nine-slice margins (frame image pixels; the frame is drawn at the
		// centre image's pixel size).
		FBox2D Frame = FBox2D(FVector2D(473.f, 120.f), FVector2D(2087.f, 1373.f));
		int32 SliceL = 120, SliceT = 120, SliceR = 120, SliceB = 120;
		// The garden: NestGarden_Fill covers this rectangle; the fill shows from its bottom up.
		FBox2D Garden = FBox2D(FVector2D(2080.f, 400.f), FVector2D(2493.f, 1147.f));
		// The milestone chambers' centres, first milestone first; each drawn at its image's pixel size.
		FVector2D Milestones[3] = { FVector2D(240.f, 510.f), FVector2D(180.f, 815.f), FVector2D(267.f, 1095.f) };
	};
	const FLayout L;

	UTexture2D* Load(const TCHAR* Name, bool bWrap, bool bOptional)
	{
		static TMap<FString, UTexture2D*> Cache;
		if (UTexture2D** Found = Cache.Find(Name)) return *Found;
		UTexture2D* Tex = nullptr;
		TArray<uint8> Bytes;
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/UIRaw"), FString(Name) + TEXT(".pngraw"));
		if (FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) Tex = FImageUtils::ImportBufferAsTexture2D(Bytes);
		if (Tex)
		{
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = Tex->AddressY = bWrap ? TA_Wrap : TA_Clamp;
			Tex->UpdateResource();
			Tex->AddToRoot();
			UE_LOG(LogLeafline, Log, TEXT("Nest art: %s loaded (%d x %d)"), Name, Tex->GetSizeX(), Tex->GetSizeY());
		}
		else if (!bOptional)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Nest art: %s could not be loaded from %s; the nest screen keeps its drawn chamber"), Name, *Path);
		}
		Cache.Add(Name, Tex);
		return Tex;
	}

	UTexture2D* Center() { return Load(TEXT("NestBg_Center"), false, false); }
	UTexture2D* Side() { return Load(TEXT("NestBg_Side"), true, false); }
	UTexture2D* Frame() { return Load(TEXT("NestCard_Frame"), false, false); }
	UTexture2D* GardenFill() { return Load(TEXT("NestGarden_Fill"), false, false); }
	UTexture2D* GardenSurface() { return Load(TEXT("NestGarden_Surface"), false, false); }
	UTexture2D* Milestone() { return Load(TEXT("NestMilestone"), false, false); }
	UTexture2D* MilestoneEmpty() { return Load(TEXT("NestMilestone_Empty"), false, true); }

	/** Art pixels to screen: the art's card centre on the real card's centre, one uniform scale from the card's width. */
	struct FMap
	{
		float S = 1.f;
		FVector2D O = FVector2D::ZeroVector;
		FMap(const FVector2D& CardMin, const FVector2D& CardMax)
		{
			S = (CardMax.X - CardMin.X) / FMath::Max(L.Card.GetSize().X, 1.f);
			O = 0.5f * (CardMin + CardMax) - L.Card.GetCenter() * S;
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
}

namespace LeafNestArt
{
	bool IsReady()
	{
		MilestoneEmpty();
		return Center() && Side() && Frame() && GardenFill() && GardenSurface() && Milestone();
	}

	void DrawBack(UCanvas* Canvas, const FVector2D& CardMin, const FVector2D& CardMax, float Fill, int32 Reached)
	{
		if (!Canvas || !IsReady()) return;
		const FMap M(CardMin, CardMax);
		const float W = Canvas->ClipX, H = Canvas->ClipY;
		const FVector2D C0 = M(FVector2D::ZeroVector), C1 = M(L.CenterSize);

		// The side strip, tiled at the centre image's pixel size: across the whole screen with its tiles counted from the
		// centre image's left and top edges, then again right of the centre image counted from its right edge, so both
		// joins line up whatever the strip's width. The centre image covers the middle.
		UTexture2D* SideTex = Side();
		const FVector2D TileSize = FVector2D(SideTex->GetSizeX(), SideTex->GetSizeY()) * M.S;
		Tile(Canvas, SideTex, FVector2D::ZeroVector, FVector2D(W, H), FVector2D(-C0.X / TileSize.X, -C0.Y / TileSize.Y),
			FVector2D((W - C0.X) / TileSize.X, (H - C0.Y) / TileSize.Y));
		if (C1.X < W)
		{
			Tile(Canvas, SideTex, FVector2D(C1.X, 0.f), FVector2D(W - C1.X, H), FVector2D(0.f, -C0.Y / TileSize.Y),
				FVector2D((W - C1.X) / TileSize.X, (H - C0.Y) / TileSize.Y));
		}
		Tile(Canvas, Center(), C0, C1 - C0, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));

		// Milestone chambers: one per milestone reached, the empty image (if there is one) for the rest.
		for (int32 m = 0; m < 3; ++m)
		{
			UTexture2D* Tex = m < Reached ? Milestone() : MilestoneEmpty();
			if (!Tex) continue;
			const FVector2D Size = FVector2D(Tex->GetSizeX(), Tex->GetSizeY()) * M.S;
			Tile(Canvas, Tex, M(L.Milestones[m]) - 0.5f * Size, Size, FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));
		}

		// The garden: the fill from the floor up to the level, cut straight across, and the wavy surface on the cut.
		const float F = FMath::Clamp(Fill, 0.f, 1.f);
		const FVector2D G0 = M(L.Garden.Min), G1 = M(L.Garden.Max);
		const float Level = FMath::Lerp(G1.Y, G0.Y, F);
		Tile(Canvas, GardenFill(), FVector2D(G0.X, Level), FVector2D(G1.X - G0.X, G1.Y - Level), FVector2D(0.f, 1.f - F), FVector2D(1.f, 1.f));
		UTexture2D* Surf = GardenSurface();
		const float SW = G1.X - G0.X, SH = SW * Surf->GetSizeY() / FMath::Max(1.f, float(Surf->GetSizeX()));
		Tile(Canvas, Surf, FVector2D(G0.X, Level - 0.5f * SH), FVector2D(SW, SH), FVector2D(0.f, 0.f), FVector2D(1.f, 1.f));
	}

	bool GetFrame(const FVector2D& CardMin, const FVector2D& CardMax, float Scale, LeafSkin::FImage& OutImage, FVector2D& OutFrameMin, FVector2D& OutFrameMax)
	{
		UTexture2D* Tex = IsReady() ? Frame() : nullptr;
		if (!Tex) return false;
		const FMap M(CardMin, CardMax);
		OutImage = LeafSkin::FImage();
		OutImage.Texture = Tex;
		OutImage.Size = FIntPoint(Tex->GetSizeX(), Tex->GetSizeY());
		OutImage.Left = L.SliceL;
		OutImage.Top = L.SliceT;
		OutImage.Right = L.SliceR;
		OutImage.Bottom = L.SliceB;
		// DrawNineSlice draws corners at margin * Scale / PixelsPerDesign: this gives margin * M.S, the backdrop's scale.
		OutImage.PixelsPerDesign = Scale / FMath::Max(M.S, 0.01f);
		OutFrameMin = CardMin - (L.Card.Min - L.Frame.Min) * M.S;
		OutFrameMax = CardMax + (L.Frame.Max - L.Card.Max) * M.S;
		return true;
	}
}
