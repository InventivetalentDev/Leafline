#include "Colony/TrailNetwork.h"
#include "Misc/CommandLine.h"
#include "Algo/Reverse.h"
#include "AntTreeGame.h"
#include "ProceduralMeshComponent.h"
#include "Tree/TreeActor.h"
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
		Saved.Points.Reserve(Path.Points.Num());
		Saved.Normals.Reserve(Path.Points.Num());
		for (const FTrailPoint& P : Path.Points)
		{
			Saved.Points.Add(P.Pos);
			Saved.Normals.Add(P.Normal);
		}
	}
}

void ATrailNetwork::LoadYesterday(const TArray<FSavedTrail>& Routes)
{
	ClearAll();
	int32 Count = 0, PointCount = 0;
	for (const FSavedTrail& Route : Routes)
	{
		if (Route.Points.Num() < 2) continue;
		const int32 Index = Paths.AddDefaulted();
		Paths[Index].bYesterday = true; // before the first point, so the merge test and glow see it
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
	UE_LOG(LogLeafline, Log, TEXT("Trails: loaded %d yesterday paths (%d points)"), Count, PointCount);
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

	// Only draw where no other path's ribbon already runs.
	bool bNearOther = !bDraw;
	const FIntVector C = Cell(Pos);
	const double Merge2 = MergeDistance * MergeDistance;
	for (int32 X = -1; X <= 1 && !bNearOther; ++X)
		for (int32 Y = -1; Y <= 1 && !bNearOther; ++Y)
			for (int32 Z = -1; Z <= 1 && !bNearOther; ++Z)
			{
				if (const TArray<FIntPoint>* List = Grid.Find(C + FIntVector(X, Y, Z)))
				{
					for (const FIntPoint& Ref : *List)
					{
						if (Ref.X == PathIndex || !Paths[Ref.X].Drawn[Ref.Y]) continue;
						if (Paths[Ref.X].bYesterday != Path.bYesterday) continue; // yesterday's and today's ribbons do not merge
						if (FVector::DistSquared(Paths[Ref.X].Points[Ref.Y].Pos, Pos) < Merge2)
						{
							bNearOther = true;
							break;
						}
					}
				}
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
		if (!Path.Drawn[i] || !Path.Drawn[i + 1] || SegLen > 60.f)
		{
			Along += SegLen;
			continue;
		}
		const float Fade = FMath::Clamp(0.5f * (Path.Glow[i] + Path.Glow[i + 1]), 0.f, 1.f);
		const float W = Width * FMath::Lerp(0.6f, 1.f, Fade);
		// Vertex RGB: the line's colour (M_Trail / M_TrailSmoke), alpha the brightness.
		const FLinearColor Hue = (Path.Color[i] + Path.Color[i + 1]) * (0.5f / FMath::Max(ColorGain, 0.01f));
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
	float MinLeft) const
{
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
						if (Ref.X == ExcludePath || D2 > Reach2) continue;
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
		return N && Along.IsValidIndex(N->Value) && Along.Last() - Along[N->Value] >= MinLeft;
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
					if (Ref.X == ExcludePath || D2 > Reach2 || Ref.Y + 1 >= Pts.Num() || !Eligible(Ref.X)) continue;
					const FVector Out = (Pts[FMath::Min(Ref.Y + 2, Pts.Num() - 1)].Pos - Pts[FMath::Max(Ref.Y - 1, 0)].Pos).GetSafeNormal();
					const double Score = FVector::DotProduct(Out, PreferredDir) - FMath::Sqrt(D2) / Reach * 0.5 + Ref.X * 0.01;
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
						if (Ref.X == Path || Ref.X == ExcludePath) continue;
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
	constexpr double ShortcutSpacing = 10.0; // a straight step is tested and laid every 10 cm (FDayTuning::PathSpacing)
	constexpr double ShortcutBark = 10.0;    // and stays this close to the bark (as ATreeActor::StaysOnBark)
	constexpr double ShortcutFacing = 0.5;   // with the surface facing within 60 degrees of its ends' way
	constexpr double LoopStepReach = 35.0;   // BuildReturnRoute's loop steps (LoopReach): always allowed, tested as it tests them

	uint64 PairKey(int32 A, int32 B) { return (uint64(uint32(FMath::Min(A, B))) << 32) | uint64(uint32(FMath::Max(A, B))); }

	/** A straight step A-B over bark nobody walked: at every 10 cm within 10 cm of the bark, the surface facing the way the
	 *  ends face (no hop across a gap to other bark, no turn onto another side). Raw gradients only, no projection. */
	bool ShortcutHolds(const FTreeField& F, const FTrailPoint& A, const FTrailPoint& B)
	{
		const double Len = FVector::Dist(A.Pos, B.Pos);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt(Len / ShortcutSpacing));
		auto Holds = [&](int32 k)
		{
			const double T = double(k) / Steps;
			double D = 0.0;
			const FVector G = F.RawGradient(FMath::Lerp(A.Pos, B.Pos, T), &D);
			if (FMath::Abs(D) > ShortcutBark || G.SizeSquared() < 1e-10) return false;
			const FVector Expect = FMath::Lerp(A.Normal, B.Normal, T).GetSafeNormal();
			return FVector::DotProduct(G.GetUnsafeNormal(), Expect) >= ShortcutFacing;
		};
		// The middle first: a chord leaves the bark farthest from its ends.
		const int32 Mid = Steps / 2;
		if (!Holds(Mid)) return false;
		for (int32 k = 1; k < Steps; ++k)
		{
			if (k != Mid && !Holds(k)) return false;
		}
		return true;
	}

	/** Lays the straight step A-B as points on the walking field at the trail's height, A and B left out. False if a point
	 *  does not land close to the straight line on bark facing the same way, or two land too far apart. */
	bool LayShortcut(const FTreeField& F, const FTrailPoint& A, const FTrailPoint& B, TArray<FTrailPoint>& Out)
	{
		const double Len = FVector::Dist(A.Pos, B.Pos);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / ShortcutSpacing));
		const double MaxStep = 2.0 * Len / Steps + 4.0;
		FVector Last = A.Pos;
		for (int32 k = 1; k < Steps; ++k)
		{
			const double T = double(k) / Steps;
			const FVector X = FMath::Lerp(A.Pos, B.Pos, T);
			FVector Q = X, N;
			if (!F.Project(Q, N, TrailHeight)) return false;
			const FVector Expect = FMath::Lerp(A.Normal, B.Normal, T).GetSafeNormal();
			if (FVector::DistSquared(Q, X) > FMath::Square(ShortcutBark + 4.0) || FVector::DotProduct(N, Expect) < ShortcutFacing
				|| FVector::DistSquared(Q, Last) > MaxStep * MaxStep)
			{
				return false;
			}
			Out.Add({ Q, N });
			Last = Q;
		}
		return FVector::DistSquared(Last, B.Pos) <= MaxStep * MaxStep;
	}
}

void ATrailNetwork::BuildShortRoute(const FVector& P, const FVector& Normal, int32 OwnPath, float Reach,
	TFunctionRef<bool(const FVector&, const FVector&)> CanCross, const FTreeField& Field, const FShortRouteRules& Rules,
	TArray<FTrailPoint>& OutRoute, FShortRouteStats* OutStats) const
{
	const double T0 = FPlatformTime::Seconds();
	FShortRouteStats Stats;
	OutRoute.Reset();
	int32 Path = INDEX_NONE, Index = INDEX_NONE;
	if (!FindRouteStart(P, Normal, OwnPath, Reach, CanCross, Path, Index))
	{
		if (OutStats) *OutStats = Stats;
		return;
	}
	const FPath& Src = Paths[Path];
	const TArray<FTrailPoint>& Pts = Src.Points;
	const int32 N = Index + 1;
	auto DistAt = [&Src](int32 i) { return Src.Dist.IsValidIndex(i) ? (double)Src.Dist[i] : 0.0; };
	Stats.Walked = DistAt(Index) + FVector::Dist(Pts[Index].Pos, P);

	// This path's points up to the start, in cells of the reach (a step only joins points in neighbouring cells).
	const double R = FMath::Max((double)Rules.Reach, 1.0);
	auto LocalCell = [R](const FVector& X)
	{
		return FIntVector(FMath::FloorToInt(X.X / R), FMath::FloorToInt(X.Y / R), FMath::FloorToInt(X.Z / R));
	};
	TMap<FIntVector, TArray<int32>> Local;
	for (int32 i = 0; i < N; ++i) Local.FindOrAdd(LocalCell(Pts[i].Pos)).Add(i);

	TMap<uint64, bool> Tested;
	TSet<uint64> Banned;
	TArray<double> Best;   // the cheapest way to each point found so far along the walk or over a tested step
	TArray<double> Final;  // the cost a point was settled at
	TArray<int32> Prev;
	TArray<uint8> Done;
	// A heap entry is a way to point I at cost D, from point From; a straight step (bStep) is only tested when it comes off
	// the heap as the cheapest way to a point not yet settled, so most possible steps are never tested at all.
	struct FItem { double D; int32 I; int32 From; bool bStep; };
	auto Less = [](const FItem& A, const FItem& B) { return A.D < B.D; };
	TArray<FItem> Heap;
	TArray<FTrailPoint> Out;
	bool bLaid = false;
	const double Detour = FMath::Max((double)Rules.Detour, 1.0);
	for (int32 Attempt = 0; Attempt < 8 && !bLaid; ++Attempt)
	{
		// Shortest way from the start (Index) to the nest (0): Dijkstra over the path's points.
		Best.Init(TNumericLimits<double>::Max(), N);
		Final.Init(TNumericLimits<double>::Max(), N);
		Prev.Init(INDEX_NONE, N);
		Done.Init(0, N);
		Heap.Reset();
		Best[Index] = 0.0;
		Heap.HeapPush(FItem{ 0.0, Index, INDEX_NONE, false }, Less);
		while (Heap.Num() > 0)
		{
			FItem Item;
			Heap.HeapPop(Item, Less);
			const int32 u = Item.I;
			if (Done[u]) continue;
			if (Item.bStep)
			{
				const uint64 Key = PairKey(Item.From, u);
				if (Banned.Contains(Key)) continue;
				bool bOk = false;
				if (const bool* Known = Tested.Find(Key))
				{
					bOk = *Known;
				}
				else if (Stats.Tests < Rules.MaxTests)
				{
					++Stats.Tests;
					// A loop step (within 35 cm) needs only what the send-home walk asks of it; a longer step the full test.
					const bool bLoopStep = FVector::DistSquared(Pts[Item.From].Pos, Pts[u].Pos) <= LoopStepReach * LoopStepReach;
					bOk = CanCross(Pts[Item.From].Pos, Pts[u].Pos) && (bLoopStep || ShortcutHolds(Field, Pts[Item.From], Pts[u]));
					Tested.Add(Key, bOk);
				}
				else
				{
					Stats.bCapped = true;
				}
				if (!bOk) continue;
			}
			Done[u] = 1;
			Final[u] = Item.D;
			Prev[u] = Item.From;
			if (u == 0) break;
			const FTrailPoint& A = Pts[u];
			// Along the walk, either way: bark the scout walked (always valid, so it bounds what is worth queueing).
			auto Walk = [&](int32 v)
			{
				const double Cost = Final[u] + FVector::Dist(A.Pos, Pts[v].Pos);
				if (Done[v] || Cost >= Best[v] - 1e-6) return;
				Best[v] = Cost;
				Heap.HeapPush(FItem{ Cost, v, u, false }, Less);
			};
			if (u > 0) Walk(u - 1);
			if (u + 1 < N) Walk(u + 1);
			// Straight steps across a detour, queued untested.
			const FIntVector C = LocalCell(A.Pos);
			for (int32 X = -1; X <= 1; ++X)
				for (int32 Y = -1; Y <= 1; ++Y)
					for (int32 Z = -1; Z <= 1; ++Z)
					{
						const TArray<int32>* List = Local.Find(C + FIntVector(X, Y, Z));
						if (!List) continue;
						for (const int32 v : *List)
						{
							if (Done[v] || FMath::Abs(v - u) <= 3) continue;
							const FTrailPoint& B = Pts[v];
							const double D2 = FVector::DistSquared(A.Pos, B.Pos);
							if (D2 > R * R) continue;
							const double D = FMath::Sqrt(D2);
							if (Final[u] + D >= Best[v] - 1e-6) continue;
							// The send-home walk's loop steps (any return within 35 cm), so the route is never longer than its
							// route; longer steps only across a detour.
							const double Along = FMath::Abs(DistAt(u) - DistAt(v));
							if (D > LoopStepReach && Along < FMath::Max(D * Detour, D + 25.0)) continue;
							if (FVector::DotProduct(A.Normal, B.Normal) < ShortcutFacing) continue;
							const uint64 Key = PairKey(u, v);
							if (Banned.Contains(Key)) continue;
							if (const bool* Known = Tested.Find(Key); Known && !*Known) continue;
							Heap.HeapPush(FItem{ Final[u] + D, v, u, true }, Less);
						}
					}
		}
		// Nest first. Every point is reachable along the walk, so the chain from 0 always gets back to the start.
		TArray<int32> Seq;
		for (int32 v = 0; v != INDEX_NONE; v = Prev[v])
		{
			Seq.Add(v);
			if (v == Index) break;
		}
		if (Seq.Num() == 0 || Seq.Last() != Index) break;
		// Lay the straight steps point by point; one that will not lie on the bark is banned and the search runs again.
		Out.Reset();
		Out.Add(Pts[Seq[0]]);
		bLaid = true;
		int32 Shortcuts = 0;
		double Longest = 0.0;
		for (int32 s = 1; s < Seq.Num(); ++s)
		{
			const int32 a = Seq[s - 1], b = Seq[s];
			if (FMath::Abs(a - b) != 1)
			{
				const int32 Before = Out.Num();
				if (!LayShortcut(Field, Pts[a], Pts[b], Out))
				{
					Out.SetNum(Before);
					if (FVector::DistSquared(Pts[a].Pos, Pts[b].Pos) > LoopStepReach * LoopStepReach)
					{
						Banned.Add(PairKey(a, b));
						++Stats.Rejected;
						bLaid = false;
						break;
					}
					// A loop step stays one straight step, as the send-home walk takes it.
				}
				++Shortcuts;
				Longest = FMath::Max(Longest, FVector::Dist(Pts[a].Pos, Pts[b].Pos));
			}
			Out.Add(Pts[b]);
		}
		if (bLaid)
		{
			Stats.Shortcuts = Shortcuts;
			Stats.LongestShortcut = Longest;
		}
	}
	if (!bLaid)
	{
		// Should not happen; the send-home walk's own rule is always there.
		UE_LOG(LogLeafline, Warning, TEXT("Short route: no route laid after %d rejected steps; loops-only route instead"), Stats.Rejected);
		BuildReturnRoute(P, Normal, OwnPath, Reach, CanCross, OutRoute);
	}
	else
	{
		Out.Add({ P, Normal });
		OutRoute = MoveTemp(Out);
	}
	for (int32 k = 1; k < OutRoute.Num(); ++k) Stats.Length += FVector::Dist(OutRoute[k - 1].Pos, OutRoute[k].Pos);
	Stats.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	if (OutStats) *OutStats = Stats;
}

int32 ATrailNetwork::AddRoutePath(const TArray<FTrailPoint>& Route)
{
	if (Route.Num() < 2) return INDEX_NONE;
	const int32 Index = Paths.AddDefaulted();
	Paths[Index].bRoute = true;
	for (const FTrailPoint& Pt : Route) AddPoint(Index, Pt.Pos, Pt.Normal);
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
