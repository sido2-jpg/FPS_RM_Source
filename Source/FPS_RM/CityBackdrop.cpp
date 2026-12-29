// CityBackdrop.cpp

#include "CityBackdrop.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// マテリアル(M_CityWindows)に渡す「見た目の種類」の番号
	// (0 = あたたかい色の窓 / 1 = 青白い窓 / 2 = 横のネオンの帯 / 3 = 縦のネオンのライン)
	constexpr float StyleNeonBand = 2.0f;  // 横のネオンの帯(メガストラクチャーの輪に使う)
	constexpr float StyleLandmark = 4.0f;  // シンボルタワー
	constexpr float StyleBeacon = 5.0f;    // 赤い航空灯
	constexpr int32 NumNormalStyles = 4;   // ふつうのビルは 0 〜 3 からランダム

	/** 敷き詰めゾーン 1 つを作るための、かんたんな関数(長さは m) */
	FCityFillZone MakeZone(const TCHAR* Label, float MinDist, float MaxDist, float LotSize, float FillMin, float FillMax,
		float NearMinH, float NearMaxH, float FarMinH, float FarMaxH, float TallChance, float TallMultiplier,
		int32 MaxSetbacks, float SpireChance, float GridYaw)
	{
		FCityFillZone Zone;
		Zone.Label = Label;
		Zone.DistanceRange = FVector2D(MinDist, MaxDist);
		Zone.LotSize = LotSize;
		Zone.FillRatio = FVector2D(FillMin, FillMax);
		Zone.HeightNear = FVector2D(NearMinH, NearMaxH);
		Zone.HeightFar = FVector2D(FarMinH, FarMaxH);
		Zone.TallChance = TallChance;
		Zone.TallMultiplier = TallMultiplier;
		Zone.MaxSetbacks = MaxSetbacks;
		Zone.SpireChance = SpireChance;
		Zone.GridYaw = GridYaw;
		return Zone;
	}

	/** 変な形のタワー 1 本を作るための、かんたんな関数(長さは m) */
	FCityOddTower MakeOdd(ECityOddShape Shape, float Distance, float DirectionYaw, float Height, float Width, int32 Style)
	{
		FCityOddTower Tower;
		Tower.Shape = Shape;
		Tower.Distance = Distance;
		Tower.DirectionYaw = DirectionYaw;
		Tower.Height = Height;
		Tower.Width = Width;
		Tower.Style = Style;
		return Tower;
	}

	/** 向き(度)と距離(m)から、まん中から見た位置(m)を出す */
	FVector2D PolarToPosition(float DirectionYaw, float Distance)
	{
		const float YawRad = FMath::DegreesToRadians(DirectionYaw);
		return FVector2D(FMath::Cos(YawRad), FMath::Sin(YawRad)) * Distance;
	}

	/** 種類(段)1 つを作るための、かんたんな関数 */
	FCityBuildingTier MakeTier(const TCHAR* Label, int32 Count, float MinH, float MaxH, float MinW, float MaxW,
		float MinDist, float MaxDist, int32 MaxSetbacks, float SpireChance)
	{
		FCityBuildingTier Tier;
		Tier.Label = Label;
		Tier.Count = Count;
		Tier.HeightRange = FVector2D(MinH, MaxH);
		Tier.WidthRange = FVector2D(MinW, MaxW);
		Tier.DistanceRange = FVector2D(MinDist, MaxDist);
		Tier.MaxSetbacks = MaxSetbacks;
		Tier.SpireChance = SpireChance;
		return Tier;
	}
}

ACityBackdrop::ACityBackdrop()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;   // マップに置いてあるので、ネットで送らなくても全員の PC にある

	Buildings = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Buildings"));
	SetRootComponent(Buildings);

	// 行けない場所の見た目だけなので、当たり判定はなし(軽くなる)
	Buildings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Buildings->SetMobility(EComponentMobility::Static);

	// ビルの形:エンジンに入っている 1m の立方体(まん中が基準の点なので、計算がかんたん)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		BuildingMesh = CubeMesh.Object;
	}

	// 地面と道路の光を並べる部品(ビルと同じく、当たり判定なし・影なし)
	StreetPieces = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("StreetPieces"));
	StreetPieces->SetupAttachment(Buildings);
	StreetPieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StreetPieces->SetMobility(EComponentMobility::Static);
	StreetPieces->SetCastShadow(false);

	// 点滅する赤い航空灯を並べる部品(ビルとはマテリアルが別なので、別の部品にする)
	BeaconPieces = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("BeaconPieces"));
	BeaconPieces->SetupAttachment(Buildings);
	BeaconPieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeaconPieces->SetMobility(EComponentMobility::Static);
	BeaconPieces->SetCastShadow(false);

	// ネオンの線の色(シアン・ピンク・オレンジ。街のネオンに合わせる)
	Streets.NeonColors.Add(FLinearColor(0.1f, 2.2f, 2.8f));
	Streets.NeonColors.Add(FLinearColor(2.8f, 0.15f, 1.5f));
	Streets.NeonColors.Add(FLinearColor(2.8f, 1.2f, 0.15f));

	// 初期設定のビルの種類(ネオ東京のイメージ)。大きいものから順に建てる
	//                     名前                     本数   高さ(m)       太さ(m)      距離(m)       段々  塔の確率
	Tiers.Add(MakeTier(TEXT("2500m 級"),               4, 2450, 2800,  140, 200,  1300, 2800,  3,   0.75f));
	Tiers.Add(MakeTier(TEXT("1000m 級"),               8,  950, 1300,   80, 130,   700, 2200,  3,   0.6f));
	Tiers.Add(MakeTier(TEXT("500m 級"),               10,  480,  530,   50,  80,   300, 1500,  2,   0.4f));
	Tiers.Add(MakeTier(TEXT("400m 級"),               20,  380,  430,   40,  70,   200, 1500,  2,   0.3f));
	Tiers.Add(MakeTier(TEXT("300m 級(たくさん)"),    400,  260,  330,   30,  55,   120, 1500,  1,   0.1f));
	Tiers.Add(MakeTier(TEXT("すき間をうめる低いビル"), 600,   40,  180,   20,  45,    60, 1200,  0,   0.0f));
}

void ACityBackdrop::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 「数字を変えたらすぐ建て直す」が OFF なら、ここでは建て直さない(Regenerate ボタンを押したときだけ建て直す)。
	// 建てたビルはレベルに保存されているので、OFF でもビルは消えない
	if (bAutoRegenerate || GetBuildingCount() == 0)
	{
		Regenerate();
	}
}

int32 ACityBackdrop::GetBuildingCount() const
{
	return Buildings ? Buildings->GetInstanceCount() : 0;
}

// ======================================================================
// 箱を組み合わせて、ビル 1 本を作る
// ======================================================================

void ACityBackdrop::AddBox(TArray<FPiece>& Pieces, const FVector2D& Center, float SizeX, float SizeY, float BaseZ, float Height,
	float Style, float RandomValue, float Yaw)
{
	// 1m の立方体を拡大・縮小して箱にする(立方体が 1m なので、拡大率 = m の数字)。
	// 立方体はまん中が基準の点なので、「下の面の高さ + 高さの半分」の所に置く。位置は cm なので 100 倍。
	// Yaw で、上から見たときの向きを回す
	FPiece Piece;
	const FVector Location(Center.X * 100.0f, Center.Y * 100.0f, (BaseZ + Height * 0.5f) * 100.0f);
	Piece.Transform = FTransform(FRotator(0.0f, Yaw, 0.0f), Location, FVector(SizeX, SizeY, Height));
	Piece.Style = Style;
	Piece.Random = RandomValue;
	Pieces.Add(Piece);
}

void ACityBackdrop::AddTower(TArray<FPiece>& Pieces, const FVector2D& Center, float SizeX, float SizeY, float Height,
	int32 Setbacks, float SpireHeight, float Style, float RandomValue, FRandomStream& Random, float Yaw,
	float StartZ, FTowerTop* OutTop)
{
	// 段の数 = 段々 + 1。下の段ほど高く(重み 1, 1/2, 1/3 …)、上の段ほど細くする
	const int32 NumSegments = FMath::Max(Setbacks, 0) + 1;
	float TotalWeight = 0.0f;
	for (int32 i = 0; i < NumSegments; ++i)
	{
		TotalWeight += 1.0f / (i + 1);
	}

	float BaseZ = StartZ;
	float CurrentX = SizeX;
	float CurrentY = SizeY;
	float TopX = SizeX;
	float TopY = SizeY;
	for (int32 i = 0; i < NumSegments; ++i)
	{
		const float SegmentHeight = Height * (1.0f / (i + 1)) / TotalWeight;
		AddBox(Pieces, Center, CurrentX, CurrentY, BaseZ, SegmentHeight, Style, RandomValue, Yaw);
		BaseZ += SegmentHeight;
		TopX = CurrentX;
		TopY = CurrentY;

		// 次の段は、0.65 〜 0.85 倍の細さにする
		CurrentX *= Random.FRandRange(0.65f, 0.85f);
		CurrentY *= Random.FRandRange(0.65f, 0.85f);
	}

	// てっぺんの情報を返す(OutTop が空でなければ)
	if (OutTop != nullptr)
	{
		OutTop->SizeX = TopX;
		OutTop->SizeY = TopY;
		OutTop->TopZ = BaseZ;
		OutTop->AntennaHalf = 0.0f;
	}

	// てっぺんの細い塔と、赤い航空灯
	if (SpireHeight > 0.0f)
	{
		const float SpireWidth = FMath::Max(FMath::Min(CurrentX, CurrentY) * 0.15f, 2.0f);
		AddBox(Pieces, Center, SpireWidth, SpireWidth, BaseZ, SpireHeight, Style, RandomValue, Yaw);
		const float BeaconSize = FMath::Max(SpireWidth * 1.5f, 3.0f);
		AddBox(Pieces, Center, BeaconSize, BeaconSize, BaseZ + SpireHeight, BeaconSize, StyleBeacon, RandomValue, Yaw);

		if (OutTop != nullptr)
		{
			OutTop->AntennaHalf = FMath::Max(SpireWidth, BeaconSize) * 0.5f;
		}
	}
}

// ======================================================================
// 変な形のタワー
// ======================================================================

void ACityBackdrop::AddOddTower(TArray<FPiece>& Pieces, const FCityOddTower& Tower, const FVector2D& Center, float Yaw,
	float RandomValue, FRandomStream& Random)
{
	const float W = Tower.Width;
	const float H = Tower.Height;
	const float Style = static_cast<float>(FMath::Clamp(Tower.Style, 0, 4));

	// タワーの向きの「前」と「横」(上から見た向き)
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const FVector2D AxisX(FMath::Cos(YawRad), FMath::Sin(YawRad));
	const FVector2D AxisY(-AxisX.Y, AxisX.X);

	// てっぺんに細い塔と赤い航空灯を付ける(Where = 塔を立てる場所、BaseZ = 塔の下の高さ)
	auto AddSpire = [&](const FVector2D& Where, float BaseZ, float SpireHeight, float SpireWidth)
	{
		AddBox(Pieces, Where, SpireWidth, SpireWidth, BaseZ, SpireHeight, Style, RandomValue, Yaw);
		const float BeaconSize = FMath::Max(SpireWidth * 1.5f, 3.0f);
		AddBox(Pieces, Where, BeaconSize, BeaconSize, BaseZ + SpireHeight, BeaconSize, StyleBeacon, RandomValue, Yaw);
	};

	switch (Tower.Shape)
	{
	case ECityOddShape::Twisted:
	{
		// 細長い板を 40 枚、少しずつ回しながら積む(下から上までで 135 度ねじれる)
		const int32 NumSlabs = 40;
		const float SlabHeight = H / NumSlabs;
		for (int32 i = 0; i < NumSlabs; ++i)
		{
			const float SlabYaw = Yaw + 135.0f * i / (NumSlabs - 1);
			AddBox(Pieces, Center, W, W * 0.6f, SlabHeight * i, SlabHeight, Style, RandomValue, SlabYaw);
		}
		AddSpire(Center, H, H * 0.1f, W * 0.08f);
		break;
	}

	case ECityOddShape::Cocoon:
	{
		// 板を 48 枚積む。まん中より少し下がいちばん太い「たまご形」。
		// 1 枚ごとに 0 度 / 45 度と交互に回して、網目のような見た目にする
		const int32 NumSlabs = 48;
		const float SlabHeight = H / NumSlabs;
		for (int32 i = 0; i < NumSlabs; ++i)
		{
			const float T = (i + 0.5f) / NumSlabs;   // 下 0 〜 上 1
			const float Profile = 0.35f + 0.65f * FMath::Sin(PI * FMath::Pow(T, 0.8f));
			const float SlabYaw = Yaw + ((i % 2 == 0) ? 0.0f : 45.0f);
			AddBox(Pieces, Center, W * Profile, W * Profile, SlabHeight * i, SlabHeight, Style, RandomValue, SlabYaw);
		}
		AddSpire(Center, H, H * 0.12f, W * 0.06f);
		break;
	}

	case ECityOddShape::Spiral:
	{
		// まん中の細い柱
		AddBox(Pieces, Center, W * 0.3f, W * 0.3f, 0.0f, H, Style, RandomValue, Yaw);

		// 柱のまわりを、箱が 25 度ずつ回りながら上っていく(らせん階段のように)
		const int32 NumBlocks = 36;
		const float BlockHeight = H / NumBlocks;
		const float Radius = W * 0.32f;
		for (int32 i = 0; i < NumBlocks; ++i)
		{
			const float BlockYaw = Yaw + 25.0f * i;
			const float BlockRad = FMath::DegreesToRadians(BlockYaw);
			const FVector2D Offset(FMath::Cos(BlockRad) * Radius, FMath::Sin(BlockRad) * Radius);
			AddBox(Pieces, Center + Offset, W * 0.42f, W * 0.3f, BlockHeight * i, BlockHeight * 0.85f, Style, RandomValue, BlockYaw);
		}
		AddSpire(Center, H, H * 0.12f, W * 0.06f);
		break;
	}

	case ECityOddShape::OffsetStack:
	{
		// 大きな箱を 8 個、少しずつずらして・回して積み上げる
		const int32 NumBlocks = 8;
		const float BlockHeight = H / NumBlocks;
		FVector2D TopCenter = Center;
		for (int32 i = 0; i < NumBlocks; ++i)
		{
			const float SizeX = W * Random.FRandRange(0.65f, 1.0f);
			const float SizeY = W * Random.FRandRange(0.65f, 1.0f);
			const FVector2D Offset = AxisX * (W * Random.FRandRange(-0.22f, 0.22f)) + AxisY * (W * Random.FRandRange(-0.22f, 0.22f));
			const float BlockYaw = Yaw + Random.FRandRange(-12.0f, 12.0f);
			TopCenter = Center + Offset;
			AddBox(Pieces, TopCenter, SizeX, SizeY, BlockHeight * i, BlockHeight, Style, RandomValue, BlockYaw);
		}
		AddSpire(TopCenter, H, H * 0.1f, W * 0.06f);
		break;
	}

	case ECityOddShape::Gate:
	{
		// 2 本の脚 + 上の箱 + まん中の渡り廊下。脚のあいだが大きな穴になる(穴は「前」の向きから見える)
		const float LegWidth = W * 0.25f;
		const float LegOffset = W * 0.4f;     // まん中から脚のまん中までの距離
		const float TopHeight = H * 0.16f;
		const float LegHeight = H - TopHeight;
		for (const float Sign : { -1.0f, 1.0f })
		{
			AddBox(Pieces, Center + AxisY * (LegOffset * Sign), W * 0.45f, LegWidth, 0.0f, LegHeight, Style, RandomValue, Yaw);
		}
		AddBox(Pieces, Center, W * 0.5f, LegOffset * 2.0f + LegWidth, LegHeight, TopHeight, Style, RandomValue, Yaw);
		AddBox(Pieces, Center, W * 0.3f, LegOffset * 2.0f, H * 0.45f, H * 0.03f, StyleNeonBand, RandomValue, Yaw);
		for (const float Sign : { -1.0f, 1.0f })
		{
			AddSpire(Center + AxisY * (LegOffset * Sign), H, H * 0.08f, W * 0.05f);
		}
		break;
	}
	}
}

// ======================================================================
// メガストラクチャー(桁違いの 1 棟)
// ======================================================================

void ACityBackdrop::AddMegaStructure(TArray<FPiece>& Pieces, const FCityMegaStructure& Mega, const FVector2D& Center, float Yaw,
	float RandomValue)
{
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const FVector2D AxisX(FMath::Cos(YawRad), FMath::Sin(YawRad));
	const FVector2D AxisY(-AxisX.Y, AxisX.X);

	// 段の高さは、下ほど高く(重み 1, 1/2, 1/3 …)。上の段ほど 0.75 倍ずつ細くなる
	const int32 NumSegments = FMath::Max(Mega.Setbacks, 0) + 1;
	float TotalWeight = 0.0f;
	for (int32 i = 0; i < NumSegments; ++i)
	{
		TotalWeight += 1.0f / (i + 1);
	}

	// 光る輪(帯)の厚さ。高さに合わせて太くする(70km なら 140m)
	const float BandThickness = FMath::Max(Mega.Height * 0.002f, 5.0f);

	float BaseZ = 0.0f;
	float Width = Mega.Width;
	int32 BandsLeft = Mega.BandCount;
	for (int32 Seg = 0; Seg < NumSegments; ++Seg)
	{
		const float SegmentHeight = Mega.Height * (1.0f / (Seg + 1)) / TotalWeight;
		AddBox(Pieces, Center, Width, Width, BaseZ, SegmentHeight, StyleLandmark, RandomValue, Yaw);

		// この段に付ける輪の数(段の高さの割合で分ける。最後の段は残り全部)
		int32 SegmentBands = (Seg == NumSegments - 1)
			? BandsLeft
			: FMath::RoundToInt(Mega.BandCount * (SegmentHeight / Mega.Height));
		SegmentBands = FMath::Clamp(SegmentBands, 0, BandsLeft);
		BandsLeft -= SegmentBands;

		for (int32 Band = 0; Band < SegmentBands; ++Band)
		{
			const float BandZ = BaseZ + SegmentHeight * (Band + 1) / (SegmentBands + 1);
			AddBox(Pieces, Center, Width * 1.06f, Width * 1.06f, BandZ, BandThickness, StyleNeonBand, RandomValue, Yaw);
		}

		BaseZ += SegmentHeight;
		Width *= 0.75f;
	}

	// てっぺんの塔と、赤い航空灯
	const float SpireWidth = Width * 0.12f;
	AddBox(Pieces, Center, SpireWidth, SpireWidth, BaseZ, Mega.Height * 0.05f, StyleLandmark, RandomValue, Yaw);
	AddBox(Pieces, Center, SpireWidth * 1.5f, SpireWidth * 1.5f, BaseZ + Mega.Height * 0.05f, SpireWidth * 1.5f, StyleBeacon, RandomValue, Yaw);

	// 足もとの四すみの、支えのタワー(2 段)
	if (Mega.bCornerTowers)
	{
		const float CornerWidth = Mega.Width * 0.16f;
		const float CornerHeight = Mega.Height * 0.3f;
		const float CornerOffset = Mega.Width * 0.5f + CornerWidth * 0.35f;
		for (const float SignX : { -1.0f, 1.0f })
		{
			for (const float SignY : { -1.0f, 1.0f })
			{
				const FVector2D CornerCenter = Center + AxisX * (CornerOffset * SignX) + AxisY * (CornerOffset * SignY);
				AddBox(Pieces, CornerCenter, CornerWidth, CornerWidth, 0.0f, CornerHeight * 0.7f, StyleLandmark, RandomValue, Yaw);
				AddBox(Pieces, CornerCenter, CornerWidth * 0.6f, CornerWidth * 0.6f, CornerHeight * 0.7f, CornerHeight * 0.3f, StyleLandmark, RandomValue, Yaw);
			}
		}
	}
}

// ======================================================================
// L_Map3 用の数字をまとめて入れる
// ======================================================================

void ACityBackdrop::ApplyMegaCityPreset()
{
	Modify();   // Ctrl + Z でもどせるようにする

	// --- ツインタワー:まわりが高くなるので、大きくする(高さ 11km + 塔 1.5km) ---
	TwinTowers.bEnabled = true;
	TwinTowers.Height = 11000.0f;
	TwinTowers.Width = 520.0f;
	TwinTowers.Gap = 360.0f;
	TwinTowers.Distance = 2600.0f;
	TwinTowers.DirectionYaw = 0.0f;
	TwinTowers.Setbacks = 5;
	TwinTowers.SpireHeight = 1500.0f;
	TwinTowers.bSkyBridge = true;
	TwinTowers.SkyBridgeHeightRatio = 0.55f;

	// --- メガストラクチャー:ツインタワーの反対側、ビルの囲いのさらに外(18km 先)。太さ 4.5km・高さ 70km ---
	MegaStructure.bEnabled = true;
	MegaStructure.Distance = 18000.0f;
	MegaStructure.DirectionYaw = 180.0f;
	MegaStructure.Width = 4500.0f;
	MegaStructure.Height = 70000.0f;
	MegaStructure.Setbacks = 3;
	MegaStructure.BandCount = 24;
	MegaStructure.bCornerTowers = true;

	// --- 変な形のタワー 5 本(ツインタワー 0 度・メガストラクチャー 180 度の方角はあけておく) ---
	//                     形                          距離(m)  向き(度)  高さ(m)  太さ(m)  見た目
	OddTowers.Reset();
	OddTowers.Add(MakeOdd(ECityOddShape::Twisted,      1300.0f,   45.0f, 2400.0f, 160.0f, 1));
	OddTowers.Add(MakeOdd(ECityOddShape::Cocoon,       1000.0f,  110.0f, 1800.0f, 190.0f, 3));
	OddTowers.Add(MakeOdd(ECityOddShape::Spiral,       1500.0f,  215.0f, 2600.0f, 200.0f, 2));
	OddTowers.Add(MakeOdd(ECityOddShape::OffsetStack,  1150.0f,  265.0f, 2000.0f, 170.0f, 0));
	OddTowers.Add(MakeOdd(ECityOddShape::Gate,         1700.0f,  320.0f, 2200.0f, 320.0f, 4));

	// --- ふつうのビルの種類(Tiers)は使わない(敷き詰めゾーンにまかせる) ---
	Tiers.Reset();

	// --- 敷き詰めゾーン:まん中から遠くなるほど高くして、クレーターのように囲む(半径 16km まで) ---
	//                  名前           距離(m)          区画(m) ビルの割合    内側の高さ(m)    外側の高さ(m)    飛び出る確率・倍  段々 塔   マス目の向き
	FillZones.Reset();
	FillZones.Add(MakeZone(TEXT("足もと"),         45.0f,   700.0f,  45.0f, 0.55f, 0.85f,   40.0f,  200.0f,  150.0f,  380.0f, 0.04f, 1.8f, 1, 0.05f,  0.0f));
	FillZones.Add(MakeZone(TEXT("中間"),          700.0f,  2200.0f, 110.0f, 0.55f, 0.85f,  250.0f,  700.0f,  700.0f, 1600.0f, 0.06f, 1.8f, 2, 0.2f,  22.0f));
	FillZones.Add(MakeZone(TEXT("外側の壁"),     2200.0f,  4800.0f, 240.0f, 0.6f,  0.9f,  1300.0f, 2600.0f, 2400.0f, 4200.0f, 0.05f, 1.4f, 3, 0.3f,   9.0f));
	FillZones.Add(MakeZone(TEXT("いちばん外の壁"), 4800.0f, 10000.0f, 480.0f, 0.7f,  0.95f, 3600.0f, 5200.0f, 4800.0f, 7500.0f, 0.05f, 1.3f, 3, 0.25f, 31.0f));
	// 最外周:見上げたときの空を、もう一回り小さくする(てっぺんが 50〜55 度の高さに見える)。
	// メガストラクチャー(18km 先)の足もとには建たないので、メガストラクチャーは見えたまま
	FillZones.Add(MakeZone(TEXT("最外周の巨大な壁"), 10000.0f, 16000.0f, 1000.0f, 0.75f, 0.95f, 12000.0f, 16000.0f, 18000.0f, 24000.0f, 0.03f, 1.2f, 3, 0.2f, 13.0f));

	// --- 地面と道路の光・戦う場所の下の低いビル(屋上から見下ろしたとき、真っ黒にならないように) ---
	Streets.bEnabled = true;
	UnderPlayArea.bEnabled = true;

	Regenerate();
}

void ACityBackdrop::ApplyHighwayCorridorPreset()
{
	Modify();

	// --- 四方のビルを OFF にする(数字は残す) ---
	TwinTowers.bEnabled = false;
	OddTowers.Reset();
	for (FCityFillZone& Zone : FillZones)
	{
		Zone.bEnabled = false;
	}
	for (FCityGiantBuilding& Giant : GiantBuildings)
	{
		Giant.bEnabled = false;
	}
	UnderPlayArea.bEnabled = false;

	// --- メガストラクチャー:-X の奥(18km 先)。谷の奥に見える ---
	MegaStructure.bEnabled = true;
	MegaStructure.Distance = 18000.0f;
	MegaStructure.DirectionYaw = 180.0f;

	// --- ハイウェイの谷を ON にする(数字は最初の値にもどす) ---
	Corridor = FCityCorridor();
	Corridor.bEnabled = true;

	// --- 地面:前後の壁のいちばん外側(12 段なら、かどまで約 34km)までおおう ---
	Streets.GroundRadius = 36000.0f;

	Regenerate();
}

// ======================================================================
// 全部建て直す
// ======================================================================

void ACityBackdrop::Regenerate()
{
	if (!Buildings)
	{
		return;
	}

	Buildings->ClearInstances();
	if (BeaconPieces)
	{
		BeaconPieces->ClearInstances();
	}
	Buildings->SetStaticMesh(BuildingMesh);
	if (BuildingMaterial)
	{
		Buildings->SetMaterial(0, BuildingMaterial);
	}
	Buildings->SetCastShadow(bCastShadows);

	// 箱 1 つごとに、マテリアルへ 2 つの数字を渡す([0] = 見た目の種類、[1] = 0〜1 のランダム)
	Buildings->SetNumCustomDataFloats(2);

	if (!BuildingMesh)
	{
		return;
	}

	// 同じ Seed なら、いつも同じ乱数(同じ並び方)になる
	FRandomStream Random(Seed);
	TArray<FPiece> Pieces;

	// もう建てたビルの場所(上から見た四角)。重ならないように調べるのに使う。
	// 何千本もあるので、地面を 100m ごとのマスに分けて、近くのマスだけ調べる(速くするため)
	const float CellSize = 100.0f;   // m
	TArray<FBox2D> Placed;
	TMap<FIntPoint, TArray<int32>> Grid;

	auto CellOf = [CellSize](const FVector2D& P)
	{
		return FIntPoint(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize));
	};

	auto Overlaps = [&](const FBox2D& Box)
	{
		const FIntPoint Min = CellOf(Box.Min);
		const FIntPoint Max = CellOf(Box.Max);
		for (int32 X = Min.X - 1; X <= Max.X + 1; ++X)
		{
			for (int32 Y = Min.Y - 1; Y <= Max.Y + 1; ++Y)
			{
				if (const TArray<int32>* Indices = Grid.Find(FIntPoint(X, Y)))
				{
					for (const int32 Index : *Indices)
					{
						if (Placed[Index].Intersect(Box))
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	};

	auto Reserve = [&](const FBox2D& Box)
	{
		const int32 NewIndex = Placed.Add(Box);
		const FIntPoint MinCell = CellOf(Box.Min);
		const FIntPoint MaxCell = CellOf(Box.Max);
		for (int32 X = MinCell.X; X <= MaxCell.X; ++X)
		{
			for (int32 Y = MinCell.Y; Y <= MaxCell.Y; ++Y)
			{
				Grid.FindOrAdd(FIntPoint(X, Y)).Add(NewIndex);
			}
		}
	};

	const FBox2D PlayArea(-PlayAreaHalfSize, PlayAreaHalfSize);

	// --- 1. シンボルのツインタワー(いちばん先に建てて、場所を取っておく) ---
	if (TwinTowers.bEnabled)
	{
		const float YawRad = FMath::DegreesToRadians(TwinTowers.DirectionYaw);
		const FVector2D Forward(FMath::Cos(YawRad), FMath::Sin(YawRad));
		const FVector2D Side(-Forward.Y, Forward.X);
		const FVector2D Middle = Forward * TwinTowers.Distance;
		const float Offset = (TwinTowers.Gap + TwinTowers.Width) * 0.5f;
		const float TwinRandom = Random.FRand();

		for (const float Sign : { -1.0f, 1.0f })
		{
			const FVector2D Center = Middle + Side * Offset * Sign;
			// 2 本が同じ形になるように、段々の細くなり方は同じ乱数から作る
			FRandomStream TowerRandom(Seed + 777);
			AddTower(Pieces, Center, TwinTowers.Width, TwinTowers.Width, TwinTowers.Height, TwinTowers.Setbacks,
				TwinTowers.SpireHeight, StyleLandmark, TwinRandom, TowerRandom);

			const FVector2D Half(TwinTowers.Width * 0.5f, TwinTowers.Width * 0.5f);
			Reserve(FBox2D(Center - Half, Center + Half).ExpandBy(Spacing));
		}

		// 2 本をつなぐ空中の渡り廊下(向きが斜めでも、箱は X・Y にそろえて置く)
		if (TwinTowers.bSkyBridge)
		{
			const FVector2D Delta = Side * (Offset * 2.0f);
			const float BridgeThickness = TwinTowers.Width * 0.3f;
			const float SizeX = FMath::Max(FMath::Abs(Delta.X), BridgeThickness);
			const float SizeY = FMath::Max(FMath::Abs(Delta.Y), BridgeThickness);
			// 渡り廊下の厚さ:ふつうは 40m。タワーが太いときは、それに合わせて厚くする
			const float BridgeHeight = FMath::Max(40.0f, TwinTowers.Width * 0.18f);
			AddBox(Pieces, Middle, SizeX, SizeY, TwinTowers.Height * TwinTowers.SkyBridgeHeightRatio, BridgeHeight,
				StyleLandmark, TwinRandom);
		}

		// ツインタワーのあいだの地面にも、ほかのビルを建てない
		const FVector2D MiddleHalf(TwinTowers.Gap * 0.5f + 10.0f, TwinTowers.Gap * 0.5f + 10.0f);
		Reserve(FBox2D(Middle - MiddleHalf, Middle + MiddleHalf));
	}

	// --- 1.5 メガストラクチャー(使うときだけ。ほかの並び方が変わらないように、乱数は別にする) ---
	if (MegaStructure.bEnabled)
	{
		FRandomStream MegaRandom(Seed + 9001);
		const FVector2D Center = PolarToPosition(MegaStructure.DirectionYaw, MegaStructure.Distance);
		// メガストラクチャーは、まん中のほうを向かせる
		AddMegaStructure(Pieces, MegaStructure, Center, MegaStructure.DirectionYaw, MegaRandom.FRand());

		// まわりにビルを建てない場所(回っても、四すみの支えタワーまで入る大きさ)
		const float Half = MegaStructure.Width * 0.85f;
		Reserve(FBox2D(Center - FVector2D(Half, Half), Center + FVector2D(Half, Half)).ExpandBy(Spacing));
	}

	// --- 1.7 変な形のタワー(これも乱数は別にする) ---
	if (OddTowers.Num() > 0)
	{
		FRandomStream OddRandom(Seed + 4242);
		for (const FCityOddTower& Tower : OddTowers)
		{
			const FVector2D Center = PolarToPosition(Tower.DirectionYaw, Tower.Distance);
			// 「前」がまん中のほうを向くようにする(門の穴が、戦う場所から見える)
			const float FacingYaw = Tower.DirectionYaw + 180.0f;
			AddOddTower(Pieces, Tower, Center, FacingYaw, OddRandom.FRand(), OddRandom);

			const float Half = Tower.Width * 0.8f;
			Reserve(FBox2D(Center - FVector2D(Half, Half), Center + FVector2D(Half, Half)).ExpandBy(Spacing));
		}
	}

	// --- 1.8 巨大ビル(これも乱数は別にする) ---
	for (int32 GiantIndex = 0; GiantIndex < GiantBuildings.Num(); ++GiantIndex)
	{
		const FCityGiantBuilding& Giant = GiantBuildings[GiantIndex];

		// 使わない(Enabled が OFF の)巨大ビルは飛ばす
		if (!Giant.bEnabled){		
			continue;
		}
		FRandomStream GiantRandom(Seed + 5150 + GiantIndex);
		const float Style = static_cast<float>(FMath::Clamp(Giant.Style, 0, 4));
		AddTower(Pieces, Giant.Location, Giant.Size.X, Giant.Size.Y, Giant.Height, Giant.Setbacks, Giant.SpireHeight,
			Style, GiantRandom.FRand(), GiantRandom, Giant.Yaw);

		// 足もとの四角の半分の大きさ(ビルが回っているときは、回ったビルがすっぽり入る四角にする)
		const float YawRad = FMath::DegreesToRadians(Giant.Yaw);
		const float AbsCos = FMath::Abs(FMath::Cos(YawRad));
		const float AbsSin = FMath::Abs(FMath::Sin(YawRad));
		const FVector2D Half((Giant.Size.X * AbsCos + Giant.Size.Y * AbsSin) * 0.5f, (Giant.Size.X * AbsSin + Giant.Size.Y * AbsCos) * 0.5f);

		// 足もとの四角を、ほかのビルを建てない場所として取っておく
		Reserve(FBox2D(Giant.Location - Half, Giant.Location + Half).ExpandBy(Spacing));
	}

	// --- 1.9 ハイウェイの谷(使うときだけ。乱数は別にする) ---
	// 道路は、この Actor の位置を通って X の向きにのびている、と考える(L_Map4 の Highway_Root の Yaw = 0)
	if (Corridor.bEnabled)
	{
		FRandomStream CorridorRandom(Seed + 8080);
		const float MinX = FMath::Min(Corridor.XRange.X, Corridor.XRange.Y);
		const float MaxX = FMath::Max(Corridor.XRange.X, Corridor.XRange.Y);

		// 範囲(いちばん小さい値と大きい値)の中から、ランダムな数を 1 つ出す、小さな関数
		auto RandomIn = [&](const FVector2D& Range) -> float
		{
			return static_cast<float>(CorridorRandom.FRandRange(FMath::Min(Range.X, Range.Y), FMath::Max(Range.X, Range.Y)));
		};

		// 回ったビルがすっぽり入る四角の「半分の大きさ」を出す、小さな関数(巨大ビルと同じ計算)
		auto RotatedHalf = [](float SizeX, float SizeY, float Yaw)
		{
			const float YawRad = FMath::DegreesToRadians(Yaw);
			const float AbsCos = FMath::Abs(FMath::Cos(YawRad));
			const float AbsSin = FMath::Abs(FMath::Sin(YawRad));
			return FVector2D((SizeX * AbsCos + SizeY * AbsSin) * 0.5f, (SizeX * AbsSin + SizeY * AbsCos) * 0.5f);
		};

		// ---------- 外側の列:道路の左右(と前後)に、階段になった巨大ビルの列 ----------
		const int32 Steps = FMath::Max(Corridor.StepCount, 0);
		const int32 TotalRows = Steps + FMath::Max(Corridor.RowCount, 0);
		// 列の番号:0 〜 Steps - 1 が階段の段(手前ほど低い)、そのうしろが今の大きさの列

		// 列の番号から、その列の高さの範囲を出す、小さな関数
		auto RowHeightOf = [&](int32 Row) -> FVector2D
		{
			if (Row < Steps)
			{
				const float Alpha = static_cast<float>(Row) / static_cast<float>(Steps);
				// かけ算で少しずつ大きくする:手前の段の高さ × (今の大きさ ÷ 手前の段)^割合
				return FVector2D(
					Corridor.StepHeightRange.X * FMath::Pow(Corridor.RowHeightRange.X / FMath::Max(Corridor.StepHeightRange.X, 1.0), Alpha),
					Corridor.StepHeightRange.Y * FMath::Pow(Corridor.RowHeightRange.Y / FMath::Max(Corridor.StepHeightRange.Y, 1.0), Alpha));
			}
			return Corridor.RowHeightRange * FMath::Pow(Corridor.BackRowHeightMultiplier, Row - Steps);
		};

		// 左右の壁で、道路のまん中からの距離 Dist の所が、何番の列にあたるかを出す、小さな関数(列より手前なら -1)
		auto SideRowAt = [&](float Dist) -> int32
		{
			if (Dist < Corridor.RowDistance)
			{
				return -1;
			}
			return FMath::Min(FMath::FloorToInt((Dist - Corridor.RowDistance) / FMath::Max(Corridor.RowSpacing, 10.0f)), TotalRows - 1);
		};

		// 列 1 本ぶんのビルを並べる、小さな関数(左右の壁にも、前後の壁にも使う)
		// bAlongX = true なら X の向きにのびる列(左右の壁)、false なら Y の向きにのびる列(前後の壁)
		// Side = どちら側か(-1 / +1)、NearDist = 道路のまん中から、列の手前の面までの距離
		// WalkMin / WalkMax = 列がのびる範囲、Row = 列の番号(高さを決める)
		auto BuildRow = [&](bool bAlongX, float Side, float NearDist, float WalkMin, float WalkMax, int32 Row)
		{
			float Walk = WalkMin + CorridorRandom.FRandRange(0.0f, FMath::Max(Corridor.RowGapRange.X, Corridor.RowGapRange.Y));
			while (Walk < WalkMax)
			{
				const float Width = FMath::Max(RandomIn(Corridor.RowWidthRange), 10.0f);
				const float Depth = FMath::Max(RandomIn(Corridor.RowDepthRange), 10.0f);
				const float Push = CorridorRandom.FRandRange(0.0f, Corridor.RowJitter);
				const float Yaw = CorridorRandom.FRandRange(-Corridor.RowYawJitter, Corridor.RowYawJitter);
				const float Along = Walk + Width * 0.5f;
				const float Across = Side * (NearDist + Push + Depth * 0.5f);

				Walk += Width + FMath::Max(RandomIn(Corridor.RowGapRange), 0.0f);

				const FVector2D Center = bAlongX ? FVector2D(Along, Across) : FVector2D(Across, Along);
				const float SizeX = bAlongX ? Width : Depth;
				const float SizeY = bAlongX ? Depth : Width;
				const FVector2D Half = RotatedHalf(SizeX, SizeY, Yaw);
				const FBox2D Box(Center - Half, Center + Half);
				if (Box.Intersect(PlayArea) || Overlaps(Box))
				{
					continue;
				}

				// 前後の壁のかどは、左右の壁の同じ距離の列とくらべて、高いほうの列に合わせる(すり鉢の形にして、かどのすき間をなくす)
				const int32 HeightRow = bAlongX ? Row : FMath::Max(Row, SideRowAt(FMath::Abs(Along)));
				const float Height = RandomIn(RowHeightOf(HeightRow));
				const int32 Setbacks = CorridorRandom.RandRange(0, FMath::Max(Corridor.RowMaxSetbacks, 0));
				const float SpireHeight = (CorridorRandom.FRand() < Corridor.RowSpireChance) ? Height * CorridorRandom.FRandRange(0.03f, 0.08f) : 0.0f;
				const float Style = static_cast<float>(CorridorRandom.RandRange(0, NumNormalStyles - 1));
				AddTower(Pieces, Center, SizeX, SizeY, Height, Setbacks, SpireHeight, Style, CorridorRandom.FRand(), CorridorRandom, Yaw);
				Reserve(Box.ExpandBy(Spacing));
			}
		};

		// --- 左右の壁 ---
		for (const float Side : { -1.0f, 1.0f })
		{
			for (int32 Row = 0; Row < TotalRows; ++Row)
			{
				BuildRow(true, Side, Corridor.RowDistance + Corridor.RowSpacing * Row, MinX, MaxX, Row);
			}
		}

		// --- 前後の壁:X のはしの外側に、Y の向きにのびる列 ---
		if (Corridor.bEndWalls)
		{
			const float OuterExtent = Corridor.RowDistance + Corridor.RowSpacing * TotalRows;
			for (const float Side : { -1.0f, 1.0f })
			{
				const float EndNear = FMath::Max((Side < 0.0f) ? -MinX : MaxX, 0.0f);
				for (int32 Row = 0; Row < TotalRows; ++Row)
				{
					BuildRow(false, Side, EndNear + Corridor.RowSpacing * Row, -OuterExtent, OuterExtent, Row);
				}
			}
		}

		// ---------- あいだのビル群:道路と外側の列のあいだ。てっぺんに子ビル ----------
		const float Lot = FMath::Max(Corridor.InnerLotSize, 20.0f);
		const float FillMin = FMath::Clamp(FMath::Min(Corridor.InnerFillRatio.X, Corridor.InnerFillRatio.Y), 0.1f, 1.0f);
		const float FillMax = FMath::Clamp(FMath::Max(Corridor.InnerFillRatio.X, Corridor.InnerFillRatio.Y), FillMin, 1.0f);
		const float InnerEnd = Corridor.RowDistance - Spacing;
		const int32 CellsX = FMath::FloorToInt((MaxX - MinX) / Lot);
		const int32 CellsY = FMath::FloorToInt((InnerEnd - Corridor.InnerStart) / Lot);
		const FCityRooftopChildren& Child = Corridor.Children;

		for (const float Side : { -1.0f, 1.0f })
		{
			for (int32 GX = 0; GX < CellsX; ++GX)
			{
				for (int32 GY = 0; GY < CellsY; ++GY)
				{
					if (CorridorRandom.FRand() < Corridor.InnerEmptyChance)
					{
						continue;
					}

					const float SizeX = Lot * CorridorRandom.FRandRange(FillMin, FillMax);
					const float SizeY = Lot * CorridorRandom.FRandRange(FillMin, FillMax);
					const FVector2D LotCenter(MinX + (GX + 0.5f) * Lot, Side * (Corridor.InnerStart + (GY + 0.5f) * Lot));
					const FVector2D Shift(CorridorRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeX), CorridorRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeY));
					const FVector2D Center = LotCenter + Shift;
					const FVector2D Half(SizeX * 0.5f, SizeY * 0.5f);
					const FBox2D Box(Center - Half, Center + Half);
					if (Box.Intersect(PlayArea) || Overlaps(Box))
					{
						continue;
					}

					const float Height = CorridorRandom.FRandRange(Corridor.InnerHeightRange.X, Corridor.InnerHeightRange.Y);
					const int32 Setbacks = CorridorRandom.RandRange(0, FMath::Max(Corridor.InnerMaxSetbacks, 0));
					const float SpireHeight = (CorridorRandom.FRand() < Corridor.InnerSpireChance) ? Height * CorridorRandom.FRandRange(0.08f, 0.18f) : 0.0f;
					const float Style = static_cast<float>(CorridorRandom.RandRange(0, NumNormalStyles - 1));
					FTowerTop Top;
					AddTower(Pieces, Center, SizeX, SizeY, Height, Setbacks, SpireHeight, Style, CorridorRandom.FRand(), CorridorRandom, 0.0f, 0.0f, &Top);
					Reserve(Box.ExpandBy(Spacing * 0.5f));

					// ----- 屋上の街(親のビルの屋上に、子ビルをたくさん建てる) -----
					if (Center.X < FMath::Min(Child.XRange.X, Child.XRange.Y) || Center.X > FMath::Max(Child.XRange.X, Child.XRange.Y))
					{
						continue;
					}
					if (CorridorRandom.FRand() >= Child.Chance)
					{
						continue;
					}

					const FBox2D Roof(Center - FVector2D(Top.SizeX, Top.SizeY) * 0.5f, Center + FVector2D(Top.SizeX, Top.SizeY) * 0.5f);
					const bool bHasAntenna = Top.AntennaHalf > 0.0f;
					const FBox2D Antenna = FBox2D(Center - FVector2D(Top.AntennaHalf), Center + FVector2D(Top.AntennaHalf)).ExpandBy(5.0f);
					const float EdgeDepthMax = FMath::Max(Child.EdgeDepthRange.X, Child.EdgeDepthRange.Y);
					const float Inset = Child.bEdgeBuildings ? EdgeDepthMax + 10.0f : 10.0f;

					// --- 色のルール:親・子・孫(ふちのビル)は、全部ちがう色にする ---
					// 親とちがう色(見た目の種類)を集めて、順番を混ぜる → 1 つ目を孫ビル、のこりを子ビルに使う
					TArray<int32, TInlineAllocator<4>> OtherStyles;
					for (int32 S = 0; S < NumNormalStyles; ++S)
					{
						if (S != static_cast<int32>(Style))
						{
							OtherStyles.Add(S);
						}
					}
					for (int32 I = OtherStyles.Num() - 1; I > 0; --I)
					{
						OtherStyles.Swap(I, CorridorRandom.RandRange(0, I));
					}
					const float GrandchildStyle = static_cast<float>(OtherStyles[0]);
					const int32 FirstChildStyle = (Child.bEdgeBuildings && OtherStyles.Num() > 1) ? 1 : 0;

					// --- ふちのビル(孫ビル。屋上のふちにそって、子ビルより低いビルを並べる) ---
					if (Child.bEdgeBuildings)
					{
						// ふち 1 本ぶんに、ビルを並べる小さな関数
						// EdgeStart = ふちの始まりの点、EdgeDir = ふちの向き、EdgeLength = ふちの長さ、EdgeInward = 屋上の内側の向き
						auto AddEdgeRow = [&](const FVector2D& EdgeStart, const FVector2D& EdgeDir, float EdgeLength, const FVector2D& EdgeInward)
						{
							float Walked = 0.0f;
							while (Walked < EdgeLength)
							{
								const float EdgeLen = FMath::Min(RandomIn(Child.EdgeLengthRange), EdgeLength - Walked);
								const float EdgeDepth = RandomIn(Child.EdgeDepthRange);
								const FVector2D EdgeCenter = EdgeStart + EdgeDir * (Walked + EdgeLen * 0.5f) + EdgeInward * (EdgeDepth * 0.5f);
								Walked += EdgeLen + FMath::Max(RandomIn(Child.EdgeGapRange), 0.0f);

								if (EdgeLen < 10.0f)
								{
									continue;
								}
								const float EdgeSizeX = (EdgeDir.X != 0.0f) ? EdgeLen : EdgeDepth;
								const float EdgeSizeY = (EdgeDir.X != 0.0f) ? EdgeDepth : EdgeLen;
								const FBox2D EdgeBox(EdgeCenter - FVector2D(EdgeSizeX, EdgeSizeY) * 0.5f, EdgeCenter + FVector2D(EdgeSizeX, EdgeSizeY) * 0.5f);
								if (bHasAntenna && EdgeBox.Intersect(Antenna))
								{
									continue;
								}
								AddTower(Pieces, EdgeCenter, EdgeSizeX, EdgeSizeY, RandomIn(Child.EdgeHeightRange), 0, 0.0f, GrandchildStyle, CorridorRandom.FRand(), CorridorRandom, 0.0f, Top.TopZ);
							}
						};

						const float RoofSizeX = Roof.Max.X - Roof.Min.X;
						const float RoofSizeY = Roof.Max.Y - Roof.Min.Y;
						AddEdgeRow(FVector2D(Roof.Min.X, Roof.Min.Y), FVector2D(1.0f, 0.0f), RoofSizeX, FVector2D(0.0f, 1.0f));
						AddEdgeRow(FVector2D(Roof.Min.X, Roof.Max.Y), FVector2D(1.0f, 0.0f), RoofSizeX, FVector2D(0.0f, -1.0f));
						AddEdgeRow(FVector2D(Roof.Min.X, Roof.Min.Y + EdgeDepthMax), FVector2D(0.0f, 1.0f), RoofSizeY - EdgeDepthMax * 2.0f, FVector2D(1.0f, 0.0f));
						AddEdgeRow(FVector2D(Roof.Max.X, Roof.Min.Y + EdgeDepthMax), FVector2D(0.0f, 1.0f), RoofSizeY - EdgeDepthMax * 2.0f, FVector2D(-1.0f, 0.0f));
					}

					// --- マス目(屋上のまん中を細かく分けて、マス目ごとに子ビルを 1 本) ---
					const float GridMinX = Roof.Min.X + Inset;
					const float GridMinY = Roof.Min.Y + Inset;
					const float GridSizeX = Roof.Max.X - Inset - GridMinX;
					const float GridSizeY = Roof.Max.Y - Inset - GridMinY;
					const int32 NumCellsX = FMath::FloorToInt(GridSizeX / FMath::Max(Child.CellSize, 10.0f));
					const int32 NumCellsY = FMath::FloorToInt(GridSizeY / FMath::Max(Child.CellSize, 10.0f));
					if (NumCellsX <= 0 || NumCellsY <= 0)
					{
						continue;
					}
					const float CellX = GridSizeX / NumCellsX;
					const float CellY = GridSizeY / NumCellsY;
					const float CellFillMin = FMath::Clamp(FMath::Min(Child.CellFillRatio.X, Child.CellFillRatio.Y), 0.1f, 1.0f);
					const float CellFillMax = FMath::Clamp(FMath::Max(Child.CellFillRatio.X, Child.CellFillRatio.Y), CellFillMin, 1.0f);

					for (int32 CX = 0; CX < NumCellsX; ++CX)
					{
						for (int32 CY = 0; CY < NumCellsY; ++CY)
						{
							const FVector2D CellCenter(GridMinX + (CX + 0.5f) * CellX, GridMinY + (CY + 0.5f) * CellY);
							const FBox2D CellBox(CellCenter - FVector2D(CellX, CellY) * 0.5f, CellCenter + FVector2D(CellX, CellY) * 0.5f);
							if (bHasAntenna && CellBox.Intersect(Antenna))
							{
								continue;
							}
							
							// 子ビルの高さ
							const float ChildHeight = CorridorRandom.FRandRange(Child.HeightRange.X, Child.HeightRange.Y);

							const float ChildX = CellX * CorridorRandom.FRandRange(CellFillMin, CellFillMax);
							const float ChildY = CellY * CorridorRandom.FRandRange(CellFillMin, CellFillMax);
							const FVector2D ChildCenter = CellCenter + FVector2D(CorridorRandom.FRandRange(-0.5f, 0.5f) * (CellX - ChildX), CorridorRandom.FRandRange(-0.5f, 0.5f) * (CellY - ChildY));
							const int32 ChildSetbacks = CorridorRandom.RandRange(0, FMath::Max(Child.MaxSetbacks, 0));
							const float ChildSpire = (CorridorRandom.FRand() < Child.SpireChance) ? ChildHeight * CorridorRandom.FRandRange(0.08f, 0.18f) : 0.0f;
							const float ChildStyle = static_cast<float>(OtherStyles[CorridorRandom.RandRange(FirstChildStyle, OtherStyles.Num() - 1)]);
							AddTower(Pieces, ChildCenter, ChildX, ChildY, ChildHeight, ChildSetbacks, ChildSpire, ChildStyle, CorridorRandom.FRand(), CorridorRandom, 0.0f, Top.TopZ);
						}
					}
				}
			}
		}
	}

	// --- 2. ふつうのビル(種類ごとに、上から順に) ---
	for (const FCityBuildingTier& Tier : Tiers)
	{
		for (int32 i = 0; i < Tier.Count; ++i)
		{
			// 空いている場所が見つかるまで、何回か場所を選び直す(見つからなければ、その 1 本はあきらめる)
			for (int32 Attempt = 0; Attempt < 30; ++Attempt)
			{
				const float Height = Random.FRandRange(Tier.HeightRange.X, Tier.HeightRange.Y);
				const float SizeX = Random.FRandRange(Tier.WidthRange.X, Tier.WidthRange.Y);
				const float SizeY = Random.FRandRange(Tier.WidthRange.X, Tier.WidthRange.Y);

				// まん中からの向きと距離を選ぶ(sqrt を使うと、遠いほうにも同じくらいの密度で並ぶ)
				const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
				const float MinDist = FMath::Max(Tier.DistanceRange.X, 0.0f);
				const float MaxDist = FMath::Max(Tier.DistanceRange.Y, MinDist + 1.0f);
				const float T = Random.FRand();
				const float Dist = FMath::Sqrt(FMath::Lerp(MinDist * MinDist, MaxDist * MaxDist, T));
				const FVector2D Center(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist);

				// 上から見た四角(すき間の分だけ大きくして、重なりを調べる)
				const FVector2D Half(SizeX * 0.5f, SizeY * 0.5f);
				const FBox2D BoxWithSpacing = FBox2D(Center - Half, Center + Half).ExpandBy(Spacing * 0.5f);

				// 戦う場所の中や、ほかのビルと重なるなら、選び直す
				if (BoxWithSpacing.Intersect(PlayArea) || Overlaps(BoxWithSpacing))
				{
					continue;
				}

				// 建てる場所が決まった。見た目の種類・段々・塔もランダムで決める
				Reserve(BoxWithSpacing);
				const float Style = static_cast<float>(Random.RandRange(0, NumNormalStyles - 1));
				const float RandomValue = Random.FRand();
				const int32 Setbacks = Random.RandRange(0, FMath::Max(Tier.MaxSetbacks, 0));
				const float SpireHeight = (Random.FRand() < Tier.SpireChance) ? Height * Random.FRandRange(0.08f, 0.18f) : 0.0f;
				AddTower(Pieces, Center, SizeX, SizeY, Height, Setbacks, SpireHeight, Style, RandomValue, Random);
				break;
			}
		}
	}

	// --- 2.5 敷き詰めゾーン(マス目の区画に、1 本ずつビルを建てる) ---
	for (int32 ZoneIndex = 0; ZoneIndex < FillZones.Num(); ++ZoneIndex)
	{
		const FCityFillZone& Zone = FillZones[ZoneIndex];
		if (!Zone.bEnabled)
		{
			continue;
		}

		// ゾーンごとに乱数を分ける(1 つのゾーンの数字を変えても、ほかのゾーンの並び方は変わらない)
		FRandomStream ZoneRandom(Seed * 31 + ZoneIndex * 7919 + 101);

		const float Lot = FMath::Max(Zone.LotSize, 5.0f);
		const float MinDist = FMath::Max(Zone.DistanceRange.X, 0.0f);
		const float MaxDist = FMath::Max(Zone.DistanceRange.Y, MinDist + 1.0f);
		const float FillMin = FMath::Clamp(FMath::Min(Zone.FillRatio.X, Zone.FillRatio.Y), 0.1f, 1.0f);
		const float FillMax = FMath::Clamp(FMath::Max(Zone.FillRatio.X, Zone.FillRatio.Y), FillMin, 1.0f);
		const int32 MaxSetbacks = FMath::Max(Zone.MaxSetbacks, 0);

		// マス目の向き(GridYaw 度だけ回したマス目にする)
		const float GridYawRad = FMath::DegreesToRadians(Zone.GridYaw);
		const FVector2D AxisX(FMath::Cos(GridYawRad), FMath::Sin(GridYawRad));
		const FVector2D AxisY(-AxisX.Y, AxisX.X);
		const float AbsCos = FMath::Abs(AxisX.X);
		const float AbsSin = FMath::Abs(AxisX.Y);

		// まん中から MaxDist までをおおう、マス目を全部調べる
		const int32 HalfCells = FMath::CeilToInt(MaxDist / Lot);
		for (int32 GX = -HalfCells; GX < HalfCells; ++GX)
		{
			for (int32 GY = -HalfCells; GY < HalfCells; ++GY)
			{
				// 区画のまん中(回す前のマス目の上での位置)。距離の範囲の外なら、建てない
				const FVector2D LotLocal((GX + 0.5f) * Lot, (GY + 0.5f) * Lot);
				const float Dist = LotLocal.Size();
				if (Dist < MinDist || Dist >= MaxDist)
				{
					continue;
				}
				if (ZoneRandom.FRand() < Zone.EmptyChance)
				{
					continue;   // 空き地
				}

				// ビルの大きさ(区画の何割か)と、区画の中での位置(少しずらす)
				const float SizeX = Lot * ZoneRandom.FRandRange(FillMin, FillMax);
				const float SizeY = Lot * ZoneRandom.FRandRange(FillMin, FillMax);
				const FVector2D Shift(ZoneRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeX), ZoneRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeY));
				const FVector2D Local = LotLocal + Shift;
				const FVector2D Center = AxisX * Local.X + AxisY * Local.Y;

				// 上から見た四角(マス目が回っているときは、回ったビルがすっぽり入る四角)
				const FVector2D Half((SizeX * AbsCos + SizeY * AbsSin) * 0.5f, (SizeX * AbsSin + SizeY * AbsCos) * 0.5f);
				const FBox2D Box(Center - Half, Center + Half);

				// 戦う場所の中や、先に建てた大きなビル(ツインタワーなど)と重なるなら、建てない
				if (Box.Intersect(PlayArea) || Overlaps(Box))
				{
					continue;
				}

				// 高さ:内側のふち(Height Near)から外側のふち(Height Far)へ、距離に合わせてだんだん変わる
				const float T = FMath::Clamp((Dist - MinDist) / (MaxDist - MinDist), 0.0f, 1.0f);
				const float LowHeight = FMath::Lerp(Zone.HeightNear.X, Zone.HeightFar.X, T);
				const float HighHeight = FMath::Lerp(Zone.HeightNear.Y, Zone.HeightFar.Y, T);
				float Height = FMath::Lerp(LowHeight, HighHeight, ZoneRandom.FRand());
				if (ZoneRandom.FRand() < Zone.TallChance)
				{
					Height *= Zone.TallMultiplier;   // たまに飛び出た高いビル
				}

				const float Style = static_cast<float>(ZoneRandom.RandRange(0, NumNormalStyles - 1));
				const float RandomValue = ZoneRandom.FRand();
				const int32 Setbacks = ZoneRandom.RandRange(0, MaxSetbacks);
				const float SpireHeight = (ZoneRandom.FRand() < Zone.SpireChance) ? Height * ZoneRandom.FRandRange(0.08f, 0.18f) : 0.0f;
				AddTower(Pieces, Center, SizeX, SizeY, Height, Setbacks, SpireHeight, Style, RandomValue, ZoneRandom, Zone.GridYaw);
			}
		}
	}

	// --- 2.7 戦う場所の下の低いビル(乱数は別にするので、ほかの並び方は変わらない) ---
	if (UnderPlayArea.bEnabled)
	{
		FRandomStream UnderRandom(Seed + 2024);
		const float Lot = FMath::Max(UnderPlayArea.LotSize, 5.0f);
		const float FillMin = FMath::Clamp(FMath::Min(UnderPlayArea.FillRatio.X, UnderPlayArea.FillRatio.Y), 0.1f, 1.0f);
		const float FillMax = FMath::Clamp(FMath::Max(UnderPlayArea.FillRatio.X, UnderPlayArea.FillRatio.Y), FillMin, 1.0f);
		const float MinH = FMath::Min(UnderPlayArea.HeightRange.X, UnderPlayArea.HeightRange.Y);
		const float MaxH = FMath::Max(UnderPlayArea.HeightRange.X, UnderPlayArea.HeightRange.Y);

		// 戦う場所の四角を、区画のマス目に分ける(マス目は、まん中を境目にそろえる)
		const int32 CellsX = FMath::CeilToInt(PlayAreaHalfSize.X / Lot);
		const int32 CellsY = FMath::CeilToInt(PlayAreaHalfSize.Y / Lot);
		for (int32 GX = -CellsX; GX < CellsX; ++GX)
		{
			for (int32 GY = -CellsY; GY < CellsY; ++GY)
			{
				const FVector2D LotCenter((GX + 0.5f) * Lot, (GY + 0.5f) * Lot);
				// 区画のまん中が戦う場所の四角の外なら、建てない
				if (FMath::Abs(LotCenter.X) > PlayAreaHalfSize.X || FMath::Abs(LotCenter.Y) > PlayAreaHalfSize.Y)
				{
					continue;
				}
				if (UnderRandom.FRand() < UnderPlayArea.EmptyChance)
				{
					continue;   // 空き地(地面と道路の光が見える)
				}

				const float SizeX = Lot * UnderRandom.FRandRange(FillMin, FillMax);
				const float SizeY = Lot * UnderRandom.FRandRange(FillMin, FillMax);
				const FVector2D Shift(UnderRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeX), UnderRandom.FRandRange(-0.5f, 0.5f) * (Lot - SizeY));
				const float Height = UnderRandom.FRandRange(MinH, MaxH);
				const float Style = static_cast<float>(UnderRandom.RandRange(0, NumNormalStyles - 1));
				AddTower(Pieces, LotCenter + Shift, SizeX, SizeY, Height, UnderRandom.RandRange(0, 1), 0.0f, Style, UnderRandom.FRand(), UnderRandom);
			}
		}
	}

	// --- 3. 点滅させるなら、赤い航空灯だけ別の部品に分ける ---
	// (Beacon Material が空なら、 Buildings に入れて M_CityWindows で光りっぱなし)
	const bool bBlinkBeacons = (BeaconPieces != nullptr) && (BeaconMaterial != nullptr);
	TArray<FPiece> BeaconList;
	if (bBlinkBeacons)
	{
		TArray<FPiece> BuildingList;
		BuildingList.Reserve(Pieces.Num());
		for (const FPiece& Piece : Pieces)
		{
			if (Piece.Style == StyleBeacon)
			{
				BeaconList.Add(Piece);
			}
			else
			{
				BuildingList.Add(Piece);
			}
		}
		Pieces = MoveTemp(BuildingList);
	}

	// --- 4. まとめて追加(1 本ずつより速い)。位置はこの Actor から見た位置 ---
	TArray<FTransform> Transforms;
	Transforms.Reserve(Pieces.Num());
	for (const FPiece& Piece : Pieces)
	{
		Transforms.Add(Piece.Transform);
	}
	Buildings->AddInstances(Transforms, false, false);

	// 箱ごとに、マテリアルへ渡す数字を入れる
	for (int32 i = 0; i < Pieces.Num(); ++i)
	{
		const float Data[2] = { Pieces[i].Style, Pieces[i].Random };
		Buildings->SetCustomData(i, MakeArrayView(Data, 2), false);
	}
	Buildings->MarkRenderStateDirty();

	// --- 5. 点滅する赤い航空灯 ---
	RegenerateBeacons(BeaconList);

	// --- 6. 地面と道路の光 ---
	RegenerateStreets();
}

// ======================================================================
// 点滅する赤い航空灯
// ======================================================================

void ACityBackdrop::RegenerateBeacons(const TArray<FPiece>& BeaconList)
{
	if (!BeaconPieces)
	{
		return;
	}

	BeaconPieces->ClearInstances();
	BeaconPieces->SetStaticMesh(BuildingMesh);
	if (BeaconMaterial)
	{
		BeaconPieces->SetMaterial(0, BeaconMaterial);
	}
	// 箱 1 つごとに、マテリアルへ 6 つの数字を渡す
	// [0][1][2] = 色(赤・緑・青)、[3] = タイミングのずれ(0〜1)、[4] = 1 回の点滅の秒数、[5] = 光っている割合
	BeaconPieces->SetNumCustomDataFloats(6);

	if (BeaconList.Num() == 0)
	{
		BeaconPieces->MarkRenderStateDirty();
		return;
	}

	TArray<FTransform> Transforms;
	Transforms.Reserve(BeaconList.Num());
	for (const FPiece& Piece : BeaconList)
	{
		Transforms.Add(Piece.Transform);
	}
	BeaconPieces->AddInstances(Transforms, false, false);

	const float MinPeriod = FMath::Min(Beacons.PeriodRange.X, Beacons.PeriodRange.Y);
	const float MaxPeriod = FMath::Max(Beacons.PeriodRange.X, Beacons.PeriodRange.Y);
	const float MinOn = FMath::Min(Beacons.OnRatioRange.X, Beacons.OnRatioRange.Y);
	const float MaxOn = FMath::Max(Beacons.OnRatioRange.X, Beacons.OnRatioRange.Y);

	for (int32 i = 0; i < BeaconList.Num(); ++i)
	{
		// 点滅のタイミングは「ビルごとのランダムな数字(Random)」から作る。
		// → 同じビルの航空灯は同じタイミング(同時に光る)、ちがうビルはバラバラになる。
		// Seed も混ぜるので、Seed を変えるとタイミングも変わる
		FRandomStream BlinkRandom(static_cast<int32>(GetTypeHash(BeaconList[i].Random)) ^ (Seed * 7919));
		const float Phase = BlinkRandom.FRand();
		const float Period = FMath::Lerp(MinPeriod, MaxPeriod, BlinkRandom.FRand());
		const float OnRatio = FMath::Lerp(MinOn, MaxOn, BlinkRandom.FRand());

		const float Data[6] = { Beacons.Color.R, Beacons.Color.G, Beacons.Color.B, Phase, Period, OnRatio };
		BeaconPieces->SetCustomData(i, MakeArrayView(Data, 6), false);
	}
	BeaconPieces->MarkRenderStateDirty();
}

// ======================================================================
// 地面と道路の光
// ======================================================================

void ACityBackdrop::RegenerateStreets()
{
	if (!StreetPieces)
	{
		return;
	}

	StreetPieces->ClearInstances();
	StreetPieces->SetStaticMesh(BuildingMesh);
	if (StreetMaterial)
	{
		StreetPieces->SetMaterial(0, StreetMaterial);
	}
	// 箱 1 つごとに、マテリアルへ 3 つの数字(色の赤・緑・青)を渡す
	StreetPieces->SetNumCustomDataFloats(3);

	if (!Streets.bEnabled || !BuildingMesh)
	{
		StreetPieces->MarkRenderStateDirty();
		return;
	}
	if (!StreetMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("CityBackdrop:Streets を使うには、Street Material に M_StreetLights を入れてください"));
	}

	// 乱数は別にする(道路の光の数字を変えても、ビルの並び方は変わらない)
	FRandomStream Random(Seed + 31337);

	// 箱 1 つぶん(位置・大きさ)と色
	struct FStreetPiece
	{
		FTransform Transform;
		FLinearColor Color;
	};
	TArray<FStreetPiece> Pieces;

	// 線の上の面がほかの物とちらつかないように、線は地面から少し浮かせる(m)
	const float GroundZ = Streets.GroundZ;
	const float LineHeight = 0.3f;

	// 地面の上に、Start から End までの細長い箱を置く(長さは m)
	auto AddStrip = [&](const FVector2D& Start, const FVector2D& End, float Width, const FLinearColor& Color)
	{
		const FVector2D Delta = End - Start;
		const float Length = Delta.Size();
		if (Length < 0.1f)
		{
			return;
		}
		const FVector2D Mid = (Start + End) * 0.5f;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
		FStreetPiece Piece;
		Piece.Transform = FTransform(FRotator(0.0f, Yaw, 0.0f),
			FVector(Mid.X * 100.0f, Mid.Y * 100.0f, (GroundZ + LineHeight * 0.5f) * 100.0f),
			FVector(Length, Width, LineHeight));
		Piece.Color = Color;
		Pieces.Add(Piece);
	};

	// 車のライトの列:Start から End まで、短い光の点(車)を、すき間をあけて並べる
	auto AddTraffic = [&](const FVector2D& Start, const FVector2D& End, float Width, float Scale, const FLinearColor& Color)
	{
		const FVector2D Delta = End - Start;
		const float Length = Delta.Size();
		if (Length < 1.0f)
		{
			return;
		}
		const FVector2D Dir = Delta / Length;
		// 混みぐあいから、車と車のすき間の長さを決める(混んでいるほど、すき間が短い)
		const float GapFactor = 1.0f / FMath::Clamp(Streets.TrafficDensity, 0.05f, 0.95f) - 1.0f;
		float Pos = Random.FRandRange(0.0f, 20.0f * Scale);
		while (Pos < Length)
		{
			const float CarLength = Random.FRandRange(FMath::Min(Streets.CarLengthRange.X, Streets.CarLengthRange.Y),
				FMath::Max(Streets.CarLengthRange.X, Streets.CarLengthRange.Y)) * Scale;
			const float CarEnd = FMath::Min(Pos + CarLength, Length);
			// 車ごとに、明るさを少しだけ変える
			AddStrip(Start + Dir * Pos, Start + Dir * CarEnd, Width, Color * Random.FRandRange(0.6f, 1.0f));
			Pos = CarEnd + CarLength * GapFactor * Random.FRandRange(0.3f, 1.7f);
		}
	};

	// 道路 1 本(Start から End まで)を飾る:まん中にネオンの線、両側に車のライトの流れ
	auto DecorateRoad = [&](const FVector2D& Start, const FVector2D& End, float Width, float Scale)
	{
		const FVector2D Delta = End - Start;
		const float Length = Delta.Size();
		if (Length < 1.0f)
		{
			return;
		}
		const FVector2D Side(-Delta.Y / Length, Delta.X / Length);   // 道路の横の向き

		if (Streets.NeonColors.Num() > 0 && Random.FRand() < Streets.NeonLineChance)
		{
			const FLinearColor& Neon = Streets.NeonColors[Random.RandRange(0, Streets.NeonColors.Num() - 1)];
			AddStrip(Start, End, Width * 0.5f, Neon * Random.FRandRange(0.5f, 1.0f));
		}
		if (Random.FRand() < Streets.TrafficChance)
		{
			// 片側はこちらへ来る車(白)、反対側は向こうへ行く車(赤)
			const FVector2D Offset = Side * (Width * 2.0f);
			AddTraffic(Start + Offset, End + Offset, Width * 0.7f, Scale, Streets.HeadlightColor);
			AddTraffic(End - Offset, Start - Offset, Width * 0.7f, Scale, Streets.TaillightColor);
		}
	};

	// --- 1. 地面の板(1 枚の大きな箱) ---
	float GroundRadius = Streets.GroundRadius;
	if (GroundRadius <= 0.0f)
	{
		GroundRadius = FMath::Max(Streets.MaxDistance, 2000.0f);
		for (const FCityFillZone& Zone : FillZones)
		{
			if (Zone.bEnabled)
			{
				GroundRadius = FMath::Max(GroundRadius, Zone.DistanceRange.Y);
			}
		}
	}
	{
		FStreetPiece Ground;
		const float Thickness = 1.0f;
		Ground.Transform = FTransform(FRotator::ZeroRotator,
			FVector(0.0f, 0.0f, (GroundZ - Thickness * 0.5f) * 100.0f),
			FVector(GroundRadius * 2.0f, GroundRadius * 2.0f, Thickness));
		Ground.Color = Streets.GroundColor;
		Pieces.Add(Ground);
	}

	// --- 2. 敷き詰めゾーンの区画の境目(= ビルのすき間)に、道路の光を引く ---
	// ビルは区画の中にしか建たないので、区画の境目の線は、必ずビルとビルのすき間を通る
	for (const FCityFillZone& Zone : FillZones)
	{
		if (!Zone.bEnabled)
		{
			continue;
		}
		const float Lot = FMath::Max(Zone.LotSize, 5.0f);
		const float MinDist = FMath::Max(Zone.DistanceRange.X, 0.0f);
		const float MaxDist = FMath::Min(FMath::Max(Zone.DistanceRange.Y, MinDist + 1.0f), Streets.MaxDistance);
		if (MinDist >= MaxDist)
		{
			continue;   // このゾーンは、道路の光を引く範囲より遠い
		}

		// 区画が大きい(遠い)ゾーンほど、線を太く・車を長くする(遠くても見えるように)
		const float Scale = FMath::Max(Lot / 45.0f, 1.0f);
		const float Width = FMath::Max(Streets.LineWidth, Lot * 0.015f);

		const float GridYawRad = FMath::DegreesToRadians(Zone.GridYaw);
		const FVector2D AxisX(FMath::Cos(GridYawRad), FMath::Sin(GridYawRad));
		const FVector2D AxisY(-AxisX.Y, AxisX.X);

		// マス目の上の点(X, Y)を、上から見た位置にする
		auto ToWorld = [&](float X, float Y) { return AxisX * X + AxisY * Y; };

		const int32 HalfCells = FMath::CeilToInt(Zone.DistanceRange.Y / Lot);
		for (int32 K = -HalfCells; K <= HalfCells; ++K)
		{
			const float C = K * Lot;   // 境目の線の位置
			if (FMath::Abs(C) >= MaxDist)
			{
				continue;
			}
			// 線のうち、輪(MinDist 〜 MaxDist)の中に入る部分だけを使う
			const float Outer = FMath::Sqrt(MaxDist * MaxDist - C * C);
			TArray<FVector2D, TInlineAllocator<2>> Ranges;
			if (FMath::Abs(C) >= MinDist)
			{
				Ranges.Add(FVector2D(-Outer, Outer));
			}
			else
			{
				const float Inner = FMath::Sqrt(MinDist * MinDist - C * C);
				Ranges.Add(FVector2D(-Outer, -Inner));
				Ranges.Add(FVector2D(Inner, Outer));
			}

			for (const FVector2D& Range : Ranges)
			{
				// たての線(X = C)と、よこの線(Y = C)
				DecorateRoad(ToWorld(C, Range.X), ToWorld(C, Range.Y), Width, Scale);
				DecorateRoad(ToWorld(Range.X, C), ToWorld(Range.Y, C), Width, Scale);
			}
		}
	}

	// --- 3. 戦う場所の下の低いビルのすき間にも、道路の光を引く ---
	if (UnderPlayArea.bEnabled)
	{
		const float Lot = FMath::Max(UnderPlayArea.LotSize, 5.0f);
		const int32 CellsX = FMath::CeilToInt(PlayAreaHalfSize.X / Lot);
		const int32 CellsY = FMath::CeilToInt(PlayAreaHalfSize.Y / Lot);
		const float EdgeX = CellsX * Lot;
		const float EdgeY = CellsY * Lot;
		for (int32 K = -CellsX; K <= CellsX; ++K)
		{
			DecorateRoad(FVector2D(K * Lot, -EdgeY), FVector2D(K * Lot, EdgeY), Streets.LineWidth, 1.0f);
		}
		for (int32 K = -CellsY; K <= CellsY; ++K)
		{
			DecorateRoad(FVector2D(-EdgeX, K * Lot), FVector2D(EdgeX, K * Lot), Streets.LineWidth, 1.0f);
		}
	}

	// --- 4. まとめて追加して、箱ごとの色を入れる ---
	TArray<FTransform> Transforms;
	Transforms.Reserve(Pieces.Num());
	for (const FStreetPiece& Piece : Pieces)
	{
		Transforms.Add(Piece.Transform);
	}
	StreetPieces->AddInstances(Transforms, false, false);

	for (int32 i = 0; i < Pieces.Num(); ++i)
	{
		const float Data[3] = { Pieces[i].Color.R, Pieces[i].Color.G, Pieces[i].Color.B };
		StreetPieces->SetCustomData(i, MakeArrayView(Data, 3), false);
	}
	StreetPieces->MarkRenderStateDirty();

	UE_LOG(LogTemp, Log, TEXT("CityBackdrop:地面と道路の光を %d 個作りました"), Pieces.Num());
}
