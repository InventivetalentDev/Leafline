// O3 (owner feedback, 28 Nov: "no idea where puffballs are supposed to be"): the puffball pointer. While the bird is out,
// a cream puffball icon at the screen edge points to the nearest whole puffball with its distance ("14 m"); when the
// puffball is on screen the icon sits on it. Switch: Leaf.Tune bird bPuffballPointer. Display only.
// DrawEdgePointer is the self-contained part (icon, world target, distance label, stack slot), so other pointers (the
// fly swarms') can share it and stack on the same edge.
#include "UI/LeaflineHUD.h"
#include "UI/PromptIcons.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/BirdSystem.h"
#include "World/DayDirector.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "CanvasItem.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	/** Cream like the puffball's map ring, brighter for the HUD. */
	const FLinearColor PuffPointerColor(0.95f, 0.88f, 0.68f, 1.f);
	/** Logged once per day and whenever the pointer's target or its on/off-screen state changes (display only). */
	int32 GPointerDay = -1;
	FVector GPointerTarget = FVector::ZeroVector;
	int32 GPointerOnScreen = -1;
}

bool ALeaflineHUD::DrawEdgePointer(const TCHAR* IconName, const FVector& Target, float DistanceCm, const FLinearColor& Color, int32 Slot, float Scale, bool* bOutOnScreen)
{
	const APlayerController* PC = GetOwningPlayerController();
	if (!Canvas || !PC || !PC->PlayerCameraManager) return false;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FRotationMatrix RM(PC->PlayerCameraManager->GetCameraRotation());
	const FVector Fwd = RM.GetUnitAxis(EAxis::X), Right = RM.GetUnitAxis(EAxis::Y), Up = RM.GetUnitAxis(EAxis::Z);
	const FVector D = Target - Cam;
	const double LX = FVector::DotProduct(D, Fwd), LY = FVector::DotProduct(D, Right), LZ = FVector::DotProduct(D, Up);
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	// Kept clear of the panels: the day and wind panels at the top corners, the hints at the top centre, the prompt at the
	// bottom.
	const float ML = 70.f * Scale, MR = W - 70.f * Scale, MT = 240.f * Scale, MB = H - 120.f * Scale;
	const float Icon = 42.f * Scale;
	FVector2D P;
	bool bOn = false;
	if (LX > 10.0)
	{
		const FVector S = Canvas->Project(Target);
		P = FVector2D(S.X, S.Y);
		bOn = P.X >= ML && P.X <= MR && P.Y >= MT && P.Y <= MB;
	}
	const FString Label = DistanceCm < 150.f ? TEXT("1 m") : FString::Printf(TEXT("%d m"), FMath::RoundToInt(DistanceCm / 100.f));
	UFont* Font = GEngine->GetMediumFont();
	if (bOn)
	{
		// On the target: the icon just below it (the motes rise above it), the distance beside; fainter when near.
		const float A = Color.A * FMath::Lerp(0.55f, 1.f, FMath::Clamp((DistanceCm - 150.f) / 300.f, 0.f, 1.f));
		const float CY = P.Y + 0.9f * Icon + Slot * (Icon + 6.f * Scale);
		if (!DrawIcon(IconName, P.X, CY, Icon, FLinearColor(Color.R, Color.G, Color.B, A)))
		{
			DrawRect(FLinearColor(Color.R, Color.G, Color.B, A), P.X - 0.3f * Icon, CY - 0.3f * Icon, 0.6f * Icon, 0.6f * Icon);
		}
		DrawTextPanel(Label, P.X + Icon * 1.5f, CY - 0.5f * MeasureText(Label, Font, SecondaryText(Scale)).Y, FLinearColor(Color.R, Color.G, Color.B, A),
			SecondaryText(Scale), Scale, 0.75f * A);
	}
	else
	{
		// At the screen edge, in the target's direction (seen from the camera; behind it, the side it lies on).
		FVector2D Dir((float)LY, (float)-LZ);
		if (Dir.IsNearlyZero()) Dir = FVector2D(0.f, 1.f);
		Dir.Normalize();
		const FVector2D C(0.5f * (ML + MR), 0.5f * (MT + MB));
		const float HX = 0.5f * (MR - ML), HY = 0.5f * (MB - MT);
		const float K = FMath::Min(FMath::Abs(Dir.X) > 1e-4f ? HX / FMath::Abs(Dir.X) : 1e9f, FMath::Abs(Dir.Y) > 1e-4f ? HY / FMath::Abs(Dir.Y) : 1e9f);
		P = C + Dir * K;
		if (P.Y < 350.f * Scale && FMath::Abs(P.X - 0.5f * W) < 440.f * Scale) P.Y = 350.f * Scale;
		// Slots stack along the edge, toward the screen centre.
		const FVector2D Along = FMath::Abs(Dir.X) * HY > FMath::Abs(Dir.Y) * HX ? FVector2D(0.f, P.Y > C.Y ? -1.f : 1.f) : FVector2D(P.X > C.X ? -1.f : 1.f, 0.f);
		P += Along * (Slot * (Icon + 26.f * Scale));
		if (!DrawIcon(IconName, P.X, P.Y, Icon, Color))
		{
			DrawRect(Color, P.X - 0.3f * Icon, P.Y - 0.3f * Icon, 0.6f * Icon, 0.6f * Icon);
		}
		// A small arrowhead outside the icon, pointing off screen.
		const FVector2D Tip = P + Dir * (0.95f * Icon), Side(-Dir.Y, Dir.X);
		const FVector2D B0 = Tip - Dir * (0.32f * Icon) + Side * (0.26f * Icon), B1 = Tip - Dir * (0.32f * Icon) - Side * (0.26f * Icon);
		FCanvasTriangleItem Tri(Tip, B0, B1, Canvas->DefaultTexture->GetResource());
		Tri.SetColor(Color);
		Tri.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tri);
		// The distance on the screen side of the icon.
		const FVector2D LP = P - Dir * (1.15f * Icon);
		DrawTextPanel(Label, LP.X, LP.Y - 0.5f * MeasureText(Label, Font, SecondaryText(Scale)).Y, Color, SecondaryText(Scale), Scale, 0.75f * Color.A);
	}
	if (bOutOnScreen) *bOutOnScreen = bOn;
	return true;
}

void ALeaflineHUD::DrawPuffballPointer(const AAntPawn* Ant, const ADayDirector* D, float Scale)
{
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	if (!Bird || !M || !D || D->GetPhase() != EDayPhase::Shift || !Bird->ShouldPointToPuffball()) return;
	FVector Top;
	float Dist = 0.f;
	if (!Bird->GetNearestWholePuffball(M->GetSurfacePosition(), Top, Dist)) return;
	bool bOn = false;
	if (!DrawEdgePointer(TEXT("Icon_Puffball"), Top, Dist, PuffPointerColor, 0, Scale, &bOn)) return;
	if (GPointerDay != D->GetDay() || !GPointerTarget.Equals(Top, 1.0) || GPointerOnScreen != (bOn ? 1 : 0))
	{
		GPointerDay = D->GetDay();
		GPointerTarget = Top;
		GPointerOnScreen = bOn ? 1 : 0;
		UE_LOG(LogLeafline, Log, TEXT("Puffball pointer: the puffball at %s, %.1f m away, %s"), *Top.ToCompactString(), Dist / 100.f,
			bOn ? TEXT("on screen (the icon on it)") : TEXT("off screen (the icon at the edge)"));
	}
}
