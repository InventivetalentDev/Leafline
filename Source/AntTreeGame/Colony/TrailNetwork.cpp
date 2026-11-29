#include "Colony/TrailNetwork.h"
#include "Misc/CommandLine.h"
#include "Algo/Reverse.h"
#include "AntTreeGame.h"
#include "ProceduralMeshComponent.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeSkeleton.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ATrailNetwork::ATrailNetwork()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TrailMesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMat.Succeeded()) FallbackMaterial = BasicMat.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TrailMat(TEXT("/Game/Leafline/Materials/M_Trail.M_Trail"));
	if (TrailMat.Succeeded()) PlainMaterial = TrailMat.Object;
	// The smoke look (playtest: "more like 3d smoke, and only faintly visible far away"); Leaf.Smoke 0 goes back.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SmokeMat(TEXT("/Game/Leafline/Materials/M_TrailSmoke.M_TrailSmoke"));
	if (SmokeMat.Succeeded()) SmokeMaterial = SmokeMat.Object;
	TrailMaterial = SmokeMaterial ? SmokeMaterial.Get() : PlainMaterial.Get();
	if (!SmokeMaterial) SmokeHeight = 0.f;
}

void ATrailNetwork::SetSmoke(bool bOn)
{
	TrailMaterial = bOn && SmokeMaterial ? SmokeMaterial.Get() : PlainMaterial.Get();
	SmokeHeight = bOn && SmokeMaterial ? SmokeLookHeight : 0.f;
	MaterialInUse = nullptr;
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		const int32 LastChunk = FMath::Max(Paths[p].Points.Num() - 2, 0) / ChunkSize;
		for (int32 c = 0; c <= LastChunk; ++c) RebuildChunk(p, c);
	}
	UE_LOG(LogLeafline, Log, TEXT("Trails: %s look (%s, upright ribbon %.0f cm)"), bOn ? TEXT("smoke") : TEXT("plain"),
		TrailMaterial ? *TrailMaterial->GetName() : TEXT("none"), SmokeHeight);
}

FIntVector ATrailNetwork::Cell(const FVector& P) const
{
	return FIntVector(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize), FMath::FloorToInt(P.Z / CellSize));
}

void ATrailNetwork::ClearAll()
{
	Paths.Reset();
	Grid.Reset();
	ChunkSection.Reset();
	NextSection = 0;
	TintPath = INDEX_NONE;
	TintStretches.Reset();
	ShortSearch = FShortSearch(); // path indices change
	if (Mesh) Mesh->ClearAllMeshSections();
}

// --- Yesterday's trails ---
void ATrailNetwork::ExportToday(TArray<FSavedTrail>& Out) const
{
	Out.Reset();
	for (const FPath& Path : Paths)
	{
		if (Path.bYesterday || Path.Points.Num() < 2) continue;
		FSavedTrail& Saved = Out.AddDefaulted_GetRef();
		Saved.bRoute = Path.bRoute;
		Saved.Points.Reserve(Path.Points.Num());
		Saved.Normals.Reserve(Path.Points.Num());
		for (const FTrailPoint& P : Path.Points)
		{
			Saved.Points.Add(P.Pos);
			Saved.Normals.Add(P.Normal);
		}
	}
}

void ATrailNetwork::LoadYesterday(const TArray<FSavedTrail>& Routes, bool bWithRouteTrails)
{
	ClearAll();
	int32 Count = 0, PointCount = 0, Skipped = 0;
	for (const FSavedTrail& Route : Routes)
	{
		if (Route.Points.Num() < 2) continue;
		if (Route.bRoute && !bWithRouteTrails)
		{
			++Skipped; // a line's short-route trail, with short routes off
			continue;
		}
		const int32 Index = Paths.AddDefaulted();
		Paths[Index].bYesterday = true; // before the first point, so the merge test and glow see it
		Paths[Index].bRoute = Route.bRoute;
		for (int32 i = 0; i < Route.Points.Num(); ++i)
		{
			const FVector N = Route.Normals.IsValidIndex(i) && !Route.Normals[i].IsNearlyZero() ? Route.Normals[i].GetSafeNormal() : FVector::UpVector;
			AddPoint(Index, Route.Points[i], N);
		}
		++Count;
		PointCount += Route.Points.Num();
	}
	// Build every chunk now rather than on the next ticks.
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		FPath& Path = Paths[p];
		const int32 LastChunk = FMath::Max(Path.Points.Num() - 2, 0) / ChunkSize;
		for (int32 c = 0; c <= LastChunk; ++c) RebuildChunk(p, c);
		Path.DirtyFromChunk = INDEX_NONE;
		Path.GlowDirtyChunks.Reset();
	}
	if (const ATreeActor* Tree = ATreeActor::Get(this)) ShownShape = Tree->GetShapeVersion();
	UE_LOG(LogLeafline, Log, TEXT("Trails: loaded %d yesterday paths (%d points)%s"), Count, PointCount,
		Skipped > 0 ? *FString::Printf(TEXT(", %d short-route trails left out (short routes off)"), Skipped) : TEXT(""));
}

bool ATrailNetwork::IsYesterdayPath(int32 Path) const { return Paths.IsValidIndex(Path) && Paths[Path].bYesterday; }

int32 ATrailNetwork::NumYesterdayPaths() const
{
	int32 N = 0;
	for (const FPath& Path : Paths) N += Path.bYesterday ? 1 : 0;
	return N;
}

int32 ATrailNetwork::StartPath(const FVector& Pos, const FVector& Normal, bool bDraw)
{
	const int32 Index = Paths.AddDefaulted();
	AddPoint(Index, Pos, Normal, bDraw);
	return Index;
}

void ATrailNetwork::AddPoint(int32 PathIndex, const FVector& Pos, const FVector& Normal, bool bDraw)
{
	if (!Paths.IsValidIndex(PathIndex)) return;
	FPath& Path = Paths[PathIndex];

	// Only draw where no other path's ribbon already runs (and never a hidden point, bDraw false: P1's copied prefix). A
	// walk over a line's short-route ribbon (a shortcut) takes the ribbon over: the route's points there stop drawing, so
	// the walk is drawn and counted in DrawnLength. A hidden point takes nothing over.
	bool bNearOther = !bDraw;
	TArray<FIntPoint, TInlineAllocator<8>> TakenOver;
	const FIntVector C = Cell(Pos);
	const double Merge2 = MergeDistance * MergeDistance;
	for (int32 X = -1; X <= 1; ++X)
		for (int32 Y = -1; Y <= 1; ++Y)
			for (int32 Z = -1; Z <= 1; ++Z)
			{
				if (const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z)))
				{
					for (const FIntPoint& Ref : *List)
					{
						if (Ref.X == PathIndex || !Paths[Ref.X].Drawn[Ref.Y]) continue;
						if (Paths[Ref.X].bYesterday != Path.bYesterday) continue; // yesterday's and today's ribbons do not merge
						if (FVector::DistSquared(Paths[Ref.X].Points[Ref.Y].Pos, Pos) >= Merge2) continue;
						if (Paths[Ref.X].bRoute && !Path.bRoute) { if (bDraw) TakenOver.Add(Ref); }
						else bNearOther = true;
					}
				}
			}
	// Only a point that is drawn itself takes a shortcut's ribbon over (else both would vanish there).
	if (!bNearOther)
	{
		TSet<int32> Touched;
		for (const FIntPoint& Ref : TakenOver)
		{
			FPath& Route = Paths[Ref.X];
			Route.Drawn[Ref.Y] = 0;
			Route.GlowDirtyChunks.Add(FMath::Max(Ref.Y - 1, 0) / ChunkSize);
			Route.GlowDirtyChunks.Add(Ref.Y / ChunkSize);
			Touched.Add(Ref.X);
		}
		for (const int32 R : Touched) UpdateBridges(R);
	}

	const float PrevDist = Path.Dist.Num() ? Path.Dist.Last() : 0.f;
	const float Step = Path.Points.Num() ? (float)FVector::Dist(Path.Points.Last().Pos, Pos) : 0.f;
	const int32 Index = Path.Points.Add({ Pos, Normal });
	Path.Drawn.Add(bNearOther ? 0 : 1);
	Path.Dist.Add(PrevDist + Step);
	Path.Glow.Add(Path.bYesterday ? YesterdayGlow : NoLineGlow);
	Path.Color.Add(NoLineColor);
	Grid.FindOrAdd(C).Add(FIntPoint(PathIndex, Index));
	// The segment ending at this point belongs to the chunk of the point before it.
	const int32 Chunk = FMath::Max(Index - 1, 0) / ChunkSize;
	Path.DirtyFromChunk = Path.DirtyFromChunk == INDEX_NONE ? Chunk : FMath::Min(Path.DirtyFromChunk, Chunk);
}

void ATrailNetwork::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	RebuildTimer -= DeltaTime;
	if (RebuildTimer > 0.f) return;
	RebuildTimer = 0.2f;
	// The tree grew again under existing paths: lift them onto the new skirts.
	if (const ATreeActor* Tree = ATreeActor::Get(this))
	{
		if (Tree->GetShapeVersion() != ShownShape)
		{
			ShownShape = Tree->GetShapeVersion();
			for (FPath& Path : Paths)
			{
				if (Path.Shown.IsEmpty()) continue;
				Path.Shown.Reset();
				Path.DirtyFromChunk = 0;
			}
		}
	}
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		FPath& Path = Paths[p];
		if (Path.DirtyFromChunk == INDEX_NONE) continue;
		const int32 LastChunk = FMath::Max(Path.Points.Num() - 2, 0) / ChunkSize;
		for (int32 c = Path.DirtyFromChunk; c <= LastChunk; ++c)
		{
			RebuildChunk(p, c);
			Path.GlowDirtyChunks.Remove(c);
		}
		Path.DirtyFromChunk = INDEX_NONE;
	}
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		FPath& Path = Paths[p];
		for (int32 c : Path.GlowDirtyChunks) RebuildChunk(p, c);
		Path.GlowDirtyChunks.Reset();
	}
}

void ATrailNetwork::SetLineGlow(const TArray<const TArray<FTrailPoint>*>& Routes, const TArray<float>& Glow, float NoLine)
{
	SetLineGlow(Routes, Glow, NoLine, {}, NoLineColor);
}

void ATrailNetwork::SetLineGlow(const TArray<const TArray<FTrailPoint>*>& Routes, const TArray<float>& Glow, float NoLine,
	const TArray<FLinearColor>& Colors, const FLinearColor& InNoLineColor)
{
	NoLineGlow = NoLine;
	NoLineColor = InNoLineColor;
	TArray<TArray<float>> NewGlow;
	TArray<TArray<FLinearColor>> NewColor;
	TArray<TArray<uint8>> Claimed;
	NewGlow.SetNum(Paths.Num());
	NewColor.SetNum(Paths.Num());
	Claimed.SetNum(Paths.Num());
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		NewGlow[p].Init(Paths[p].bYesterday ? YesterdayGlow : NoLine, Paths[p].Points.Num());
		NewColor[p].Init(NoLineColor, Paths[p].Points.Num());
		Claimed[p].Init(0, Paths[p].Points.Num());
	}
	const double Merge2 = MergeDistance * MergeDistance;
	for (int32 r = 0; r < Routes.Num() && r < Glow.Num(); ++r)
	{
		if (!Routes[r]) continue;
		const float G = Glow[r];
		const FLinearColor RouteColor = Colors.IsValidIndex(r) ? Colors[r] : NoLineColor;
		for (const FTrailPoint& RP : *Routes[r])
		{
			const FIntVector C = Cell(RP.Pos);
			for (int32 X = -1; X <= 1; ++X)
				for (int32 Y = -1; Y <= 1; ++Y)
					for (int32 Z = -1; Z <= 1; ++Z)
					{
						const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
						if (!List) continue;
						for (const FIntPoint& Ref : *List)
						{
							if (Paths[Ref.X].bYesterday) continue; // stays at YesterdayGlow
							if (FVector::DistSquared(Paths[Ref.X].Points[Ref.Y].Pos, RP.Pos) < Merge2)
							{
								// The brightest line takes the stretch (and its colour); on a tie the lower-numbered one keeps it.
								float& Slot = NewGlow[Ref.X][Ref.Y];
								if (!Claimed[Ref.X][Ref.Y] || G > Slot + 1e-4f)
								{
									Slot = FMath::Max(Slot, G);
									NewColor[Ref.X][Ref.Y] = RouteColor;
									Claimed[Ref.X][Ref.Y] = 1;
								}
							}
						}
					}
		}
	}
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		FPath& Path = Paths[p];
		Path.Glow.SetNum(Path.Points.Num());
		Path.Color.SetNum(Path.Points.Num());
		for (int32 i = 0; i < Path.Points.Num(); ++i)
		{
			if (FMath::Abs(Path.Glow[i] - NewGlow[p][i]) < 0.02f && Path.Color[i].Equals(NewColor[p][i], 0.01f)) continue;
			Path.Glow[i] = NewGlow[p][i];
			Path.Color[i] = NewColor[p][i];
			Path.GlowDirtyChunks.Add(FMath::Max(i - 1, 0) / ChunkSize);
			Path.GlowDirtyChunks.Add(i / ChunkSize);
		}
	}
}

void ATrailNetwork::SetRouteTint(int32 Path, const TArray<FIntPoint>& InStretches, const FLinearColor& Color)
{
	TArray<FIntPoint> Stretches;
	if (Paths.IsValidIndex(Path) && Paths[Path].Points.Num() > 0)
	{
		const int32 N = Paths[Path].Points.Num();
		for (const FIntPoint& S : InStretches)
		{
			const int32 A = FMath::Clamp(S.X, 0, N - 1);
			Stretches.Add(FIntPoint(A, FMath::Clamp(S.Y, A, N - 1)));
		}
	}
	if (Stretches.Num() == 0) Path = INDEX_NONE;
	const bool bColorChanged = !Color.Equals(RouteTintColor, 0.001f);
	if (Path == TintPath && Stretches == TintStretches && !bColorChanged) return;
	TintPath = Path;
	TintStretches = Stretches;
	RouteTintColor = Color;
	// Only the scout's own trail (Codex review, 28 Nov): a nearby ribbon of another trail is never coloured.
	TArray<TArray<uint8>> New;
	New.SetNum(Paths.Num());
	if (Path != INDEX_NONE)
	{
		New[Path].Init(0, Paths[Path].Points.Num());
		for (const FIntPoint& S : Stretches) for (int32 i = S.X; i <= S.Y; ++i) New[Path][i] = 1;
	}
	for (int32 p = 0; p < Paths.Num(); ++p)
	{
		FPath& Pa = Paths[p];
		const int32 Num = Pa.Points.Num();
		for (int32 i = 0; i < Num; ++i)
		{
			const uint8 Was = Pa.Tint.IsValidIndex(i) ? Pa.Tint[i] : 0;
			const uint8 Now = New[p].IsValidIndex(i) ? New[p][i] : 0;
			if (Was == Now && !(Now && bColorChanged)) continue;
			Pa.GlowDirtyChunks.Add(FMath::Max(i - 1, 0) / ChunkSize);
			Pa.GlowDirtyChunks.Add(i / ChunkSize);
		}
		Pa.Tint = MoveTemp(New[p]);
	}
	if (Path != INDEX_NONE)
	{
		const TArray<float>& Dist = Paths[Path].Dist;
		double Tinted = 0.0;
		FString List;
		for (const FIntPoint& S : Stretches)
		{
			const double M = Dist.IsValidIndex(S.Y) && Dist.IsValidIndex(S.X) ? (Dist[S.Y] - Dist[S.X]) / 100.0 : 0.0;
			Tinted += M;
			if (List.Len() < 200) List += FString::Printf(TEXT(" %d-%d (%.1f m)"), S.X, S.Y, M);
		}
		UE_LOG(LogLeafline, Log, TEXT("Trails: route tint on path %d: %d stretches, %.1f m of its %.1f m:%s"), Path, Stretches.Num(), Tinted,
			Dist.Num() ? Dist.Last() / 100.0 : 0.0, *List);
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Trails: route tint cleared"));
	}
}

void ATrailNetwork::RebuildChunk(int32 PathIndex, int32 Chunk)
{
	FPath& Path = Paths[PathIndex];
	// Brightness shows each line's patch (SetLineGlow): bright is a full patch, faint is nearly stripped or no line at
	// all. Faint stretches are also a little thinner, so the tangle of a busy day reads (vertex alpha in M_Trail).
	if (Path.Glow.Num() != Path.Points.Num()) Path.Glow.Init(NoLineGlow, Path.Points.Num());
	if (Path.Color.Num() != Path.Points.Num()) Path.Color.Init(NoLineColor, Path.Points.Num());
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;
	TArray<int32> Tri;
	const int32 Num = Path.Points.Num();
	const float PathLift = Path.bYesterday ? FMath::Max(Lift - 0.4f, 0.5f) : Lift; // below today's ribbon: no z-fighting
	const int32 First = Chunk * ChunkSize;
	const int32 Last = FMath::Min((Chunk + 1) * ChunkSize, Num - 1);
	// Display only: the ribbon is drawn on the junction skirts where they cover the trail (fillets are looks only, the
	// points themselves stay on the walking field). Without fillets the shown points are the points.
	if (Path.Shown.Num() < Last + 1)
	{
		const ATreeActor* Tree = ATreeActor::Get(this);
		const bool bLift = Tree && Tree->GetVisualField().HasFillets();
		for (int32 i = Path.Shown.Num(); i <= Last; ++i)
		{
			FTrailPoint S = Path.Points[i];
			if (bLift) Tree->LiftOntoSkirts(S.Pos, S.Normal, FMath::Max(Tree->GetField().DistanceMT(S.Pos), 0.0));
			Path.Shown.Add(S);
		}
	}
	float Along = Path.Dist.IsValidIndex(First) ? Path.Dist[First] : 0.f;
	for (int32 i = First; i < Last; ++i)
	{
		const FTrailPoint& A = Path.Shown[i];
		const FTrailPoint& B = Path.Shown[i + 1];
		const float SegLen = (float)FVector::Dist(A.Pos, B.Pos);
		// A line's short-route ribbon also draws a segment with one end hidden under a walk's ribbon, so its shortcut joins
		// the old ribbon at a fork instead of starting a segment short of it.
		auto Shows = [&Path](int32 k) { return Path.Drawn[k] || (Path.Bridge.IsValidIndex(k) && Path.Bridge[k]); };
		const bool bEnds = Path.bRoute ? (Shows(i) && Shows(i + 1)) : (Path.Drawn[i] && Path.Drawn[i + 1]);
		if (!bEnds || SegLen > 60.f)
		{
			Along += SegLen;
			continue;
		}
		// R1: the worst stretch of the trail home, while the cut arc judges it, in the exposed colour at full brightness.
		const bool bTint = Path.Tint.IsValidIndex(i + 1) && Path.Tint[i] && Path.Tint[i + 1];
		const float Fade = bTint ? 1.f : FMath::Clamp(0.5f * (Path.Glow[i] + Path.Glow[i + 1]), 0.f, 1.f);
		const float W = Width * FMath::Lerp(0.6f, 1.f, Fade);
		// Vertex RGB: the line's colour (M_Trail / M_TrailSmoke), alpha the brightness.
		const FLinearColor Hue = bTint ? RouteTintColor * (1.f / FMath::Max(ColorGain, 0.01f))
			: (Path.Color[i] + Path.Color[i + 1]) * (0.5f / FMath::Max(ColorGain, 0.01f));
		const FLinearColor Tint(FMath::Min(Hue.R, 1.f), FMath::Min(Hue.G, 1.f), FMath::Min(Hue.B, 1.f), Fade);
		const FVector Dir = (B.Pos - A.Pos) / FMath::Max(SegLen, 0.01f);
		const FVector SideA = FVector::CrossProduct(A.Normal, Dir).GetSafeNormal() * (W * 0.5f);
		const FVector SideB = FVector::CrossProduct(B.Normal, Dir).GetSafeNormal() * (W * 0.5f);
		const int32 Base = V.Num();
		V.Append({ A.Pos + A.Normal * PathLift - SideA, A.Pos + A.Normal * PathLift + SideA, B.Pos + B.Normal * PathLift - SideB, B.Pos + B.Normal * PathLift + SideB });
		N.Append({ A.Normal, A.Normal, B.Normal, B.Normal });
		UV.Append({ FVector2D(0.0, Along), FVector2D(1.0, Along), FVector2D(0.0, Along + SegLen), FVector2D(1.0, Along + SegLen) });
		Col.Append({ Tint, Tint, Tint, Tint });
		Tan.Append({ FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false) });
		// UE front faces: (b - a) x (c - a) points away from the viewer, who looks down the normal.
		auto AddTri = [&](int32 I0, int32 I1, int32 I2)
		{
			const FVector Cross = FVector::CrossProduct(V[I1] - V[I0], V[I2] - V[I0]);
			if (FVector::DotProduct(Cross, A.Normal) > 0.0) Tri.Append({ I0, I2, I1 });
			else Tri.Append({ I0, I1, I2 });
		};
		AddTri(Base, Base + 1, Base + 2);
		AddTri(Base + 1, Base + 3, Base + 2);
		if (SmokeHeight > 0.f)
		{
			// The upright ribbon: from the flat one up along the normal, two-sided in the material.
			const float H = SmokeHeight * FMath::Lerp(0.6f, 1.f, Fade);
			const FVector SideN = SideA.GetSafeNormal();
			const int32 U = V.Num();
			V.Append({ A.Pos + A.Normal * PathLift, A.Pos + A.Normal * (PathLift + H), B.Pos + B.Normal * PathLift, B.Pos + B.Normal * (PathLift + H) });
			N.Append({ SideN, SideN, SideN, SideN });
			UV.Append({ FVector2D(2.0, Along), FVector2D(3.0, Along), FVector2D(2.0, Along + SegLen), FVector2D(3.0, Along + SegLen) });
			Col.Append({ Tint, Tint, Tint, Tint });
			Tan.Append({ FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false), FProcMeshTangent(Dir, false) });
			Tri.Append({ U, U + 1, U + 2, U + 1, U + 3, U + 2 });
		}
		Along += SegLen;
	}
	int32* Found = ChunkSection.Find(FIntPoint(PathIndex, Chunk));
	const int32 Section = Found ? *Found : ChunkSection.Add(FIntPoint(PathIndex, Chunk), NextSection++);
	Mesh->CreateMeshSection_LinearColor(Section, V, Tri, N, UV, {}, {}, {}, Col, Tan, false, false);
	if (!MaterialInUse)
	{
		MaterialInUse = TrailMaterial;
		// Debug (-LeafTrailVC on the command line): the engine's vertex colour material, to check the lines' colours
		// (vertex RGB) without the trail materials.
		static const bool bVertexColorDebug = FParse::Param(FCommandLine::Get(), TEXT("LeafTrailVC"));
		if (bVertexColorDebug)
		{
			if (UMaterialInterface* VC = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"))) MaterialInUse = VC;
		}
		if (!MaterialInUse && FallbackMaterial)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(FallbackMaterial, this);
			MID->SetVectorParameterValue(TEXT("Color"), TrailColor);
			MaterialInUse = MID;
		}
	}
	if (MaterialInUse) Mesh->SetMaterial(Section, MaterialInUse);
}

bool ATrailNetwork::FindRideStart(const FVector& P, float Reach, const FVector& PreferredDir, int32& OutPath, int32& OutIndex, int32 ExcludePath,
	float MinLeft, int32 Direction) const
{
	// W1: Direction -1 rides toward the path's start (the nest end): a laden ride home. MinLeft then counts the trail before
	// the point, and the heading is the path's reversed.
	const bool bBack = Direction < 0;
	const int32 R = FMath::CeilToInt(Reach / CellSize);
	const FIntVector C = Cell(P);
	double BestScore = -TNumericLimits<double>::Max();
	const double Reach2 = (double)Reach * Reach;
	// MinLeft: first each path's point nearest P (any point, the last too); a path with less than MinLeft after it is out.
	TMap<int32, TPair<double, int32>> Nearest;
	if (MinLeft > 0.f)
	{
		for (int32 X = -R; X <= R; ++X)
			for (int32 Y = -R; Y <= R; ++Y)
				for (int32 Z = -R; Z <= R; ++Z)
				{
					const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
					if (!List) continue;
					for (const FIntPoint& Ref : *List)
					{
						const double D2 = FVector::DistSquared(Paths[Ref.X].Points[Ref.Y].Pos, P);
						if (Ref.X == ExcludePath || D2 > Reach2 || (!bRouteTrails && Paths[Ref.X].bRoute)) continue;
						TPair<double, int32>& N = Nearest.FindOrAdd(Ref.X, TPair<double, int32>(TNumericLimits<double>::Max(), INDEX_NONE));
						if (D2 < N.Key) N = TPair<double, int32>(D2, Ref.Y);
					}
				}
	}
	auto Eligible = [&](int32 Path)
	{
		if (MinLeft <= 0.f) return true;
		const TPair<double, int32>* N = Nearest.Find(Path);
		const TArray<float>& Along = Paths[Path].Dist;
		return N && Along.IsValidIndex(N->Value) && (bBack ? Along[N->Value] : Along.Last() - Along[N->Value]) >= MinLeft;
	};
	for (int32 X = -R; X <= R; ++X)
		for (int32 Y = -R; Y <= R; ++Y)
			for (int32 Z = -R; Z <= R; ++Z)
			{
				const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
				if (!List) continue;
				for (const FIntPoint& Ref : *List)
				{
					const TArray<FTrailPoint>& Pts = Paths[Ref.X].Points;
					const double D2 = FVector::DistSquared(Pts[Ref.Y].Pos, P);
					if (Ref.X == ExcludePath || D2 > Reach2 || (bBack ? Ref.Y < 1 : Ref.Y + 1 >= Pts.Num()) || !Eligible(Ref.X)) continue;
					if (!bRouteTrails && Paths[Ref.X].bRoute) continue; // short routes off: the lines' route trails are not there
					const FVector Out = (Pts[FMath::Min(Ref.Y + 2, Pts.Num() - 1)].Pos - Pts[FMath::Max(Ref.Y - 1, 0)].Pos).GetSafeNormal() * (bBack ? -1.0 : 1.0);
					// A line's short route in reach always wins: +4 beats any heading (-1..1), distance (-0.5..0) and age, so a
					// ride takes the short way even facing back down an old detour.
					const double Score = FVector::DotProduct(Out, PreferredDir) - FMath::Sqrt(D2) / Reach * 0.5 + Ref.X * 0.01
						+ (Paths[Ref.X].bRoute ? 4.0 : 0.0);
					if (Score > BestScore)
					{
						BestScore = Score;
						OutPath = Ref.X;
						OutIndex = Ref.Y;
					}
				}
			}
	return BestScore > -TNumericLimits<double>::Max();
}

bool ATrailNetwork::FindRouteStart(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
	TFunctionRef<bool(const FVector&, const FVector&)> CanCross, int32& OutPath, int32& OutIndex) const
{
	int32 Path = INDEX_NONE, Index = INDEX_NONE;
	double Best = TNumericLimits<double>::Max();
	if (Paths.IsValidIndex(OwnPath) && Paths[OwnPath].Points.Num() > 0)
	{
		Path = OwnPath;
		Index = Paths[OwnPath].Points.Num() - 1;
		Best = Paths[OwnPath].Dist.IsValidIndex(Index) ? Paths[OwnPath].Dist[Index] : Best;
	}

	// Any trail point in reach that is nearer the nest along its path (another worker's scent line counts too).
	{
		const int32 R = FMath::CeilToInt(Reach / CellSize);
		const FIntVector C = Cell(P);
		const double Reach2 = (double)Reach * Reach;
		for (int32 X = -R; X <= R; ++X)
			for (int32 Y = -R; Y <= R; ++Y)
				for (int32 Z = -R; Z <= R; ++Z)
				{
					const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
					if (!List) continue;
					for (const FIntPoint& Ref : *List)
					{
						const FPath& Src = Paths[Ref.X];
						if (Src.bRoute && !bRouteTrails) continue; // short routes off: the lines' route trails are not there
						const FTrailPoint& Pt = Src.Points[Ref.Y];
						if (FVector::DistSquared(Pt.Pos, P) > Reach2 || FVector::DotProduct(Pt.Normal, Normal) < 0.3) continue;
						const double D = Src.Dist.IsValidIndex(Ref.Y) ? Src.Dist[Ref.Y] : TNumericLimits<double>::Max();
						if (D < Best && CanCross(P, Pt.Pos))
						{
							Best = D;
							Path = Ref.X;
							Index = Ref.Y;
						}
					}
				}
	}
	OutPath = Path;
	OutIndex = Index;
	return Path != INDEX_NONE;
}

void ATrailNetwork::FindForks(int32 Path, int32 ExcludePath, float Radius, TArray<uint8>& OutForks) const
{
	OutForks.Reset();
	if (!Paths.IsValidIndex(Path)) return;
	const TArray<FTrailPoint>& Pts = Paths[Path].Points;
	const int32 Num = Pts.Num();
	OutForks.Init(0, Num);
	const double Far = 1.6 * Radius;
	const int32 R = FMath::CeilToInt(Far / CellSize);
	// For each point, the other paths within Far and how near each comes.
	TArray<TArray<TPair<int32, float>>> Near;
	Near.SetNum(Num);
	for (int32 i = 0; i < Num; ++i)
	{
		const FIntVector C = Cell(Pts[i].Pos);
		for (int32 X = -R; X <= R; ++X)
			for (int32 Y = -R; Y <= R; ++Y)
				for (int32 Z = -R; Z <= R; ++Z)
				{
					const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
					if (!List) continue;
					for (const FIntPoint& Ref : *List)
					{
						if (Ref.X == Path || Ref.X == ExcludePath || (!bRouteTrails && Paths[Ref.X].bRoute)) continue;
						const float D = (float)FVector::Dist(Paths[Ref.X].Points[Ref.Y].Pos, Pts[i].Pos);
						if (D > Far) continue;
						TPair<int32, float>* Have = Near[i].FindByPredicate([&Ref](const TPair<int32, float>& E) { return E.Key == Ref.X; });
						if (Have) Have->Value = FMath::Min(Have->Value, D);
						else Near[i].Add({ Ref.X, D });
					}
				}
	}
	auto Dist = [&Near](int32 i, int32 Other)
	{
		const TPair<int32, float>* E = Near[i].FindByPredicate([Other](const TPair<int32, float>& X) { return X.Key == Other; });
		return E ? E->Value : TNumericLimits<float>::Max();
	};
	TSet<int32> Others;
	for (const TArray<TPair<int32, float>>& N : Near)
		for (const TPair<int32, float>& E : N) Others.Add(E.Key);
	const TArray<float>& Along = Paths[Path].Dist;
	auto Gap = [&Along](int32 A, int32 B) { return Along.IsValidIndex(A) && Along.IsValidIndex(B) ? FMath::Abs(Along[B] - Along[A]) : 0.f; };
	constexpr float Window = 300.f;
	for (const int32 Q : Others)
	{
		for (int32 i = 0; i + 1 < Num; ++i)
		{
			const float D0 = Dist(i, Q), D1 = Dist(i + 1, Q);
			if (D0 <= Radius && D1 > Radius)
			{
				// Leaves after i: a fork if it gets clear away before coming back.
				for (int32 j = i + 1; j < Num && Gap(i, j) <= Window; ++j)
				{
					const float Dj = Dist(j, Q);
					if (Dj <= Radius) break;
					if (Dj > Far) { OutForks[i] = 1; break; }
				}
			}
			else if (D0 > Radius && D1 <= Radius)
			{
				// Joins at i + 1: a fork if it came from clear away.
				for (int32 j = i; j >= 0 && Gap(j, i + 1) <= Window; --j)
				{
					const float Dj = Dist(j, Q);
					if (Dj <= Radius) break;
					if (Dj > Far) { OutForks[i + 1] = 1; break; }
				}
			}
		}
	}
}

void ATrailNetwork::BuildReturnRoute(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
	TFunctionRef<bool(const FVector&, const FVector&)> CanCross, TArray<FTrailPoint>& OutRoute) const
{
	OutRoute.Reset();
	int32 Path = INDEX_NONE, Index = INDEX_NONE;
	if (!FindRouteStart(P, Normal, OwnPath, Reach, CanCross, Path, Index)) return;

	// Back along that path to the nest, cutting out loops.
	constexpr double LoopReach = 35.0;
	const int32 LR = FMath::CeilToInt(LoopReach / CellSize);
	const FPath& Src = Paths[Path];
	TArray<FTrailPoint> Rev;
	Rev.Add({ P, Normal });
	for (int32 i = Index; i >= 0;)
	{
		const FTrailPoint& Here = Src.Points[i];
		Rev.Add(Here);
		if (i == 0) break;
		int32 Jump = i - 1;
		const FIntVector C = Cell(Here.Pos);
		for (int32 X = -LR; X <= LR; ++X)
			for (int32 Y = -LR; Y <= LR; ++Y)
				for (int32 Z = -LR; Z <= LR; ++Z)
				{
					const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z));
					if (!List) continue;
					for (const FIntPoint& Ref : *List)
					{
						if (Ref.X != Path || Ref.Y >= i - 3 || Ref.Y >= Jump) continue;
						const FTrailPoint& Pt = Src.Points[Ref.Y];
						if (FVector::DistSquared(Pt.Pos, Here.Pos) <= LoopReach * LoopReach && FVector::DotProduct(Pt.Normal, Here.Normal) > 0.5
							&& CanCross(Here.Pos, Pt.Pos))
						{
							Jump = Ref.Y;
						}
					}
				}
		i = Jump;
	}
	Algo::Reverse(Rev);
	OutRoute = MoveTemp(Rev);
}

// --- Short routes (P2) ---
namespace
{
	constexpr double TrailHeight = 1.5;      // trail points ride this high on the walking field (FAntMoveTuning::RideHeight)
	constexpr double ChordSpacing = 5.0;     // the quick test samples the straight chord every 5 cm
	constexpr double LaySpacing = 4.0;       // the strict test lays a point every 4 cm
	constexpr double CheckSpacing = 1.25;    // and checks every laid segment every 1.25 cm
	constexpr double BandBelow = 1.25;       // a checked sample may lie this far below the trail height (0.25 cm off the wood)
	constexpr double BandAboveMax = 1.5;     // and this far above it at most (the third re-review: 2 before)
	constexpr double BandAboveFrac = 0.1;    // or this fraction of the thinner branch's radius at the step, if less

	/** The radius of branch B near P (its nearest sample's); the ground counts as very thick. */
	double RadiusNear(const FTreeSkeleton& Sk, int32 B, const FVector& P)
	{
		if (!Sk.Branches.IsValidIndex(B)) return 1.0e6;
		const FTreeBranch& Br = Sk.Branches[B];
		double Best = TNumericLimits<double>::Max();
		double R = 1.0e6;
		for (int32 i = 0; i < Br.Samples.Num(); ++i)
		{
			const double D2 = FVector::DistSquared(P, Br.Samples[i]);
			if (D2 < Best)
			{
				Best = D2;
				R = Br.SampleRadius.IsValidIndex(i) ? Br.SampleRadius[i] : R;
			}
		}
		return R;
	}
	constexpr double MaxHop = 6.0;           // every sample of the straight step lies within this of the walking surface
	                                         // (the quick test) and every laid point lands within this of it (the strict one)
	constexpr double ShortcutFacing = 0.5;   // the surface faces within 60 degrees of the way the step's ends face
	constexpr double LoopStepReach = 35.0;   // BuildReturnRoute's loop steps (LoopReach)
	constexpr double StartReach = 30.0;      // the route starts at the walk's point nearest P, at most this far from it
	constexpr int32 MaxStepsPerPoint = 24;   // straight steps queued per settled point (the ones that save the most)
	constexpr int32 MaxRounds = 64;          // lazy search rounds; the last uses accepted steps only (FShortRouteRules::MaxMs
	                                         // also ends the testing)
	constexpr int32 MaxScanPerPoint = 1500;  // points looked at per point when finding its steps (laps over one spot)

	uint64 PairKey(int32 A, int32 B) { return (uint64(uint32(FMath::Min(A, B))) << 32) | uint64(uint32(FMath::Max(A, B))); }

	/** The quick test, before the strict one: every 5 cm the straight chord lies within 6 cm of the walking surface (the
	 *  trail's height), the surface faces the way the ends face, and the nearest branch only passes to a joined one. */
	bool ChordHolds(const FTreeField& F, const FTreeSkeleton& Sk, const FTrailPoint& A, const FTrailPoint& B)
	{
		const double Len = FVector::Dist(A.Pos, B.Pos);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt(Len / ChordSpacing));
		int32 Branch = INDEX_NONE;
		F.Distance(A.Pos, &Branch);
		for (int32 k = 1; k < Steps; ++k)
		{
			const double T = double(k) / Steps;
			const FVector X = FMath::Lerp(A.Pos, B.Pos, T);
			double D = 0.0;
			const FVector G = F.RawGradient(X, &D);
			if (FMath::Abs(D - TrailHeight) > MaxHop || G.SizeSquared() < 1e-10) return false;
			const FVector Expect = FMath::Lerp(A.Normal, B.Normal, T).GetSafeNormal();
			if (FVector::DotProduct(G.GetUnsafeNormal(), Expect) < ShortcutFacing) return false;
			int32 Here = INDEX_NONE;
			F.Distance(X, &Here);
			if (!ATrailNetwork::BranchesJoined(Sk, F.GroundZ, Branch, Here, X)) return false;
			Branch = Here;
		}
		int32 AtB = INDEX_NONE;
		F.Distance(B.Pos, &AtB);
		return ATrailNetwork::BranchesJoined(Sk, F.GroundZ, Branch, AtB, B.Pos);
	}
}

bool ATrailNetwork::BranchesJoined(const FTreeSkeleton& Sk, double GroundZ, int32 A, int32 B, const FVector& At)
{
	if (A == B) return true;
	const bool bA = Sk.Branches.IsValidIndex(A), bB = Sk.Branches.IsValidIndex(B);
	if (!bA && !bB) return true;
	if (!bA || !bB)
	{
		// The ground and a trunk or root, at the tree's foot.
		return Sk.Branches[bA ? A : B].Level <= 0 && At.Z - GroundZ < 150.0;
	}
	int32 Child = INDEX_NONE;
	if (Sk.Branches[A].Parent == B) Child = A;
	else if (Sk.Branches[B].Parent == A) Child = B;
	if (Child == INDEX_NONE) return false;
	// A branch and its parent, only at their junction ring: where the child's axis comes out of the parent's surface
	// (its first sample farther from the parent's axis, taken as straight there, than the parent's radius; for a child
	// that carries straight on, its start), within the child's radius there plus its blend (or fillet) radius plus 4 cm.
	// Not where the two merely run close, however near the child's start.
	const FTreeBranch& C = Sk.Branches[Child];
	if (C.Samples.Num() == 0 || !Sk.Branches.IsValidIndex(C.Parent)) return false;
	float ParentR = 0.f;
	FVector ParentTan = FVector::UpVector;
	const FVector ParentAt = TreeSkeleton::SampleAt(Sk.Branches[C.Parent], C.ParentT, &ParentR, &ParentTan);
	ParentTan = ParentTan.GetSafeNormal();
	// Where the axis crosses the parent's radius, between the two samples either side of it.
	auto Out = [&](int32 k)
	{
		const FVector Off = C.Samples[k] - ParentAt;
		return (Off - ParentTan * FVector::DotProduct(Off, ParentTan)).Size();
	};
	FVector Ring = C.Samples[0];
	double ChildR = C.SampleRadius.Num() > 0 ? C.SampleRadius[0] : 0.0;
	for (int32 k = 1; k < C.Samples.Num(); ++k)
	{
		const double O1 = Out(k);
		if (O1 < ParentR) continue;
		const double O0 = Out(k - 1);
		const double T = O1 > O0 + 1e-6 ? FMath::Clamp((ParentR - O0) / (O1 - O0), 0.0, 1.0) : 1.0;
		Ring = FMath::Lerp(C.Samples[k - 1], C.Samples[k], T);
		ChildR = C.SampleRadius.IsValidIndex(k) ? FMath::Lerp((double)C.SampleRadius[k - 1], (double)C.SampleRadius[k], T) : ChildR;
		break;
	}
	const double Within = ChildR + FMath::Max((double)C.BlendK, (double)C.FilletK) + 4.0;
	if (FVector::DistSquared(At, Ring) <= Within * Within) return true;
	// With a fillet the seam is spread over its zone round the point where the axis leaves the parent.
	return C.FilletK > 0.f && C.FilletOuter > 0.f && FVector::DistSquared(At, C.FilletCenter) <= FMath::Square(C.FilletInner + ChildR);
}

bool ATrailNetwork::CheckShortcut(const FTreeField& F, const FTreeSkeleton& Sk, const FTrailPoint& A, const FTrailPoint& B,
	TArray<FTrailPoint>* OutLaid, double* OutLength, const TCHAR** OutWhy, double* OutMaxAbove)
{
	if (OutMaxAbove) *OutMaxAbove = -1.0e9;
	auto Fail = [OutWhy](const TCHAR* Why)
	{
		if (OutWhy) *OutWhy = Why;
		return false;
	};
	// The step's two ends face the same way (as the search asks of every step), also for a step too short to lay points.
	if (FVector::DotProduct(A.Normal.GetSafeNormal(), B.Normal.GetSafeNormal()) < ShortcutFacing) return Fail(TEXT("its ends face different ways"));
	const double Len = FVector::Dist(A.Pos, B.Pos);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / LaySpacing));
	TArray<FTrailPoint, TInlineAllocator<64>> Pts;
	Pts.Add(A);
	// Points every 4 cm, moved onto the walking field at the trail's height (Newton steps, as FTreeField::Project), each
	// starting from where the one before landed relative to the straight line.
	FVector Offset = FVector::ZeroVector;
	for (int32 k = 1; k < Steps; ++k)
	{
		const double T = double(k) / Steps;
		const FVector X = FMath::Lerp(A.Pos, B.Pos, T);
		FVector Q = X + Offset, G = FVector::ZeroVector;
		bool bOn = false;
		for (int32 It = 0; It < 6; ++It)
		{
			double D = 0.0;
			G = F.RawGradient(Q, &D);
			const double GL2 = G.SizeSquared();
			if (GL2 < 1e-10) break;
			const double Err = D - TrailHeight;
			if (FMath::Abs(Err) < 0.05)
			{
				bOn = true;
				break;
			}
			FVector Step = G * (Err / GL2);
			const double MaxStep = FMath::Max(FMath::Abs(Err) * 2.0, 1.0);
			if (Step.SizeSquared() > MaxStep * MaxStep) Step *= MaxStep / Step.Size();
			Q -= Step;
		}
		if (!bOn) return Fail(TEXT("a point will not land on the bark"));
		if (FVector::DistSquared(Q, X) > MaxHop * MaxHop) return Fail(TEXT("a point lands too far from the straight line"));
		Offset = Q - X;
		const FVector N = G.GetSafeNormal();
		const FVector Expect = FMath::Lerp(A.Normal, B.Normal, T).GetSafeNormal();
		if (FVector::DotProduct(N, Expect) < ShortcutFacing) return Fail(TEXT("the bark faces another way"));
		Pts.Add({ Q, N });
	}
	Pts.Add(B);
	// Every segment the follower will walk, densely: on the bark (not in the wood, not in the air), on joined branches.
	int32 Branch = INDEX_NONE, BranchB = INDEX_NONE;
	const double DA = F.Distance(A.Pos, &Branch);
	const double DB = F.Distance(B.Pos, &BranchB);
	// How far above the trail's height a segment may rise (over a crease where two branches meet): 1.5 cm, or a tenth of
	// the thinner branch's radius at the step (its ends and any branch it crosses onto), whichever is less.
	double Thinnest = FMath::Min(RadiusNear(Sk, Branch, A.Pos), RadiusNear(Sk, BranchB, B.Pos));
	auto Allow = [&Thinnest]() { return FMath::Min(BandAboveMax, BandAboveFrac * Thinnest); };
	double L = 0.0;
	for (int32 s = 1; s < Pts.Num(); ++s)
	{
		const FVector P0 = Pts[s - 1].Pos, P1 = Pts[s].Pos;
		const double SegLen = FVector::Dist(P0, P1);
		L += SegLen;
		// A scripted walk lies on the bark itself (D 0), a scout's at the trail's height: the segments touching the step's
		// own ends may sit as low as those ends, but never inside the wood (0.5 mm for rounding).
		const double EndD = s == 1 ? DA : (s == Pts.Num() - 1 ? DB : TrailHeight);
		const double Low = FMath::Max(FMath::Min(TrailHeight - BandBelow, EndD - 0.25), -0.05);
		const int32 N = FMath::Max(1, FMath::CeilToInt(SegLen / CheckSpacing));
		for (int32 j = 1; j <= N; ++j)
		{
			int32 Here = INDEX_NONE;
			const FVector X = FMath::Lerp(P0, P1, double(j) / N);
			const double D = F.Distance(X, &Here);
			if (!BranchesJoined(Sk, F.GroundZ, Branch, Here, X))
			{
				return Fail(TEXT("a segment crosses to a branch not joined to this one there"));
			}
			if (Here != Branch) Thinnest = FMath::Min(Thinnest, RadiusNear(Sk, Here, X));
			Branch = Here;
			const double High = FMath::Max(TrailHeight, EndD) + Allow();
			if (OutMaxAbove) *OutMaxAbove = FMath::Max(*OutMaxAbove, D - FMath::Max(TrailHeight, EndD));
			if (D < Low) return Fail(TEXT("a segment cuts into the wood"));
			if (D > High) return Fail(TEXT("a segment leaves the bark"));
		}
	}
	if (OutLaid)
	{
		for (int32 s = 1; s + 1 < Pts.Num(); ++s) OutLaid->Add(Pts[s]);
	}
	if (OutLength) *OutLength = L;
	if (OutWhy) *OutWhy = TEXT("ok");
	return true;
}

namespace
{
	FIntVector LocalCell(const FVector& X, double R)
	{
		return FIntVector(FMath::FloorToInt(X.X / R), FMath::FloorToInt(X.Y / R), FMath::FloorToInt(X.Z / R));
	}
}

void ATrailNetwork::FindPointSteps(const TArray<FTrailPoint>& Pts, const TArray<float>& Dist, const TMap<FIntVector, TArray<int32>>& Local,
	double R, double Detour, int32 u, TArray<FShortSearch::FStep>& OutSteps, bool& bScanCapped)
{
	auto DistAt = [&Dist](int32 i) { return Dist.IsValidIndex(i) ? (double)Dist[i] : 0.0; };
	struct FCand { double Save; int32 V; double D; };
	auto KeepMost = [](const FCand& P, const FCand& Q) { return P.Save < Q.Save; }; // min-heap on the saving
	TArray<FCand, TInlineAllocator<MaxStepsPerPoint>> Cands;
	const FTrailPoint& A = Pts[u];
	int32 Scanned = 0;
	const FIntVector Here = LocalCell(A.Pos, R);
	for (int32 X = -1; X <= 1 && Scanned < MaxScanPerPoint; ++X)
		for (int32 Y = -1; Y <= 1 && Scanned < MaxScanPerPoint; ++Y)
			for (int32 Z = -1; Z <= 1 && Scanned < MaxScanPerPoint; ++Z)
			{
				const TArray<int32>* List = Local.Find(Here + FIntVector(X, Y, Z));
				if (!List) continue;
				for (const int32 v : *List)
				{
					if (++Scanned > MaxScanPerPoint)
					{
						bScanCapped = true;
						break;
					}
					if (FMath::Abs(v - u) <= 3) continue;
					const FTrailPoint& B = Pts[v];
					const double D2 = FVector::DistSquared(A.Pos, B.Pos);
					if (D2 > R * R) continue;
					const double D = FMath::Sqrt(D2);
					const double Walked = FMath::Abs(DistAt(u) - DistAt(v));
					if (D > LoopStepReach && Walked < FMath::Max(D * Detour, D + 25.0)) continue;
					if (Walked <= D + 1.0) continue; // saves nothing
					if (FVector::DotProduct(A.Normal, B.Normal) < ShortcutFacing) continue;
					const FCand Cand{ Walked - D, v, D };
					if (Cands.Num() < MaxStepsPerPoint)
					{
						Cands.HeapPush(Cand, KeepMost);
					}
					else if (Cand.Save > Cands.HeapTop().Save)
					{
						FCand Dropped;
						Cands.HeapPop(Dropped, KeepMost);
						Cands.HeapPush(Cand, KeepMost);
					}
				}
			}
	for (const FCand& C : Cands) OutSteps.Add({ C.V, C.D });
}

void ATrailNetwork::SearchShortRoute(int32 OwnPath, int32 Start, const ATreeActor& Tree, const FShortRouteRules& Rules,
	TArray<int32>& OutChain, FShortRouteStats& St) const
{
	const double T0 = FPlatformTime::Seconds();
	OutChain.Reset();
	FShortSearch& S = ShortSearch;
	const FPath& Src = Paths[OwnPath];
	const TArray<FTrailPoint>& Pts = Src.Points;
	const int32 N = Pts.Num();
	// Steps tested on this walk before (the walk home, then the line) are reused while the walk and rules are the same.
	if (S.Path != OwnPath || S.NumPoints != N || S.Shape != Tree.GetShapeVersion() || S.Reach != Rules.Reach || S.Detour != Rules.Detour)
	{
		S = FShortSearch();
		S.Path = OwnPath;
		S.NumPoints = N;
		S.Shape = Tree.GetShapeVersion();
		S.Reach = Rules.Reach;
		S.Detour = Rules.Detour;
	}
	const FTreeField& F = Tree.GetField();
	const FTreeSkeleton& Sk = Tree.GetSkeleton();
	auto DistAt = [&Src](int32 i) { return Src.Dist.IsValidIndex(i) ? (double)Src.Dist[i] : 0.0; };

	// Each point's straight steps: loop steps (any return within 35 cm) and longer ones across a detour, the 24 that save
	// the most. Built once per walk and kept with the tested steps (refused ones are skipped in the search, not here), so
	// the walk home and the line search the same graph. The scan per point stops after MaxScanPerPoint points (a walk
	// that laps one spot many times), and the 24 are kept in a small heap, not sorted out of all candidates.
	if (S.First.Num() != N + 1)
	{
		S.First.SetNumUninitialized(N + 1);
		S.Steps.Reset();
		const double R = FMath::Max((double)Rules.Reach, 1.0);
		TMap<FIntVector, TArray<int32>> Local;
		for (int32 i = 0; i < N; ++i) Local.FindOrAdd(LocalCell(Pts[i].Pos, R)).Add(i);
		const double Detour = FMath::Max((double)Rules.Detour, 1.0);
		for (int32 u = 0; u < N; ++u)
		{
			S.First[u] = S.Steps.Num();
			FindPointSteps(Pts, Src.Dist, Local, R, Detour, u, S.Steps, S.bScanCapped);
		}
		S.First[N] = S.Steps.Num();
		St.GraphMs = (FPlatformTime::Seconds() - T0) * 1000.0;
	}
	const TArray<int32>& First = S.First;
	const TArray<FShortSearch::FStep>& Steps = S.Steps;
	using FStep = FShortSearch::FStep;
	St.Queued = Steps.Num();
	St.bCapped |= S.bScanCapped;

	// Lazy shortest path: A* from the start to the nest (point 0) where a step not yet tested counts at its chord length
	// (never more than its true length) and a tested one at its laid length; then the steps on the route found are tested,
	// and the search runs again, until a route made only of accepted steps comes out. That route is the shortest over
	// accepted steps, and only steps that were ever on a shortest candidate route are tested. The estimate is the straight
	// distance to the nest point (no way there is shorter).
	const FVector Goal = Pts[0].Pos;
	TArray<double> Cost;
	TArray<int32> Prev;
	TArray<uint8> Done;
	struct FItem { double F; double G; int32 I; int32 From; bool bStep; };
	auto Less = [](const FItem& A, const FItem& B) { return A.F < B.F; };
	TArray<FItem> Heap;
	TSet<uint64> Untestable;        // past the test cap in this call: treated as refused, not remembered
	TArray<int32> Chain;
	const int32 KnownBefore = S.Known.Num();
	// The line right after the walk home (or the other way round): a start on the last route found takes that route's
	// rest, so the scout and its line go the same way (a part of a shortest route is a shortest route).
	if (const int32 At = S.LastChain.Find(Start); At != INDEX_NONE)
	{
		OutChain.Append(S.LastChain.GetData(), At + 1);
		St.Reused = KnownBefore;
		St.bCached = true;
		St.bShared = true;
		St.SearchMs = (FPlatformTime::Seconds() - T0) * 1000.0;
		return;
	}
	auto OutOfTime = [&]() { return Rules.MaxMs > 0.f && (FPlatformTime::Seconds() - T0) * 1000.0 > Rules.MaxMs; };
	// One step's quick test, then the strict one; remembered either way (its laid length, or -1 if refused).
	auto TestStep = [&](int32 a, int32 b, uint64 Key)
	{
		++St.Tests;
		const double TestT0 = FPlatformTime::Seconds();
		const FTrailPoint& A = Pts[FMath::Min(a, b)];
		const FTrailPoint& B = Pts[FMath::Max(a, b)];
		double Laid = -1.0;
		if (ChordHolds(F, Sk, A, B))
		{
			++St.Laid;
			TArray<FTrailPoint> Way;
			double L = 0.0;
			if (CheckShortcut(F, Sk, A, B, &Way, &L))
			{
				Laid = L;
				S.Laid.Add(Key, MoveTemp(Way));
			}
		}
		if (Laid < 0.0) ++St.Rejected;
		S.Known.Add(Key, Laid);
		St.TestMs += (FPlatformTime::Seconds() - TestT0) * 1000.0;
		return Laid;
	};
	// Loops first: back from the start, at each point the step to the earliest point within 35 cm (BuildReturnRoute's loop
	// rule) that saves at least 25 cm and passes, up to 4 tried per point; then on from where it lands. Tested before the
	// search, so a search that runs out of time (and ends on accepted steps only) still cuts the walk's loops and laps.
	for (int32 u = Start; u > 0;)
	{
		int32 Next = u - 1;
		TArray<int32, TInlineAllocator<24>> Back;
		for (int32 k = First[u]; k < First[u + 1]; ++k)
		{
			const FStep& Step = Steps[k];
			if (Step.V >= u - 3 || Step.D > LoopStepReach || DistAt(u) - DistAt(Step.V) - Step.D < 25.0) continue;
			Back.Add(k);
		}
		Back.Sort([&Steps](int32 X, int32 Y) { return Steps[X].V < Steps[Y].V; });
		int32 Tried = 0;
		for (const int32 k : Back)
		{
			const int32 v = Steps[k].V;
			const uint64 Key = PairKey(u, v);
			double Laid;
			if (const double* K = S.Known.Find(Key))
			{
				Laid = *K;
			}
			else
			{
				if (Tried >= 4 || St.Tests >= Rules.MaxTests || OutOfTime()) break;
				++Tried;
				Laid = TestStep(u, v, Key);
			}
			if (Laid >= 0.0)
			{
				Next = v;
				break;
			}
		}
		u = Next;
	}
	for (int32 Round = 0; Round < MaxRounds; ++Round)
	{
		++St.Rounds;
		// The last round, or past the test cap: accepted steps only, so the route it finds is final.
		const bool bOnlyKnown = Round == MaxRounds - 1 || St.bCapped;
		Cost.Init(TNumericLimits<double>::Max(), N);
		Prev.Init(INDEX_NONE, N);
		Done.Init(0, N);
		Heap.Reset();
		Cost[Start] = 0.0;
		Heap.HeapPush(FItem{ FVector::Dist(Pts[Start].Pos, Goal), 0.0, Start, INDEX_NONE, false }, Less);
		while (Heap.Num() > 0)
		{
			FItem Item;
			Heap.HeapPop(Item, Less);
			const int32 u = Item.I;
			if (Done[u]) continue;
			Done[u] = 1;
			Prev[u] = Item.From;
			if (u == 0) break;
			auto Relax = [&](int32 v, double Len, bool bStep)
			{
				const double C = Item.G + Len;
				if (Done[v] || C >= Cost[v] - 1e-6) return;
				Cost[v] = C;
				Heap.HeapPush(FItem{ C + FVector::Dist(Pts[v].Pos, Goal), C, v, u, bStep }, Less);
			};
			if (u > 0) Relax(u - 1, FVector::Dist(Pts[u].Pos, Pts[u - 1].Pos), false);
			if (u + 1 < N) Relax(u + 1, FVector::Dist(Pts[u].Pos, Pts[u + 1].Pos), false);
			for (int32 k = First[u]; k < First[u + 1]; ++k)
			{
				const FStep& Step = Steps[k];
				const uint64 Key = PairKey(u, Step.V);
				double Len = Step.D;
				if (const double* K = S.Known.Find(Key))
				{
					if (*K < 0.0) continue;
					Len = *K;
				}
				else if (bOnlyKnown || Untestable.Contains(Key))
				{
					continue;
				}
				Relax(Step.V, Len, true);
			}
		}
		if (!Done[0]) break; // cannot happen: the walk itself always reaches the nest
		Chain.Reset();
		for (int32 v = 0; v != INDEX_NONE && Chain.Num() <= N; v = Prev[v]) Chain.Add(v);
		// Test the steps on this route that are not known yet.
		int32 Fresh = 0;
		for (int32 s = 1; s < Chain.Num(); ++s)
		{
			const int32 a = Chain[s - 1], b = Chain[s];
			if (FMath::Abs(a - b) == 1) continue; // along the walk
			const uint64 Key = PairKey(a, b);
			if (S.Known.Contains(Key)) continue;
			++Fresh;
			// Out of tests or out of time: this step and every later one count as refused in this call (not remembered), and
			// the next round is the last, over accepted steps only.
			const bool bOutOfTime = OutOfTime();
			if (St.Tests >= Rules.MaxTests || bOutOfTime)
			{
				St.bCapped = true;
				St.bOutOfTime |= bOutOfTime;
				Untestable.Add(Key);
				continue;
			}
			TestStep(a, b, Key);
		}
		if (Fresh == 0)
		{
			// Every step on the route is accepted (and counted at its laid length): this is the route.
			OutChain = MoveTemp(Chain);
			break;
		}
	}
	if (OutChain.Num() == 0 || OutChain.Last() != Start)
	{
		// Cannot happen (the last round uses accepted steps only); the walk alone, nest first, is always valid.
		OutChain.Reset();
		for (int32 v = 0; v <= Start; ++v) OutChain.Add(v);
		St.bCapped = true;
	}
	S.LastChain = OutChain;
	// P2/R1: a chain cut short by MaxMs is kept for the walk home and the line (they must go the same way), but a sliced
	// search (the cut arc) does not take it: it searches on to the end.
	S.bLastChainComplete = !St.bOutOfTime;
	// Tested steps are facts and stay; a sliced search half done starts its rounds again over them.
	S.Resume = FShortSearch::FResume();
	St.Reused = KnownBefore;
	St.bCached = KnownBefore > 0;
	St.SearchMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}

bool ATrailNetwork::SearchShortRouteSliced(int32 OwnPath, int32 Start, const ATreeActor& Tree, const FShortRouteRules& Rules,
	TArray<int32>& OutChain, FShortRouteStats& St) const
{
	const double T0 = FPlatformTime::Seconds();
	OutChain.Reset();
	FShortSearch& S = ShortSearch;
	const FPath& Src = Paths[OwnPath];
	const TArray<FTrailPoint>& Pts = Src.Points;
	const int32 N = Pts.Num();
	if (S.Path != OwnPath || S.NumPoints != N || S.Shape != Tree.GetShapeVersion() || S.Reach != Rules.Reach || S.Detour != Rules.Detour)
	{
		S = FShortSearch();
		S.Path = OwnPath;
		S.NumPoints = N;
		S.Shape = Tree.GetShapeVersion();
		S.Reach = Rules.Reach;
		S.Detour = Rules.Detour;
	}
	const FTreeField& F = Tree.GetField();
	const FTreeSkeleton& Sk = Tree.GetSkeleton();
	auto DistAt = [&Src](int32 i) { return Src.Dist.IsValidIndex(i) ? (double)Src.Dist[i] : 0.0; };
	using FStep = FShortSearch::FStep;
	using FItem = FShortSearch::FItem;
	FShortSearch::FResume& R = S.Resume;

	// A route that ran to the end on this walk (the start on it): its rest, as SearchShortRoute shares it. A timed-out
	// one is not taken (P2/R1: drop a timed-out LastChain).
	if (S.bLastChainComplete)
	{
		if (const int32 At = S.LastChain.Find(Start); At != INDEX_NONE)
		{
			OutChain.Append(S.LastChain.GetData(), At + 1);
			St.Reused = S.Known.Num();
			St.bCached = true;
			St.bShared = true;
			St.Frames = 1;
			St.SearchMs = (FPlatformTime::Seconds() - T0) * 1000.0;
			return true;
		}
	}
	if (!R.bActive || R.Start != Start)
	{
		R = FShortSearch::FResume();
		R.bActive = true;
		R.Start = Start;
		R.KnownBefore = S.Known.Num();
		R.Phase = S.First.Num() == N + 1 ? 1 : 0;
		R.LoopU = Start;
	}
	++R.Frames;
	const double Slice = FMath::Max((double)Rules.SliceMs, 0.1);
	auto Over = [&]() { return (FPlatformTime::Seconds() - T0) * 1000.0 >= Slice; };
	auto Fill = [&]()
	{
		St.Tests = R.Tests;
		St.Laid = R.Laid;
		St.Rejected = R.Rejected;
		St.Rounds = R.Rounds;
		St.bCapped = R.bCapped;
		St.Queued = S.Steps.Num();
		St.Reused = R.KnownBefore;
		St.bCached = R.KnownBefore > 0;
		St.Frames = R.Frames;
		St.SearchMs = R.Ms;
		St.GraphMs = R.GraphMs;
		St.TestMs = R.TestMs;
	};
	auto Pause = [&]()
	{
		R.Ms += (FPlatformTime::Seconds() - T0) * 1000.0;
		Fill();
		St.bPending = true;
		return false;
	};
	auto TestStep = [&](int32 a, int32 b, uint64 Key)
	{
		++R.Tests;
		const double TestT0 = FPlatformTime::Seconds();
		const FTrailPoint& A = Pts[FMath::Min(a, b)];
		const FTrailPoint& B = Pts[FMath::Max(a, b)];
		double Laid = -1.0;
		if (ChordHolds(F, Sk, A, B))
		{
			++R.Laid;
			TArray<FTrailPoint> Way;
			double L = 0.0;
			if (CheckShortcut(F, Sk, A, B, &Way, &L))
			{
				Laid = L;
				S.Laid.Add(Key, MoveTemp(Way));
			}
		}
		if (Laid < 0.0) ++R.Rejected;
		S.Known.Add(Key, Laid);
		R.TestMs += (FPlatformTime::Seconds() - TestT0) * 1000.0;
		return Laid;
	};

	// 0. The candidate graph (SearchShortRoute's, point by point; S.First is set only when it is whole).
	if (R.Phase == 0)
	{
		const double G0 = FPlatformTime::Seconds();
		const double Reach = FMath::Max((double)Rules.Reach, 1.0);
		if (R.GraphU == 0)
		{
			R.First.SetNumUninitialized(N + 1);
			R.Steps.Reset();
			R.Local.Reset();
			for (int32 i = 0; i < N; ++i) R.Local.FindOrAdd(LocalCell(Pts[i].Pos, Reach)).Add(i);
		}
		const double Detour = FMath::Max((double)Rules.Detour, 1.0);
		while (R.GraphU < N)
		{
			R.First[R.GraphU] = R.Steps.Num();
			FindPointSteps(Pts, Src.Dist, R.Local, Reach, Detour, R.GraphU, R.Steps, R.bScanCapped);
			++R.GraphU;
			if ((R.GraphU & 31) == 0 && Over()) break;
		}
		R.GraphMs += (FPlatformTime::Seconds() - G0) * 1000.0;
		if (R.GraphU < N) return Pause();
		R.First[N] = R.Steps.Num();
		S.First = MoveTemp(R.First);
		S.Steps = MoveTemp(R.Steps);
		S.bScanCapped = R.bScanCapped;
		R.Local.Empty();
		R.Phase = 1;
	}
	const TArray<int32>& First = S.First;
	const TArray<FStep>& Steps = S.Steps;
	R.bCapped |= S.bScanCapped;

	// 1. Loops first, as SearchShortRoute (stopped before a test when the slice is used up; resumed at the same point).
	if (R.Phase == 1)
	{
		for (int32 u = R.LoopU; u > 0;)
		{
			int32 Next = u - 1;
			TArray<int32, TInlineAllocator<24>> Back;
			for (int32 k = First[u]; k < First[u + 1]; ++k)
			{
				const FStep& Step = Steps[k];
				if (Step.V >= u - 3 || Step.D > LoopStepReach || DistAt(u) - DistAt(Step.V) - Step.D < 25.0) continue;
				Back.Add(k);
			}
			Back.Sort([&Steps](int32 X, int32 Y) { return Steps[X].V < Steps[Y].V; });
			for (const int32 k : Back)
			{
				const int32 v = Steps[k].V;
				const uint64 Key = PairKey(u, v);
				double Laid;
				if (const double* K = S.Known.Find(Key))
				{
					Laid = *K;
				}
				else
				{
					if (R.LoopTried >= 4 || R.Tests >= Rules.MaxTests) break;
					if (Over())
					{
						R.LoopU = u;
						return Pause();
					}
					++R.LoopTried;
					Laid = TestStep(u, v, Key);
				}
				if (Laid >= 0.0)
				{
					Next = v;
					break;
				}
			}
			u = Next;
			R.LoopTried = 0;
		}
		R.Phase = 2;
		R.Round = 0;
		R.bHeapInit = false;
	}

	// 2 and 3. The lazy rounds, A* then the found route's untested steps; both resumable.
	const FVector Goal = Pts[0].Pos;
	auto Less = [](const FItem& A, const FItem& B) { return A.F < B.F; };
	while (R.Phase == 2 || R.Phase == 3)
	{
		if (R.Phase == 2)
		{
			if (!R.bHeapInit)
			{
				if (R.Round >= MaxRounds)
				{
					R.Phase = 4;
					break;
				}
				++R.Rounds;
				R.bOnlyKnown = R.Round == MaxRounds - 1 || R.bCapped;
				R.Cost.Init(TNumericLimits<double>::Max(), N);
				R.Prev.Init(INDEX_NONE, N);
				R.Done.Init(0, N);
				R.Heap.Reset();
				R.Cost[Start] = 0.0;
				R.Heap.HeapPush(FItem{ FVector::Dist(Pts[Start].Pos, Goal), 0.0, Start, INDEX_NONE, false }, Less);
				R.bHeapInit = true;
			}
			int32 Pops = 0;
			while (R.Heap.Num() > 0)
			{
				FItem Item;
				R.Heap.HeapPop(Item, Less);
				const int32 u = Item.I;
				if (R.Done[u]) continue;
				R.Done[u] = 1;
				R.Prev[u] = Item.From;
				if (u == 0) break;
				auto Relax = [&](int32 v, double Len, bool bStep)
				{
					const double C = Item.G + Len;
					if (R.Done[v] || C >= R.Cost[v] - 1e-6) return;
					R.Cost[v] = C;
					R.Heap.HeapPush(FItem{ C + FVector::Dist(Pts[v].Pos, Goal), C, v, u, bStep }, Less);
				};
				if (u > 0) Relax(u - 1, FVector::Dist(Pts[u].Pos, Pts[u - 1].Pos), false);
				if (u + 1 < N) Relax(u + 1, FVector::Dist(Pts[u].Pos, Pts[u + 1].Pos), false);
				for (int32 k = First[u]; k < First[u + 1]; ++k)
				{
					const FStep& Step = Steps[k];
					const uint64 Key = PairKey(u, Step.V);
					double Len = Step.D;
					if (const double* K = S.Known.Find(Key))
					{
						if (*K < 0.0) continue;
						Len = *K;
					}
					else if (R.bOnlyKnown || R.Untestable.Contains(Key))
					{
						continue;
					}
					Relax(Step.V, Len, true);
				}
				if ((++Pops & 127) == 0 && Over()) return Pause();
			}
			R.bHeapInit = false;
			if (!R.Done[0])
			{
				R.Phase = 4; // cannot happen: the walk itself always reaches the nest
				break;
			}
			R.Chain.Reset();
			for (int32 v = 0; v != INDEX_NONE && R.Chain.Num() <= N; v = R.Prev[v]) R.Chain.Add(v);
			R.TestS = 1;
			R.Fresh = 0;
			R.Phase = 3;
		}
		if (R.Phase == 3)
		{
			for (; R.TestS < R.Chain.Num(); ++R.TestS)
			{
				const int32 a = R.Chain[R.TestS - 1], b = R.Chain[R.TestS];
				if (FMath::Abs(a - b) == 1) continue;
				const uint64 Key = PairKey(a, b);
				if (S.Known.Contains(Key)) continue;
				if (R.Untestable.Contains(Key))
				{
					++R.Fresh; // counted once already this round (resumed at a later step): still not accepted
					continue;
				}
				if (R.Tests >= Rules.MaxTests)
				{
					++R.Fresh;
					R.bCapped = true;
					R.Untestable.Add(Key);
					continue;
				}
				if (Over()) return Pause(); // resumed at this step
				++R.Fresh;
				TestStep(a, b, Key);
			}
			if (R.Fresh == 0)
			{
				OutChain = R.Chain;
				R.Phase = 4;
				break;
			}
			++R.Round;
			R.Phase = 2;
		}
	}
	if (OutChain.Num() == 0 || OutChain.Last() != Start)
	{
		OutChain.Reset();
		for (int32 v = 0; v <= Start; ++v) OutChain.Add(v);
		R.bCapped = true;
	}
	S.LastChain = OutChain;
	S.bLastChainComplete = true;
	R.Ms += (FPlatformTime::Seconds() - T0) * 1000.0;
	Fill();
	R = FShortSearch::FResume();
	return true;
}

int32 ATrailNetwork::PlanShortStart(const FTreeField& F, const FTreeSkeleton& Sk, const TArray<FTrailPoint>& Walk,
	const FVector& P, const FVector& Normal, TArray<FTrailPoint>& OutConnector)
{
	OutConnector.Reset();
	// The walk's points within 30 cm of P facing the way P faces, nearest first; the first whose stretch to P is P itself
	// or passes the strict test. Only this walk is looked at, so no other trail can supply the start.
	TArray<TPair<double, int32>> Near;
	for (int32 i = 0; i < Walk.Num(); ++i)
	{
		const double D2 = FVector::DistSquared(Walk[i].Pos, P);
		if (D2 <= StartReach * StartReach && FVector::DotProduct(Walk[i].Normal, Normal) >= 0.3) Near.Add({ D2, i });
	}
	Near.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });
	for (const TPair<double, int32>& It : Near)
	{
		if (It.Key < 1.0) return It.Value;
		if (CheckShortcut(F, Sk, Walk[It.Value], FTrailPoint{ P, Normal }, &OutConnector)) return It.Value;
		OutConnector.Reset();
	}
	return INDEX_NONE;
}

void ATrailNetwork::RawWalkRoute(const FTreeField& F, const FTreeSkeleton& Sk, const TArray<FTrailPoint>& Walk,
	const FVector& P, const FVector& Normal, TArray<FTrailPoint>& OutRoute)
{
	OutRoute.Reset();
	if (Walk.Num() == 0) return;
	// The walk as it was walked, from the nest to its point nearest P; P itself only if the stretch to it is P or passes.
	int32 Near = 0;
	double Best = TNumericLimits<double>::Max();
	for (int32 i = 0; i < Walk.Num(); ++i)
	{
		const double D2 = FVector::DistSquared(Walk[i].Pos, P);
		if (D2 < Best)
		{
			Best = D2;
			Near = i;
		}
	}
	OutRoute.Append(Walk.GetData(), Near + 1);
	TArray<FTrailPoint> Way;
	if (Best < 1.0 || CheckShortcut(F, Sk, Walk[Near], FTrailPoint{ P, Normal }, &Way))
	{
		OutRoute.Append(Way);
		OutRoute.Add({ P, Normal });
	}
}

void ATrailNetwork::BuildShortRoute(const FVector& P, const FVector& Normal, int32 OwnPath, const ATreeActor& Tree,
	const FShortRouteRules& Rules, TArray<FTrailPoint>& OutRoute, FShortRouteStats* OutStats) const
{
	const double T0 = FPlatformTime::Seconds();
	FShortRouteStats Stats;
	OutRoute.Reset();
	auto Finish = [&]()
	{
		Stats.Length = 0.0;
		for (int32 k = 1; k < OutRoute.Num(); ++k) Stats.Length += FVector::Dist(OutRoute[k - 1].Pos, OutRoute[k].Pos);
		Stats.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		if (OutStats) *OutStats = Stats;
	};
	const FTreeField& Field = Tree.GetField();
	const FTreeSkeleton& Sk = Tree.GetSkeleton();
	if (!Paths.IsValidIndex(OwnPath) || Paths[OwnPath].Points.Num() < 2)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Short route: no walk of this scout's; no route"));
		Stats.bRawWalk = true;
		Finish();
		return;
	}
	const FPath& Src = Paths[OwnPath];
	const TArray<FTrailPoint>& Pts = Src.Points;
	// Nothing of its own qualifies: the scout's own walk as walked (never another trail).
	auto RawWalk = [&](const TCHAR* Why)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Short route: %s; this scout's raw walk instead"), Why);
		Stats.bRawWalk = true;
		RawWalkRoute(Field, Sk, Pts, P, Normal, OutRoute);
		Finish();
	};

	// The start: on this scout's own walk, with a checked stretch to P (the cut: a send-home records it in the walk).
	TArray<FTrailPoint> Connector;
	const int32 Start = PlanShortStart(Field, Sk, Pts, P, Normal, Connector);
	if (Start == INDEX_NONE) return RawWalk(TEXT("no point of this scout's walk within 30 cm connects to P"));
	Stats.bConnectorLaid = Connector.Num() > 0;

	TArray<int32> Chain;
	if (Rules.SliceMs > 0.f)
	{
		// The cut arc (P2/R1): a few ms a frame; no route until the search is done.
		if (!SearchShortRouteSliced(OwnPath, Start, Tree, Rules, Chain, Stats))
		{
			OutRoute.Reset();
			Finish();
			return;
		}
	}
	else
	{
		SearchShortRoute(OwnPath, Start, Tree, Rules, Chain, Stats);
	}
	if (Chain.Num() == 0) return RawWalk(TEXT("the search did not reach the nest"));
	const FShortSearch& S = ShortSearch;
	TArray<FTrailPoint> Out;
	Out.Add(Pts[Chain[0]]);
	for (int32 s = 1; s < Chain.Num(); ++s)
	{
		const int32 a = Chain[s - 1], b = Chain[s];
		if (FMath::Abs(a - b) != 1)
		{
			const TArray<FTrailPoint>* Way = S.Laid.Find(PairKey(a, b));
			if (!Way) return RawWalk(TEXT("a straight step has no laid points"));
			if (a < b)
			{
				Out.Append(*Way);
			}
			else
			{
				for (int32 k = Way->Num() - 1; k >= 0; --k) Out.Add((*Way)[k]);
			}
			++Stats.Shortcuts;
			Stats.LongestShortcut = FMath::Max(Stats.LongestShortcut, FVector::Dist(Pts[a].Pos, Pts[b].Pos));
		}
		Out.Add(Pts[b]);
	}
	Out.Append(Connector);
	Out.Add({ P, Normal });
	OutRoute = MoveTemp(Out);
	Stats.Walked = (Src.Dist.IsValidIndex(Start) ? Src.Dist[Start] : 0.0) + FVector::Dist(Pts[Start].Pos, P);
	Finish();
	if (Stats.Ms > 100.0)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Short route: building it took %.1f ms (over 100 ms; %d points on the walk, %d rounds, %d tested; steps found in %.1f ms, tested in %.1f ms%s)"),
			Stats.Ms, Pts.Num(), Stats.Rounds, Stats.Tests, Stats.GraphMs, Stats.TestMs, Stats.bOutOfTime ? TEXT(", out of time") : TEXT(""));
	}
}

void ATrailNetwork::UpdateBridges(int32 PathIndex)
{
	if (!Paths.IsValidIndex(PathIndex) || !Paths[PathIndex].bRoute) return;
	FPath& Path = Paths[PathIndex];
	const int32 Num = Path.Points.Num();
	TArray<uint8> Old = MoveTemp(Path.Bridge);
	Path.Bridge.Init(0, Num);
	// From each end of a drawn run, along the undrawn points for up to the merge distance (they lie on or beside the old
	// ribbon there), so the shortcut's ribbon meets the old one instead of stopping short of it.
	for (int32 i = 0; i < Num; ++i)
	{
		if (!Path.Drawn[i]) continue;
		for (const int32 Dir : { -1, 1 })
		{
			const int32 Next = i + Dir;
			if (!Path.Drawn.IsValidIndex(Next) || Path.Drawn[Next]) continue;
			double Along = 0.0;
			for (int32 k = Next; Path.Drawn.IsValidIndex(k) && !Path.Drawn[k]; k += Dir)
			{
				Along += FVector::Dist(Path.Points[k].Pos, Path.Points[k - Dir].Pos);
				if (Along > MergeDistance + 2.0) break;
				Path.Bridge[k] = 1;
			}
		}
	}
	for (int32 i = 0; i < Num; ++i)
	{
		if ((Old.IsValidIndex(i) ? Old[i] : 0) == Path.Bridge[i]) continue;
		Path.GlowDirtyChunks.Add(FMath::Max(i - 1, 0) / ChunkSize);
		Path.GlowDirtyChunks.Add(i / ChunkSize);
	}
}

int32 ATrailNetwork::AddRoutePath(const TArray<FTrailPoint>& Route)
{
	if (Route.Num() < 2) return INDEX_NONE;
	const int32 Index = Paths.AddDefaulted();
	Paths[Index].bRoute = true;
	for (const FTrailPoint& Pt : Route) AddPoint(Index, Pt.Pos, Pt.Normal);
	UpdateBridges(Index);
	int32 Drawn = 0;
	for (const uint8 D : Paths[Index].Drawn) Drawn += D;
	UE_LOG(LogLeafline, Log, TEXT("Trails: route path %d, %d points, %d drawn (off the trails already drawn)"), Index, Route.Num(), Drawn);
	return Index;
}

float ATrailNetwork::DrawnLength() const
{
	double Total = 0.0;
	for (const FPath& Path : Paths)
	{
		if (Path.bYesterday || Path.bRoute) continue; // the recap's "trail laid" is today's walks only
		for (int32 i = 0; i + 1 < Path.Points.Num(); ++i)
		{
			const double Seg = FVector::Dist(Path.Points[i].Pos, Path.Points[i + 1].Pos);
			if (Path.Drawn[i] && Path.Drawn[i + 1] && Seg <= 60.0) Total += Seg; // same rule as the ribbon: skip jumps
		}
	}
	return (float)Total;
}
