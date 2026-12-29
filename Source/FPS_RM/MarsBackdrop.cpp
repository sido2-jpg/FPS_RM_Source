// MarsBackdrop.cpp

#include "MarsBackdrop.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** 1km = 100000cm(Unreal の長さは cm) */
	constexpr float MarsCmPerKm = 100000.0f;

	/** 惑星の球のマス目の数(たて・よこ) */
	constexpr int32 MarsPlanetLatSegments = 64;
	constexpr int32 MarsPlanetLonSegments = 128;

	/** 輪のまわりの分け方 */
	constexpr int32 MarsRingSegments = 256;

	/** 1m = 100cm */
	constexpr float MarsCmPerM = 100.0f;

	/** 大地のいちばん内側(見えない壁の所)の高さ(m)。戦う場所の地面より少し下にして、地面とちらつかないようにする */
	constexpr float MarsGroundInnerEdgeM = -0.3f;
}

AMarsBackdrop::AMarsBackdrop()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// 形の部品を 1 つ作って、当たり判定なし・ナビメッシュに影響しない・影なし、にする(5 つ作るので、まとめて書く)
	auto MakeMesh = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UProceduralMeshComponent* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		return Mesh;
	};

	MountainMesh = MakeMesh(TEXT("MountainMesh"), Root);
	RingedPlanetMesh = MakeMesh(TEXT("RingedPlanetMesh"), Root);
	RingedPlanetRingMesh = MakeMesh(TEXT("RingedPlanetRingMesh"), RingedPlanetMesh);
	PlainPlanetMesh = MakeMesh(TEXT("PlainPlanetMesh"), Root);
	PlainPlanetRingMesh = MakeMesh(TEXT("PlainPlanetRingMesh"), PlainPlanetMesh);
	MoonMesh = MakeMesh(TEXT("MoonMesh"), Root);

	GroundMesh = MakeMesh(TEXT("GroundMesh"), Root);
	GroundMesh->SetCastShadow(true);

	// 戦う場所の地面:人が歩く地面なので、当たり判定あり・ナビメッシュにも使う
	FloorMesh = MakeMesh(TEXT("FloorMesh"), Root);
	FloorMesh->SetCastShadow(true);
	FloorMesh->bUseComplexAsSimpleCollision = true;
	FloorMesh->SetCollisionProfileName(TEXT("BlockAll"));
	FloorMesh->SetCanEverAffectNavigation(true);

	// 丸い見えない壁:形は作らず、当たり判定だけを作る部品
	ArenaWallMesh = MakeMesh(TEXT("ArenaWallMesh"), Root);
	ArenaWallMesh->bUseComplexAsSimpleCollision = false;
	ArenaWallMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	ArenaWallMesh->SetCollisionObjectType(ECC_WorldStatic);

	ArenaWallMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ArenaWallMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

	ArenaWallMesh->SetCanEverAffectNavigation(true);
	ArenaWallMesh->SetHiddenInGame(true);

	// 輪のあるガス惑星:-Y の空(山の反対側)に大きく。茶色・クリーム色のしま
	RingedPlanet.bHasRing = true;
	RingedPlanet.DirectionYawDegrees = -90.0f;
	RingedPlanet.ElevationDegrees = 28.0f;
	RingedPlanet.ApparentSizeDegrees = 24.0f;
	RingedPlanet.AxisTiltDegrees = 22.0f;

	// 輪のない惑星:西よりの +Y の空の高い所に、小さめに。青っぽいしま
	PlainPlanet.bHasRing = false;
	PlainPlanet.DirectionYawDegrees = 150.0f;
	PlainPlanet.ElevationDegrees = 42.0f;
	PlainPlanet.ApparentSizeDegrees = 9.0f;
	PlainPlanet.DistanceKm = 900.0f;
	PlainPlanet.AxisTiltDegrees = -12.0f;
	PlainPlanet.ColorA = FLinearColor(0.36f, 0.56f, 0.78f);
	PlainPlanet.ColorB = FLinearColor(0.18f, 0.30f, 0.58f);
	PlainPlanet.ColorC = FLinearColor(0.75f, 0.88f, 0.96f);
	PlainPlanet.BandFrequency = 14.0f;
	PlainPlanet.Turbulence = 0.6f;
	PlainPlanet.Seed = 5.0f;

	// 巨大な衛星:+Y よりの東(山・輪の惑星・太陽(西)とかぶらない方角)の地平線に、半分だけ出す
	Moon.bHasRing = false;
	Moon.DirectionYawDegrees = 50.0f;
	Moon.ElevationDegrees = 0.0f;
	Moon.ApparentSizeDegrees = 44.0f;
	Moon.DistanceKm = 1500.0f;
	Moon.AxisTiltDegrees = 0.0f;
	Moon.ColorA = FLinearColor(0.50f, 0.49f, 0.47f);
	Moon.ColorB = FLinearColor(0.20f, 0.20f, 0.21f);
	Moon.Seed = 3.0f;
	Moon.NightBrightness = 0.04f;
}

void AMarsBackdrop::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	Rebuild();
}

void AMarsBackdrop::Rebuild()
{
	BuildMountain();
	BuildPlanet(RingedPlanet, RingedPlanetMesh, RingedPlanetRingMesh, PlanetMaterial);
	BuildPlanet(PlainPlanet, PlainPlanetMesh, PlainPlanetRingMesh, PlanetMaterial);
	BuildPlanet(Moon, MoonMesh, nullptr, MoonMaterial);
	BuildGround();
	BuildArenaFloor();
	BuildArenaWall();
}

void AMarsBackdrop::BeginPlay()
{
	Super::BeginPlay();

	// パッケージ化したゲームでは OnConstruction が呼ばれないので、形がなければここで作る
	if (bShowMountain && MountainMesh->GetNumSections() == 0)
	{
		BuildMountain();
	}
	if (RingedPlanetMesh->GetNumSections() == 0 || PlainPlanetMesh->GetNumSections() == 0 || (Moon.bVisible && MoonMesh->GetNumSections() == 0))
	{
		BuildPlanet(RingedPlanet, RingedPlanetMesh, RingedPlanetRingMesh, PlanetMaterial);
		BuildPlanet(PlainPlanet, PlainPlanetMesh, PlainPlanetRingMesh, PlanetMaterial);
		BuildPlanet(Moon, MoonMesh, nullptr, MoonMaterial);
	}
	if (bShowGround && GroundMesh->GetNumSections() == 0)
	{
		BuildGround();
	}
	BuildArenaFloor();
	BuildArenaWall();
}

void AMarsBackdrop::SetArenaFloorHeights(const TArray<float>& Heights, int32 GridSize, float CellCm)
{
	if (GridSize < 2 || CellCm <= 0.0f || Heights.Num() != GridSize * GridSize)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetArenaFloorHeights: 数が合わない(GridSize %d、高さ %d 個)"), GridSize, Heights.Num());
		return;
	}
	Modify();
	FloorHeightsCm = Heights;
	FloorGridSize = GridSize;
	FloorCellCm = CellCm;
	BuildArenaFloor();
}

float AMarsBackdrop::GetFloorHeight(float X, float Y) const
{
	if (FloorGridSize < 2 || FloorHeightsCm.Num() != FloorGridSize * FloorGridSize)
	{
		return 0.0f;
	}
	const float Half = (FloorGridSize - 1) * 0.5f;
	const float MaxIndex = static_cast<float>(FloorGridSize - 1);
	const float GX = FMath::Clamp(X / FloorCellCm + Half, 0.0f, MaxIndex);
	const float GY = FMath::Clamp(Y / FloorCellCm + Half, 0.0f, MaxIndex);
	const int32 X0 = FMath::Min(FMath::FloorToInt(GX), FloorGridSize - 2);
	const int32 Y0 = FMath::Min(FMath::FloorToInt(GY), FloorGridSize - 2);
	const float TX = GX - X0;
	const float TY = GY - Y0;
	auto At = [this](int32 IX, int32 IY) { return FloorHeightsCm[IY * FloorGridSize + IX]; };
	const float Bottom = FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), TX);
	const float Top = FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), TX);
	const float Height = FMath::Lerp(Bottom, Top, TY);

	// ふち(Floor Flat Radius より外)は、高さ 0 の平らにする
	const float RadiusM = FMath::Sqrt(X * X + Y * Y) / MarsCmPerM;
	const float FlatStartM = FMath::Max(FloorFlatRadiusM, 0.0f);
	const float Keep = 1.0f - FMath::SmoothStep(FlatStartM, FlatStartM + FMath::Max(FloorFlatBlendM, 0.1f), RadiusM);
	return Height * Keep;
}

void AMarsBackdrop::BuildArenaFloor()
{
	FloorMesh->ClearAllMeshSections();
	if (!bBuildArenaFloor)
	{
		return;
	}

	// 地面は丸い板:まん中の点 1 つ + まわりに 1m ごとの輪。はしは、へりの下(へりのはばの半分の所)にかくす
	const int32 Segments = FMath::Clamp(GroundAngleSegments, 64, 1024);
	const float AngleStep = 2.0f * UE_PI / Segments;
	const float EdgeCm = (FMath::Max(ArenaRadiusM, 1.0f) + FMath::Max(RimWidthM, 0.5f) * 0.5f) * MarsCmPerM;
	const int32 RingCount = FMath::Max(FMath::CeilToInt(EdgeCm / 100.0f), 2);

	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	const int32 VertexCount = 1 + RingCount * Segments;
	Vertices.Reserve(VertexCount);
	Normals.Reserve(VertexCount);
	UVs.Reserve(VertexCount);
	Colors.Reserve(VertexCount);

	auto AddVertex = [&](float X, float Y)
	{
		Vertices.Add(FVector(X, Y, GetFloorHeight(X, Y)));
		const float SampleCm = 50.0f;
		const float DX = GetFloorHeight(X + SampleCm, Y) - GetFloorHeight(X - SampleCm, Y);
		const float DY = GetFloorHeight(X, Y + SampleCm) - GetFloorHeight(X, Y - SampleCm);
		const FVector Normal = FVector(-DX, -DY, 2.0f * SampleCm).GetSafeNormal();
		Normals.Add(Normal);
		const float Rock = FMath::SmoothStep(RockSlopeStart, FMath::Max(RockSlopeEnd, RockSlopeStart + 0.01f), static_cast<float>(1.0 - Normal.Z));
		Colors.Add(FLinearColor(Rock, 0.0f, 0.0f, 1.0f));
		UVs.Add(FVector2D(X, Y) / MarsCmPerM);
	};

	AddVertex(0.0f, 0.0f);
	for (int32 Ring = 1; Ring <= RingCount; ++Ring)
	{
		const float RadiusCm = EdgeCm * Ring / RingCount;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			AddVertex(RadiusCm * FMath::Cos(AngleStep * Index), RadiusCm * FMath::Sin(AngleStep * Index));
		}
	}

	TArray<int32> Triangles;
	Triangles.Reserve(RingCount * Segments * 6);
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		const int32 Next = (Index + 1) % Segments;
		AddTriangle(Triangles, Vertices, 0, 1 + Index, 1 + Next, FVector::UpVector);
	}
	for (int32 Ring = 1; Ring < RingCount; ++Ring)
	{
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const int32 Next = (Index + 1) % Segments;
			const int32 V00 = 1 + (Ring - 1) * Segments + Index;
			const int32 V01 = 1 + (Ring - 1) * Segments + Next;
			const int32 V10 = 1 + Ring * Segments + Index;
			const int32 V11 = 1 + Ring * Segments + Next;
			AddTriangle(Triangles, Vertices, V00, V10, V11, FVector::UpVector);
			AddTriangle(Triangles, Vertices, V00, V11, V01, FVector::UpVector);
		}
	}

	FloorMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), true);
	if (GroundMaterial)
	{
		FloorMesh->SetMaterial(0, GroundMaterial);
	}
}

float AMarsBackdrop::GetMountainProfile(float DistanceRatio) const
{
	// なだらかな火山(たて状火山)の形 + 頂上の火口
	if (DistanceRatio >= 1.0f)
	{
		return 0.0f;
	}
	const float Dome = FMath::Pow(1.0f - DistanceRatio * DistanceRatio, FMath::Max(ProfileExponent, 1.0f));
	const float CalderaEdge = FMath::Max(CalderaRadiusRatio, 0.0001f);
	const float Caldera = CalderaDepthRatio * (1.0f - FMath::SmoothStep(CalderaEdge * 0.7f, CalderaEdge, DistanceRatio));
	return FMath::Max(Dome - Caldera, 0.0f);
}

float AMarsBackdrop::GetValleyProfile(float Ratio) const
{
	if (Ratio <= 0.0f || Ratio >= 1.0f)
	{
		return 0.0f;
	}
	return FMath::Pow(FMath::Sin(Ratio * UE_PI), ValleyShapeExponent);

}

float AMarsBackdrop::GetGroundHeight(float X, float Y) const
{
	const float RadiusCm = FMath::Sqrt(X * X + Y * Y);
	const float FromWallM = RadiusCm / MarsCmPerM - ArenaRadiusM;
	const float RimWidth = FMath::Max(RimWidthM, 0.5f);
	const float ValleyWidth = FMath::Max(ValleyWidthM, 1.0f);

	// 1. へり:壁の所(地面より少し下)から、へりのはばの所まで、なめらかに盛り上がる。谷に入ると 2m でなくなる
	float HeightM = 0.0f;
	if (FromWallM < RimWidth)
	{
		HeightM = FMath::Lerp(MarsGroundInnerEdgeM, RimHeightM, FMath::SmoothStep(0.0f, RimWidth, FromWallM));
	}
	else
	{
		HeightM = RimHeightM * (1.0f - FMath::SmoothStep(RimWidth, RimWidth + 2.0f, FromWallM));
	}

	// 2. 谷:へりの外から、谷のはばの所まで。形は別の関数で決める
	const float ValleyRatio = (FromWallM - RimWidth) / ValleyWidth;
	HeightM -= ValleyDepthM * FMath::Clamp(GetValleyProfile(ValleyRatio), 0.0f, 1.0f);

	// 3. 砂漠:砂丘・大きな砂丘・遠くのうねりの 3 つを重ねる。
	//    谷の向こう岸からだんだん出てくる(大きいものほど、ゆっくり出てくる)。遠く(Dune Fade Radius)で消える
	const float ValleyEndM = RimWidth + ValleyWidth;
	const float FadeRadiusCm = FMath::Max(DuneFadeRadiusKm, 0.1f) * MarsCmPerKm;
	const float FadeOut = 1.0f - FMath::SmoothStep(FadeRadiusCm * 0.5f, FadeRadiusCm, RadiusCm);
	if (FromWallM > ValleyEndM && FadeOut > 0.0f)
	{
		auto Grow = [ValleyEndM, FromWallM](float DistanceM)
		{
			return FMath::SmoothStep(ValleyEndM, ValleyEndM + FMath::Max(DistanceM, 1.0f), FromWallM);
		};

		// 大地のマス目の大きさ(cm)。BuildGround と同じで、まん中から遠いほどマス目があらい
		const float CellCm = FMath::Max(RadiusCm * 2.0f * UE_PI / FMath::Clamp(GroundAngleSegments, 64, 1024), 25.0f);
		auto Visible = [CellCm](float SpacingCm)
		{
			return 1.0f - FMath::SmoothStep(SpacingCm / 8.0f, SpacingCm / 4.0f, CellCm);
		};
		const float WindRad = FMath::DegreesToRadians(DuneWindYawDegrees);
		float DesertM = 0.0f;

		// 3-1. 砂丘
		const float DuneSpacingCm = FMath::Max(DuneSpacingM, 10.0f) * MarsCmPerM;
		const float DuneVisible = Visible(DuneSpacingCm);
		if (DuneHeightM > 0.0f && DuneVisible > 0.0f)
		{
			const float Slip = FMath::Clamp(FMath::Max(DuneSlipFaceRatio, 2.5f * CellCm / DuneSpacingCm), 0.05f, 0.5f);
			DesertM += DuneHeightM * DuneVisible * Grow(DuneFadeInM) * GetDuneRidge(X, Y, DuneSpacingCm, WindRad, Slip, DuneCrestBreakup, 0.0f);
		}

		// 3-2. 大きな砂丘(風の向きを 25 度ずらす。急な面は長め(30%)で、てっぺんの線はあまり切れない(0.4))
		const float MegaSpacingCm = FMath::Max(MegaDuneSpacingM, 100.0f) * MarsCmPerM;
		const float MegaVisible = Visible(MegaSpacingCm);
		if (MegaDuneHeightM > 0.0f && MegaVisible > 0.0f)
		{
			const float Slip = FMath::Clamp(FMath::Max(0.3f, 2.5f * CellCm / MegaSpacingCm), 0.05f, 0.5f);
			const float MegaGrow = Grow(FMath::Max(DuneFadeInM, MegaDuneSpacingM * 0.5f));
			DesertM += MegaDuneHeightM * MegaVisible * MegaGrow * GetDuneRidge(X, Y, MegaSpacingCm, WindRad + FMath::DegreesToRadians(25.0f), Slip, 0.4f, 50.0f);
		}

		// 3-3. 遠くのうねり(ゆったりした大きな波。地平線をでこぼこにする)
		const float RollingSpacingCm = FMath::Max(RollingSpacingKm, 0.5f) * MarsCmPerKm;
		const float RollingVisible = Visible(RollingSpacingCm);
		if (RollingHeightM > 0.0f && RollingVisible > 0.0f)
		{
			const FVector2D P(X / RollingSpacingCm + DuneSeed * 3.1f + 100.3f, Y / RollingSpacingCm - DuneSeed * 5.7f + 100.6f);
			const float Noise = FMath::PerlinNoise2D(P) + 0.5f * FMath::PerlinNoise2D(P * 2.3f + FVector2D(17.2f, 4.9f));
			const float RollingGrow = Grow(RollingSpacingKm * 1000.0f * 0.5f);
			DesertM += RollingHeightM * RollingVisible * RollingGrow * FMath::Clamp(Noise * 0.5f + 0.5f, 0.0f, 1.0f);
		}

		HeightM += DesertM * FadeOut;
	}

	return HeightM * MarsCmPerM;
}

float AMarsBackdrop::GetDuneRidge(float X, float Y, float SpacingCm, float WindYawRad, float SlipRatio, float Breakup, float SeedOffset) const
{
	// 本物の砂丘の形:風上がわはゆるく上り、てっぺん(とがった所)の向こうの風下がわは急に落ちる。
	// てっぺんの線は風と直角にならび、くねくね曲がって、ところどころ切れる

	const float CosW = FMath::Cos(WindYawRad);
	const float SinW = FMath::Sin(WindYawRad);
	const float Along = (X * CosW + Y * SinW) / SpacingCm;
	const float Across = (-X * SinW + Y * CosW) / SpacingCm;
	const float Seed = DuneSeed * 11.3f + SeedOffset;

	// 1. てっぺんの線をくねらせる(風にそった位置を、横の場所によって少し前後にずらす)
	const float Warped = Along
		+ 0.35f * FMath::PerlinNoise2D(FVector2D(Across * 0.3f + Seed, Along * 0.12f + 0.5f))
		+ 0.12f * FMath::PerlinNoise2D(FVector2D(Across * 0.9f - Seed, Along * 0.4f + 3.7f));

	// 2. 何列目の砂丘の、どのあたりか
	const float Row = FMath::FloorToFloat(Warped);
	const float Phase = Warped - Row;
	const float Slip = FMath::Clamp(SlipRatio, 0.05f, 0.5f);
	const float CrestAt = 1.0f - Slip;

	// 3. 横から見た形
	float Shape = 0.0f;
	if (Phase < CrestAt)
	{
		const float T = Phase / CrestAt;
		Shape = T * T * (3.0f - 2.0f * T);
	}
	else
	{
		const float T = (Phase - CrestAt) / Slip;
		Shape = FMath::Pow(1.0f - T, 1.4f);
	}

	// 4. 列ごと・場所ごとに高さを変えて、てっぺんの線をところどころ切る
	//    (列が変わるのは形が 0 の所なので、高さを変えてもつなぎ目はできない)
	const float PieceNoise = FMath::PerlinNoise2D(FVector2D(Across * 0.45f + Row * 1.37f + Seed, Row * 0.71f - Seed + 0.25f));
	const float Pieces = FMath::SmoothStep(-0.35f, 0.35f, PieceNoise);
	const float SizeNoise = FMath::PerlinNoise2D(FVector2D(Across * 0.15f + Seed + 0.5f, Row * 0.33f + 0.75f));
	const float Amp = FMath::Lerp(1.0f, Pieces, Breakup) * (0.75f + 0.25f * SizeNoise);

	return FMath::Clamp(Shape * Amp, 0.0f, 1.0f);
}

void AMarsBackdrop::BuildGround()
{
	GroundMesh->ClearAllMeshSections();
	if (!bShowGround)
	{
		return;
	}

	// 大地は「ドーナツ」の形:まん中から外へ、輪(リング)を何本も並べる。
	// 近くは細かく、遠くは荒く(輪と輪のあいだを、まん中からの距離に合わせて広げる)
	const int32 Segments = FMath::Clamp(GroundAngleSegments, 64, 1024);
	const float AngleStep = 2.0f * UE_PI / Segments;
	const float StartCm = FMath::Max(ArenaRadiusM, 1.0f) * MarsCmPerM;
	const float EndCm = FMath::Max(GroundRadiusKm * MarsCmPerKm, StartCm + 1000.0f);
	const float RimEndCm = StartCm + FMath::Max(RimWidthM, 0.5f) * MarsCmPerM;
	const float FineEndCm = RimEndCm + (FMath::Max(ValleyWidthM, 1.0f) + 30.0f) * MarsCmPerM;

	// 1. 輪の半径を、内側から順に決める
	TArray<float> Radii;
	float RadiusCm = StartCm;
	while (RadiusCm < EndCm && Radii.Num() < 4000)
	{
		Radii.Add(RadiusCm);
		float Step = RadiusCm * AngleStep;
		if (RadiusCm < RimEndCm)
		{
			Step = FMath::Min(Step, FMath::Max(RimWidthM, 0.5f) * MarsCmPerM / 6.0f);
		}
		else if (RadiusCm < FineEndCm)
		{
			Step = FMath::Min(Step, FMath::Max(ValleyWidthM, 1.0f) * MarsCmPerM / 30.0f);
		}
		Step = FMath::Max(Step, 25.0f);
		RadiusCm += Step;
	}
	Radii.Add(EndCm);

	// 2. 頂点・面の向き・UV・色を作る(輪 1 本に、まわりの区切りの数だけ頂点を置く)
	const int32 RingCount = Radii.Num();
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	Vertices.Reserve(RingCount * Segments);
	Normals.Reserve(RingCount * Segments);
	UVs.Reserve(RingCount * Segments);
	Colors.Reserve(RingCount * Segments);

	const float SampleCm = 50.0f;
	for (int32 Ring = 0; Ring < RingCount; ++Ring)
	{
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const float Angle = AngleStep * Index;
			const float X = Radii[Ring] * FMath::Cos(Angle);
			const float Y = Radii[Ring] * FMath::Sin(Angle);
			const float H = GetGroundHeight(X, Y);
			Vertices.Add(FVector(X, Y, H));

			// 少し左右・前後の高さの差から、坂の向きを出す
			const float DX = GetGroundHeight(X + SampleCm, Y) - GetGroundHeight(X - SampleCm, Y);
			const float DY = GetGroundHeight(X, Y + SampleCm) - GetGroundHeight(X, Y - SampleCm);
			const FVector Normal = FVector(-DX, -DY, 2.0f * SampleCm).GetSafeNormal();
			Normals.Add(Normal);

			const float Steepness = 1.0f - Normal.Z;
			const float Rock = FMath::SmoothStep(RockSlopeStart, FMath::Max(RockSlopeEnd, RockSlopeStart + 0.01f), Steepness);
			Colors.Add(FLinearColor(Rock, 0.0f, 0.0f, 1.0f));
			UVs.Add(FVector2D(X, Y) / MarsCmPerM);
		}
	}

	// 3. となりの輪どうしのマス目を、三角形 2 つにする(表を上に向ける)
	TArray<int32> Triangles;
	Triangles.Reserve((RingCount - 1) * Segments * 6);
	for (int32 Ring = 0; Ring < RingCount - 1; ++Ring)
	{
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const int32 Next = (Index + 1) % Segments;
			const int32 V00 = Ring * Segments + Index;
			const int32 V01 = Ring * Segments + Next;
			const int32 V10 = (Ring + 1) * Segments + Index;
			const int32 V11 = (Ring + 1) * Segments + Next;
			AddTriangle(Triangles, Vertices, V00, V10, V11, FVector::UpVector);
			AddTriangle(Triangles, Vertices, V00, V11, V01, FVector::UpVector);
		}
	}

	GroundMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (GroundMaterial)
	{
		GroundMesh->SetMaterial(0, GroundMaterial);
	}
}

void AMarsBackdrop::BuildArenaWall()
{
	ArenaWallMesh->ClearCollisionConvexMeshes();
	if (!bUseArenaWall)
	{
		return;
	}

	// 壁は、うすい箱(はば 1m)を円にそって何枚も並べたもの(決闘の舞台の見えない壁と同じ考え方)
	const int32 Count = FMath::Clamp(WallSegments, 8, 256);
	const float InnerCm = FMath::Max(ArenaRadiusM, 1.0f) * MarsCmPerM;
	const float OuterCm = InnerCm + 100.0f;
	const float BottomCm = -2000.0f;
	const float TopCm = FMath::Max(WallHeightM, 5.0f) * MarsCmPerM;

	TArray<TArray<FVector>> Boxes;
	Boxes.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle0 = 2.0f * UE_PI * Index / Count;
		const float Angle1 = 2.0f * UE_PI * (Index + 1) / Count;
		const FVector Dir0(FMath::Cos(Angle0), FMath::Sin(Angle0), 0.0f);
		const FVector Dir1(FMath::Cos(Angle1), FMath::Sin(Angle1), 0.0f);

		TArray<FVector> Corners;
		Corners.Add(Dir0 * InnerCm + FVector(0.0f, 0.0f, BottomCm));
		Corners.Add(Dir0 * OuterCm + FVector(0.0f, 0.0f, BottomCm));
		Corners.Add(Dir1 * InnerCm + FVector(0.0f, 0.0f, BottomCm));
		Corners.Add(Dir1 * OuterCm + FVector(0.0f, 0.0f, BottomCm));
		Corners.Add(Dir0 * InnerCm + FVector(0.0f, 0.0f, TopCm));
		Corners.Add(Dir0 * OuterCm + FVector(0.0f, 0.0f, TopCm));
		Corners.Add(Dir1 * InnerCm + FVector(0.0f, 0.0f, TopCm));
		Corners.Add(Dir1 * OuterCm + FVector(0.0f, 0.0f, TopCm));
		Boxes.Add(Corners);
	}
	ArenaWallMesh->SetCollisionConvexMeshes(Boxes);
}

float AMarsBackdrop::GetRidgeNoise(float X, float Y) const
{
	const float Radius = FMath::Max(MountainRadiusKm * MarsCmPerKm, 1.0f);
	const FVector2D Base(X / Radius * RidgeScale + MountainSeed * 17.31f, Y / Radius * RidgeScale - MountainSeed * 9.73f);

	float Sum = 0.0f;
	float Total = 0.0f;
	float Amplitude = 1.0f;
	float Frequency = 1.0f;
	for (int32 Octave = 0; Octave < 5; ++Octave)
	{
		float Value = 1.0f - FMath::Abs(FMath::PerlinNoise2D(Base * Frequency));
		Value *= Value;
		Sum += Value * Amplitude;
		Total += Amplitude;
		Amplitude *= 0.5f;
		Frequency *= 2.03f;
	}
	return Sum / Total;
}

void AMarsBackdrop::AddTriangle(TArray<int32>& Triangles, const TArray<FVector>& Vertices, int32 A, int32 B, int32 C, const FVector& WantedNormal) const
{
	const FVector FaceNormal = FVector::CrossProduct(Vertices[C] - Vertices[A], Vertices[B] - Vertices[A]);
	bool bKeepOrder = FVector::DotProduct(FaceNormal, WantedNormal) >= 0.0f;
	if (bFlipWinding)
	{
		bKeepOrder = !bKeepOrder;
	}
	Triangles.Add(A);
	Triangles.Add(bKeepOrder ? B : C);
	Triangles.Add(bKeepOrder ? C : B);
}

void AMarsBackdrop::BuildMountain()
{
	MountainMesh->ClearAllMeshSections();
	if (!bShowMountain)
	{
		return;
	}

	const float Radius = FMath::Max(MountainRadiusKm * MarsCmPerKm, 1.0f);
	const float Height = MountainHeightKm * MarsCmPerKm;
	const float SinkDepth = Height * 0.03f;
	const int32 Cells = FMath::Clamp(MountainResolution, 16, 400);
	const int32 Row = Cells + 1;
	const float Step = 2.0f * Radius / Cells;

	// 山のまん中の場所:この Actor から、決めた方角に決めた距離だけはなれた所
	const FVector Direction = FRotator(0.0f, MountainYawDegrees, 0.0f).Vector();
	MountainMesh->SetRelativeLocation(Direction * (MountainDistanceKm * MarsCmPerKm));

	// 1. 全部の頂点の高さを先に計算する(坂の向きを調べるのに、となりの高さが必要なので)
	TArray<float> Heights;
	Heights.SetNumUninitialized(Row * Row);
	for (int32 IndexY = 0; IndexY < Row; ++IndexY)
	{
		for (int32 IndexX = 0; IndexX < Row; ++IndexX)
		{
			const float X = -Radius + IndexX * Step;
			const float Y = -Radius + IndexY * Step;
			const float DistanceRatio = FMath::Sqrt(X * X + Y * Y) / Radius;
			const float Profile = FMath::Clamp(GetMountainProfile(DistanceRatio), 0.0f, 1.0f);
			const float Ridge = 1.0f - RidgeStrength + RidgeStrength * GetRidgeNoise(X, Y);
			Heights[IndexY * Row + IndexX] = Height * Profile * Ridge - SinkDepth;
		}
	}

	// 2. 頂点・坂の向き・色を作る
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	Vertices.Reserve(Row * Row);
	Normals.Reserve(Row * Row);
	UVs.Reserve(Row * Row);
	Colors.Reserve(Row * Row);

	for (int32 IndexY = 0; IndexY < Row; ++IndexY)
	{
		for (int32 IndexX = 0; IndexX < Row; ++IndexX)
		{
			const float H = Heights[IndexY * Row + IndexX];
			Vertices.Add(FVector(-Radius + IndexX * Step, -Radius + IndexY * Step, H));

			// となりの頂点との高さの差から、坂の向きを出す(はしでは、自分の高さを使う)
			const float Left = Heights[IndexY * Row + FMath::Max(IndexX - 1, 0)];
			const float Right = Heights[IndexY * Row + FMath::Min(IndexX + 1, Cells)];
			const float Down = Heights[FMath::Max(IndexY - 1, 0) * Row + IndexX];
			const float Up = Heights[FMath::Min(IndexY + 1, Cells) * Row + IndexX];
			const FVector Normal = FVector(Left - Right, Down - Up, 2.0f * Step).GetSafeNormal();
			Normals.Add(Normal);

			const float Steepness = 1.0f - Normal.Z;
			const float Rock = FMath::SmoothStep(RockSlopeStart, FMath::Max(RockSlopeEnd, RockSlopeStart + 0.01f), Steepness);
			const float HeightRatio = FMath::Clamp((H + SinkDepth) / FMath::Max(Height, 1.0f), 0.0f, 1.0f);
			Colors.Add(FLinearColor(Rock, HeightRatio, 0.0f, 1.0f));
			UVs.Add(FVector2D(static_cast<float>(IndexX) / Cells, static_cast<float>(IndexY) / Cells));
		}
	}

	// 3. マス目 1 つを、三角形 2 つにする(表を上に向ける)
	TArray<int32> Triangles;
	Triangles.Reserve(Cells * Cells * 6);
	for (int32 IndexY = 0; IndexY < Cells; ++IndexY)
	{
		for (int32 IndexX = 0; IndexX < Cells; ++IndexX)
		{
			const int32 V00 = IndexY * Row + IndexX;
			const int32 V10 = V00 + 1;
			const int32 V01 = V00 + Row;
			const int32 V11 = V01 + 1;
			AddTriangle(Triangles, Vertices, V00, V10, V11, FVector::UpVector);
			AddTriangle(Triangles, Vertices, V00, V11, V01, FVector::UpVector);
		}
	}

	MountainMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (MountainMaterial)
	{
		MountainMesh->SetMaterial(0, MountainMaterial);
	}
}

void AMarsBackdrop::BuildPlanet(const FMarsPlanetSettings& Settings, UProceduralMeshComponent* SphereMesh, UProceduralMeshComponent* RingMeshComp, UMaterialInterface* SphereMaterial)
{
	SphereMesh->ClearAllMeshSections();
	if (RingMeshComp)
	{
		RingMeshComp->ClearAllMeshSections();
	}
	if (!Settings.bVisible)
	{
		return;
	}

	// 場所と大きさ:見た目の大きさ(角度)と距離から、本当の半径を計算する
	const float Distance = Settings.DistanceKm * MarsCmPerKm;
	const float PlanetRadius = Distance * FMath::Sin(FMath::DegreesToRadians(Settings.ApparentSizeDegrees * 0.5f));
	const FVector Direction = FRotator(Settings.ElevationDegrees, Settings.DirectionYawDegrees, 0.0f).Vector();
	SphereMesh->SetRelativeLocation(Direction * Distance);
	SphereMesh->SetRelativeRotation(FRotator(Settings.AxisTiltDegrees, Settings.SpinDegrees, 0.0f));
	SphereMesh->SetRelativeScale3D(FVector(PlanetRadius));

	// 球(半径 1)を作る。UV の V = たて(北極 0 〜 南極 1)なので、マテリアルが V でしま模様を作る
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<int32> Triangles;
	const int32 Row = MarsPlanetLonSegments + 1;
	for (int32 Lat = 0; Lat <= MarsPlanetLatSegments; ++Lat)
	{
		const float Theta = UE_PI * Lat / MarsPlanetLatSegments;
		for (int32 Lon = 0; Lon <= MarsPlanetLonSegments; ++Lon)
		{
			const float Phi = 2.0f * UE_PI * Lon / MarsPlanetLonSegments;
			const FVector Point(FMath::Sin(Theta) * FMath::Cos(Phi), FMath::Sin(Theta) * FMath::Sin(Phi), FMath::Cos(Theta));
			Vertices.Add(Point);
			Normals.Add(Point);
			UVs.Add(FVector2D(static_cast<float>(Lon) / MarsPlanetLonSegments, static_cast<float>(Lat) / MarsPlanetLatSegments));
			Colors.Add(FLinearColor::White);
		}
	}
	for (int32 Lat = 0; Lat < MarsPlanetLatSegments; ++Lat)
	{
		for (int32 Lon = 0; Lon < MarsPlanetLonSegments; ++Lon)
		{
			const int32 V0 = Lat * Row + Lon;
			const int32 V1 = V0 + 1;
			const int32 V2 = V0 + Row;
			const int32 V3 = V2 + 1;
			const FVector Outward = (Vertices[V0] + Vertices[V3]).GetSafeNormal();
			AddTriangle(Triangles, Vertices, V0, V2, V1, Outward);
			AddTriangle(Triangles, Vertices, V1, V2, V3, Outward);
		}
	}
	SphereMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);

	if (SphereMaterial)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(SphereMaterial, this);
		Material->SetVectorParameterValue(TEXT("ColorA"), Settings.ColorA);
		Material->SetVectorParameterValue(TEXT("ColorB"), Settings.ColorB);
		Material->SetVectorParameterValue(TEXT("ColorC"), Settings.ColorC);
		Material->SetScalarParameterValue(TEXT("BandFrequency"), Settings.BandFrequency);
		Material->SetScalarParameterValue(TEXT("Turbulence"), Settings.Turbulence);
		Material->SetScalarParameterValue(TEXT("Seed"), Settings.Seed);
		Material->SetScalarParameterValue(TEXT("Brightness"), Settings.Brightness);
		Material->SetScalarParameterValue(TEXT("NightBrightness"), Settings.NightBrightness);
		Material->SetScalarParameterValue(TEXT("CraterDensity"), Settings.CraterDensity);
		Material->SetScalarParameterValue(TEXT("CraterStrength"), Settings.CraterStrength);
		SphereMesh->SetMaterial(0, Material);
	}

	if (!Settings.bHasRing || !RingMeshComp)
	{
		return;
	}

	// 輪:惑星の赤道の面(球の部品から見て XY の面)に、ドーナツの形の板を作る。
	// 輪の部品は球の部品にくっついているので、半径は「惑星の半径の何倍か」のまま書ける
	TArray<FVector> RingVertices;
	TArray<FVector> RingNormals;
	TArray<FVector2D> RingUVs;
	TArray<FLinearColor> RingColors;
	TArray<int32> RingTriangles;
	const float Inner = FMath::Max(static_cast<float>(Settings.RingRadiusRange.X), 1.0f);
	const float Outer = FMath::Max(static_cast<float>(Settings.RingRadiusRange.Y), Inner + 0.05f);
	for (int32 Index = 0; Index <= MarsRingSegments; ++Index)
	{
		const float Angle = 2.0f * UE_PI * Index / MarsRingSegments;
		const FVector Around(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		RingVertices.Add(Around * Inner);
		RingVertices.Add(Around * Outer);
		RingNormals.Add(FVector::UpVector);
		RingNormals.Add(FVector::UpVector);
		RingUVs.Add(FVector2D(0.0f, static_cast<float>(Index) / MarsRingSegments));
		RingUVs.Add(FVector2D(1.0f, static_cast<float>(Index) / MarsRingSegments));
		RingColors.Add(FLinearColor::White);
		RingColors.Add(FLinearColor::White);
	}
	for (int32 Index = 0; Index < MarsRingSegments; ++Index)
	{
		const int32 I0 = Index * 2;
		const int32 O0 = I0 + 1;
		const int32 I1 = I0 + 2;
		const int32 O1 = I0 + 3;
		AddTriangle(RingTriangles, RingVertices, I0, O0, O1, FVector::UpVector);
		AddTriangle(RingTriangles, RingVertices, I0, O1, I1, FVector::UpVector);
	}
	RingMeshComp->CreateMeshSection_LinearColor(0, RingVertices, RingTriangles, RingNormals, RingUVs, RingColors, TArray<FProcMeshTangent>(), false);

	if (RingMaterial)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(RingMaterial, this);
		Material->SetVectorParameterValue(TEXT("RingColor"), Settings.RingColor);
		Material->SetScalarParameterValue(TEXT("RingOpacity"), Settings.RingOpacity);
		Material->SetScalarParameterValue(TEXT("Seed"), Settings.Seed);
		Material->SetScalarParameterValue(TEXT("Brightness"), Settings.Brightness);
		RingMeshComp->SetMaterial(0, Material);
	}
}
