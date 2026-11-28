// N2b, the puff shot (World/BirdPuffShot.cpp): while the controlled ant aims a puffball, a dotted arc from the ant along
// the flight the sim would fly (ABirdSystem::PredictShot, the same fixed steps and end tests) and a ring where it ends: on
// the bark (laid in the bark's plane), or round the bird when the arc passes within PuffSnapRadius of it (the mild aim
// help: the ring snaps on, the shot itself is unchanged). The marks are Codex's Icon_AimDot and Icon_AimRing; plain squares and
// a line ring stand in if they are missing. Display only.
#include "UI/LeaflineHUD.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "World/BirdSystem.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	const FLinearColor AimDot(0.95f, 0.88f, 0.68f, 0.95f);
	const FLinearColor AimShade(0.08f, 0.06f, 0.03f, 0.55f);
	const FLinearColor AimSnap(1.f, 0.72f, 0.25f, 1.f);
	/** Logged when the predicted end changes kind (display only). */
	int32 GAimLoggedEnd = -1;
	bool GAimLoggedSnap = false;
}

void ALeaflineHUD::DrawPuffAim(const AAntPawn* Ant, float Scale)
{
	ABirdSystem* Bird = ABirdSystem::Get(this);
	if (!Bird || !Ant || !Bird->IsAiming(Ant) || !PlayerOwner || !PlayerOwner->PlayerCameraManager || !Canvas)
	{
		GAimLoggedEnd = -1;
		return;
	}
	const FVector Dir = Bird->AimDirFor(PlayerOwner->PlayerCameraManager->GetCameraRotation().Vector());
	const FVector Start = Bird->PodLaunchPos(Ant);
	TArray<FVector> Pts;
	FVector End, N;
	bool bSnap = false;
	const ABirdSystem::EPodEnd Why = Bird->PredictShot(Start, Dir * Bird->Tuning.PuffLaunchSpeed, &Pts, End, N, bSnap);
	if ((int32)Why != GAimLoggedEnd || bSnap != GAimLoggedSnap)
	{
		GAimLoggedEnd = (int32)Why;
		GAimLoggedSnap = bSnap;
		static const TCHAR* Names[] = { TEXT("the bird"), TEXT("wood"), TEXT("the ground"), TEXT("its range end") };
		UE_LOG(LogLeafline, Log, TEXT("Puff aim: the arc ends on %s, %.1f m out%s"), Names[(int32)Why], FVector::Dist2D(End, Start) / 100.0,
			bSnap ? TEXT("; the ring snaps onto the bird") : TEXT(""));
	}
	// The canvas's own projection (HighResShot draws the HUD on a larger canvas than the viewport).
	const FVector CamLoc = PlayerOwner->PlayerCameraManager->GetCameraLocation();
	const FVector CamFwd = PlayerOwner->PlayerCameraManager->GetCameraRotation().Vector();
	auto ToScreen = [this, CamLoc, CamFwd](const FVector& W, FVector2D& S)
	{
		if (FVector::DotProduct(W - CamLoc, CamFwd) < 5.f) return false;
		const FVector P = Canvas->Project(W);
		S = FVector2D(P.X, P.Y);
		return true;
	};
	// The dots: every point the preview kept (about every half metre), smaller and fainter toward the end.
	const float Sz = FMath::Max(3.f, 5.f * Scale);
	for (int32 i = 1; i < Pts.Num() - 1; ++i)
	{
		FVector2D S;
		if (!ToScreen(Pts[i], S)) continue;
		const float K = 1.f - 0.5f * float(i) / Pts.Num();
		const float H = Sz * K;
		// Icon_AimDot (Codex) when it is there; until then a plain square as its placeholder.
		if (!DrawIcon(TEXT("Icon_AimDot"), S.X, S.Y, FMath::Clamp(14.f * Scale * K, 8.f, 14.f), AimDot * FLinearColor(1.f, 1.f, 1.f, K)))
		{
			DrawRect(AimShade, S.X - H * 0.5f - 1.f, S.Y - H * 0.5f - 1.f, H + 2.f, H + 2.f);
			DrawRect(AimDot * FLinearColor(1.f, 1.f, 1.f, K), S.X - H * 0.5f, S.Y - H * 0.5f, H, H);
		}
	}
	// The ring: round the bird (facing the camera) when the arc passes near it, else where the pod would burst, in the
	// bark's plane (or facing the camera in the air).
	FVector Centre = End, Axis = N;
	float Radius = 45.f;
	FLinearColor Color = AimDot;
	FVector BirdAt;
	if (bSnap && Bird->GetBirdBody(BirdAt))
	{
		Centre = BirdAt;
		Axis = (PlayerOwner->PlayerCameraManager->GetCameraLocation() - BirdAt).GetSafeNormal();
		Radius = Bird->Tuning.PuffHitRadius * 0.6f;
		Color = AimSnap;
	}
	else if (Why == ABirdSystem::EPodEnd::Range || Why == ABirdSystem::EPodEnd::Bird)
	{
		Axis = (PlayerOwner->PlayerCameraManager->GetCameraLocation() - End).GetSafeNormal();
	}
	FVector U = FVector::CrossProduct(Axis, FVector::UpVector);
	if (U.SizeSquared() < 1e-4) U = FVector::CrossProduct(Axis, FVector::ForwardVector);
	U.Normalize();
	const FVector V = FVector::CrossProduct(Axis, U);
	// Icon_AimRing (Codex) when it is there, sized to the ring's projected width; until then the line ring below.
	{
		FVector2D C, E;
		if (ToScreen(Centre, C) && ToScreen(Centre + U * Radius, E) && DrawIcon(TEXT("Icon_AimRing"), C.X, C.Y, FMath::Max(2.f * float(FVector2D::Distance(C, E)), 18.f), Color)) return;
	}
	constexpr int32 Segs = 32;
	FVector2D Prev(0.f, 0.f);
	bool bPrev = false;
	for (int32 k = 0; k <= Segs; ++k)
	{
		const float A = 2.f * PI * k / Segs;
		FVector2D S;
		const bool bOn = ToScreen(Centre + (U * FMath::Cos(A) + V * FMath::Sin(A)) * Radius + Axis * 2.f, S);
		if (bOn && bPrev)
		{
			DrawLine(Prev.X, Prev.Y, S.X, S.Y, AimShade, 5.f * Scale);
			DrawLine(Prev.X, Prev.Y, S.X, S.Y, Color, 2.5f * Scale);
		}
		Prev = S;
		bPrev = bOn;
	}
}
