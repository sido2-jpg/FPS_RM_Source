// CityBackdrop.h
// 戦う場所のまわりに、高さも太さもバラバラの「背景のビル群」を自動で並べる Actor。
// マップ(L_Map2 など)に 1 つ置くだけで、千本以上のビルが並ぶ。行けない場所の「景色」用。
//
//   - シンボルの「ツインタワー」(別格の大きさ。2 本のあいだに空中の渡り廊下)
//   - ビルの種類(段)ごとに「何本・高さ・太さ・まん中からの距離・段々の数・てっぺんの塔」を決められる
//     初期設定:2500m 級 / 1000m 級 / 500m 級 10 本 / 400m 級 20 本 / 300m 級 たくさん / 低いビル たくさん
//   - 高いビルは、上に行くほど細くなる「段々」の形と、てっぺんの細い塔(赤い航空灯つき)
//   - ビルごとに「見た目の種類(スタイル)」をランダムに付ける(マテリアル M_CityWindows が色や模様を変える)
//       0 = あたたかい色の窓 / 1 = 青白い窓 / 2 = 横のネオンの帯 / 3 = 縦のネオンのライン
//       4 = シンボルタワー用 / 5 = 赤い航空灯
//   - 並び方を変えたいときは Seed(シード)の数字を変える
//   - 戦う場所(Play Area Half Size の四角)の中には建てない
//   - 同じ箱を「まとめて 1 回で描く」しくみ(インスタンス)なので、何千本あっても重くなりにくい
//   - 当たり判定はなし(行けない場所の見た目だけ)。ネットには送らない(マップに置いてあるので、全員の PC にある)
//
// L_Map3 用に使うもの:
//   - 敷き詰めゾーン(Fill Zones):まん中からの距離の範囲をマス目(区画)に分けて、全部の区画にビルを建てる。
//     遠くなるほど高くできるので、まわりをビルの壁でぐるっと囲む「クレーター」の形が作れる
//   - 変な形のタワー(Odd Towers):ねじれ / まゆ / らせん / ずらし積み / 門
//   - メガストラクチャー(Mega Structure):桁違いの 1 棟
//   - 詳細パネルの「Apply Mega City Preset」ボタンで、L_Map3 用の数字をまとめて入れられる
//
// 使うときだけ出るもの:
//   - 地面と道路の光(Streets):地面の板と、敷き詰めゾーンの区画の境目(= ビルのすき間)に、
//     ネオンの線と車のライトの流れを引く。マテリアルは M_StreetLights(色は箱ごとにカスタムデータで渡す)
//   - 戦う場所の下の低いビル(Under Play Area):ステージのすき間から見下ろしたとき、下に街が見えるように
//   - 赤い航空灯の点滅(Beacon Material = M_AviationLights を入れたとき):ビルごとにバラバラのタイミングで点滅
//
// 使うときだけ出るもの:
//   - 巨大ビル(Giant Buildings):好きな位置(まん中からの X・Y)に、好きな大きさのビルを置ける。
//     足もとには、ほかのビルを建てない。L_Map4(NEO新宿:ハイウェイ)の道路のとなりの、高さ 15km の壁に使う
//   - ハイウェイの谷(Corridor):道路の左右に、道路と平行な巨大ビルの列。そのあいだのビル群の屋上には「屋上の街」(子ビルがたくさん)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityBackdrop.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** ビルの種類(段)1 つぶんの設定。長さは全部「メートル」 */
USTRUCT(BlueprintType)
struct FCityBuildingTier
{
	GENERATED_BODY()

	/** 説明用の名前(例:500m 級) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FString Label;

	/** 何本建てるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "5000"))
	int32 Count = 10;

	/** 高さ(m)のいちばん低い値と高い値。この間でランダム(てっぺんの塔はふくまない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D HeightRange = FVector2D(480.0, 530.0);

	/** 太さ(1 辺の長さ m)のいちばん細い値と太い値。たて・よこ別々にランダム */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D WidthRange = FVector2D(50.0, 80.0);

	/** まん中(この Actor の位置)からの距離(m)の、いちばん近い値と遠い値。この間に建てる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	FVector2D DistanceRange = FVector2D(300.0, 1500.0);

	/** 上に行くほど細くなる「段々」の数の最大(0 = ただの箱。ビルごとに 0 〜 この数でランダム) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MaxSetbacks = 1;

	/** てっぺんに細い塔(と赤い航空灯)を付ける確率(0 = 付けない 〜 1 = 全部に付ける) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpireChance = 0.0f;
};

/** シンボルのツインタワーの設定。長さは全部「メートル」 */
USTRUCT(BlueprintType)
struct FCityTwinTowers
{
	GENERATED_BODY()

	/** ツインタワーを建てるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = true;

	/** 高さ(m。てっぺんの塔はふくまない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	float Height = 4000.0f;

	/** 1 本の太さ(1 辺の長さ m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	float Width = 220.0f;

	/** 2 本のあいだのすき間(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	float Gap = 160.0f;

	/** まん中(この Actor の位置)からの距離(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float Distance = 1600.0f;

	/** どの向きに建てるか(度)。0 = この Actor の前(X の向き)、90 = 右、180 = うしろ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float DirectionYaw = 0.0f;

	/** 上に行くほど細くなる「段々」の数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "8"))
	int32 Setbacks = 4;

	/** てっぺんの塔の高さ(m。0 なら付けない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float SpireHeight = 500.0f;

	/** 2 本をつなぐ空中の渡り廊下を付けるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bSkyBridge = true;

	/** 渡り廊下の高さ(タワーの高さの何割の所か。0.6 = 6 割の高さ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float SkyBridgeHeightRatio = 0.55f;
};

/**
 * 敷き詰めゾーン 1 つぶんの設定。長さは全部「メートル」。
 * まん中からの距離が Distance Range の中を、Lot Size の区画(マス目)に分けて、全部の区画にビルを建てる。
 * 高さは、内側のふち(Height Near)から外側のふち(Height Far)へ、だんだん変わる
 */
USTRUCT(BlueprintType)
struct FCityFillZone
{
	GENERATED_BODY()

	/** 説明用の名前(例:足もと) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FString Label;

	/** このゾーンを使うか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = true;

	/** まん中からの距離(m)の、内側と外側。この輪の中に敷き詰める */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	FVector2D DistanceRange = FVector2D(100.0, 1000.0);

	/** 区画 1 つの大きさ(1 辺 m)。ビルはこの中に 1 本建つ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "5.0"))
	float LotSize = 60.0f;

	/** 区画の何割をビルにするか(いちばん小さい値と大きい値)。残りがビルのすき間(路地)になる。1.0 ですき間なし */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	FVector2D FillRatio = FVector2D(0.6, 0.9);

	/** 内側のふちでの高さ(m)の、いちばん低い値と高い値 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D HeightNear = FVector2D(50.0, 200.0);

	/** 外側のふちでの高さ(m)の、いちばん低い値と高い値(あいだは、距離に合わせてなめらかに変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D HeightFar = FVector2D(200.0, 600.0);

	/** たまに混ぜる「飛び出た高いビル」の確率(0 〜 1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TallChance = 0.05f;

	/** 飛び出た高いビルは、ふつうの何倍の高さか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	float TallMultiplier = 1.8f;

	/** 区画を空き地にする確率(0 = 全部に建てる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EmptyChance = 0.0f;

	/** 上に行くほど細くなる「段々」の数の最大 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MaxSetbacks = 1;

	/** てっぺんに細い塔(と赤い航空灯)を付ける確率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpireChance = 0.0f;

	/**
	 * マス目の向き(度)。ゾーンごとに少し変えると、路地が一直線につながらず、すき間から空が見えにくくなる。
	 * ビルもこの向きに回る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float GridYaw = 0.0f;
};

/** 変な形のタワーの形 */
UENUM(BlueprintType)
enum class ECityOddShape : uint8
{
	Twisted		UMETA(DisplayName = "ねじれ"),		// 薄い板を、少しずつ回しながら積む
	Cocoon		UMETA(DisplayName = "まゆ"),		// まん中がふくらんだ、たまご形(板を交互に 45 度回して、網目のように)
	Spiral		UMETA(DisplayName = "らせん"),		// 細い柱のまわりを、箱がらせん階段のように回りながら上る
	OffsetStack	UMETA(DisplayName = "ずらし積み"),	// 大きな箱を、ずらしながら積み上げる
	Gate		UMETA(DisplayName = "門")			// 2 本の脚と上の箱で、まん中に大きな穴があいた形
};

/** 変な形のタワー 1 本ぶんの設定。長さは全部「メートル」 */
USTRUCT(BlueprintType)
struct FCityOddTower
{
	GENERATED_BODY()

	/** 形 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	ECityOddShape Shape = ECityOddShape::Twisted;

	/** まん中からの距離(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float Distance = 1200.0f;

	/** どの向きに建てるか(度)。0 = この Actor の前(X の向き) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float DirectionYaw = 45.0f;

	/** 高さ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	float Height = 2000.0f;

	/** 太さ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "5.0"))
	float Width = 160.0f;

	/** 見た目の種類(0 = あたたかい窓 / 1 = 青白い窓 / 2 = 横のネオン / 3 = 縦のネオン / 4 = シンボル) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "4"))
	int32 Style = 1;
};

/** 桁違いの 1 棟(メガストラクチャー)の設定。長さは全部「メートル」 */
USTRUCT(BlueprintType)
struct FCityMegaStructure
{
	GENERATED_BODY()

	/** 建てるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = false;

	/** まん中からの距離(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float Distance = 18000.0f;

	/** どの向きに建てるか(度)。0 = この Actor の前(X の向き) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float DirectionYaw = 180.0f;

	/** 太さ(1 辺 m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	float Width = 4500.0f;

	/** 高さ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	float Height = 70000.0f;

	/** 上に行くほど細くなる「段々」の数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "8"))
	int32 Setbacks = 3;

	/** 外にはみ出した、光る「輪(帯)」の数(全部の段の合計) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "200"))
	int32 BandCount = 24;

	/** 足もとの四すみに、支えのタワーを建てるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bCornerTowers = true;
};

/**
 * 巨大ビル 1 棟ぶんの設定(L_Map4 = NEO新宿:ハイウェイで、道路のとなりに置く用)。長さは全部「メートル」。
 * メガストラクチャーとちがい、「まん中からの位置(X・Y)」で好きな場所に置ける。
 * 足もとの四角(上から見た形)には、ほかのビル(敷き詰めゾーンなど)を建てない
 */
USTRUCT(BlueprintType)
struct FCityGiantBuilding
{
	GENERATED_BODY()

	/** 説明用の名前(例:道路の右の壁) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FString Label;

	/** このビルを建てるか(OFF にすると、消える。数字は残る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = true;

	/**
	 * ビルのまん中の位置(m)。街のまん中(この Actor の位置)から見た X・Y。
	 * 道路(Highway_Root)が街のまん中にあり、向きが X なら、Y を変えると道路の左右に動く
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FVector2D Location = FVector2D(0.0, 1065.0);

	/** 上から見た大きさ(m)。X = よこ(向きが 0 度なら、道路にそった長さ)、Y = 奥行き */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	FVector2D Size = FVector2D(4000.0, 2000.0);

	/** 高さ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	float Height = 15000.0f;

	/** 上から見た向き(度)。0 = X の向きに長い */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float Yaw = 0.0f;

	/** 上に行くほど細くなる「段々」の数(0 = ただの大きな箱) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "8"))
	int32 Setbacks = 2;

	/** てっぺんの塔の高さ(m。0 なら付けない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float SpireHeight = 0.0f;

	/** 見た目の種類(0 = あたたかい窓 / 1 = 青白い窓 / 2 = 横のネオン / 3 = 縦のネオン / 4 = シンボル) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "4"))
	int32 Style = 1;
};

/**
 * 屋上の街(親のビルの屋上に、子ビルをたくさん建てる)の設定。長さは全部「メートル」。
 *   - 屋上のまん中を、細かいマス目に分けて、マス目ごとに子ビルを 1 本建てる。アンテナのあるマス目はあける
 *   - 屋上のふちにそって、子ビルより低いビルを並べる(「台地の上の街」の形がわかるように)
 */
USTRUCT(BlueprintType)
struct FCityRooftopChildren
{
	GENERATED_BODY()

	/** 親のビル 1 本に、屋上の街を作る確率(0 = 作らない 〜 1 = 全部に作る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Chance = 1.0f;

	/**
	 * 屋上の街を作る、道路にそった範囲(m。X のいちばん小さい値と大きい値)。
	 * 重いときは、道路から見える所だけにして軽くできる(この外の親ビルは、屋上に何もない)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FVector2D XRange = FVector2D(-100000.0, 100000.0);

	/** 子ビルの高さ(m)のいちばん低い値と高い値(平均 500m 級) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D HeightRange = FVector2D(450.0, 500.0);

	/** マス目 1 つの大きさ(1 辺 m)。子ビルはマス目に 1 本ずつ建つ(小さくすると本数がふえて重くなる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "10.0"))
	float CellSize = 170.0f;

	/** 子ビルの太さが、マス目の何割か(いちばん小さい値と大きい値) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	FVector2D CellFillRatio = FVector2D(0.4, 0.8);

	/** 屋上のふちにそって、低いビルを並べるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Edge")
	bool bEdgeBuildings = true;

	/** ふちのビルの高さ(m)の範囲(子ビルより低くする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Edge", meta = (ClampMin = "1.0"))
	FVector2D EdgeHeightRange = FVector2D(100.0, 250.0);

	/** ふちのビル 1 本の、ふちにそった長さ(m)の範囲 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Edge", meta = (ClampMin = "10.0"))
	FVector2D EdgeLengthRange = FVector2D(60.0, 180.0);

	/** ふちのビルの奥行き(m)の範囲。屋上の内側へ、この長さだけ入る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Edge", meta = (ClampMin = "5.0"))
	FVector2D EdgeDepthRange = FVector2D(30.0, 60.0);

	/** となりのふちのビルとのすき間(m)の範囲 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Edge", meta = (ClampMin = "0.0"))
	FVector2D EdgeGapRange = FVector2D(5.0, 30.0);

	/** 上に行くほど細くなる「段々」の数の最大 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MaxSetbacks = 1;

	/** 子ビルのてっぺんに、細い塔(と赤い航空灯)を付ける確率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpireChance = 0.25f;
};

/**
 * ハイウェイの谷(L_Map4 = NEO新宿:ハイウェイ用)。長さは全部「メートル」。
 * 道路は、この Actor の位置を通って X の向きにのびている、と考える。
 *   - 外側の列:道路の左右(±Y)に、道路と平行に「荒く整列」した巨大ビルの列
 *   - あいだのビル群:道路と外側の列のあいだ。屋上に「屋上の街」(子ビルがたくさん)を作る
 * 詳細パネルの「Apply Highway Corridor Preset」ボタンで、L_Map4 用の数字をまとめて入れられる
 */
USTRUCT(BlueprintType)
struct FCityCorridor
{
	GENERATED_BODY()

	/** ハイウェイの谷を作るか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = false;

	/**
	 * 道路にそった範囲(m。X の いちばん小さい値と大きい値)。この中にビルを建てる。前後の壁は、このはしの外側に建つ。
	 * -X のはしは、メガストラクチャー(18km 先・はば 4.5km)より手前。タワーは -X の壁の中に立っている
	 * (タワーと重なるビルは、自動でよける)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows")
	FVector2D XRange = FVector2D(-10000.0, 10000.0);

	/** 前後の壁:道路の前とうしろ(X のはし)にも、左右と同じ階段の列を建てて、四方を囲む */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows")
	bool bEndWalls = true;

	// ---------- 外側の列 ----------

	/** 道路のまん中から、いちばん手前の列の「手前の面」までの距離(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.0"))
	float RowDistance = 1750.0f;

	/**
	 * 階段の段の数(片側)。外側の列の手前に、低い列をこの数だけ並べる。
	 * 手前の段ほど低く、奥へ行くほど「今の大きさの列」(Row Height Range)に近づく。0 なら階段なし
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0", ClampMax = "16"))
	int32 StepCount = 12;

	/** 階段の、いちばん手前の段の高さ(m)の、いちばん低い値と高い値。2 段目からは、かけ算で少しずつ高くなる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "1.0"))
	FVector2D StepHeightRange = FVector2D(6500.0, 8500.0);

	/** 今の大きさの列の数(片側。階段の奥に並べる)。2 にすると、手前の列のすき間から、うしろの列が見える(空が見えにくい) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0", ClampMax = "5"))
	int32 RowCount = 2;

	/** 列と列の間かく(m。手前の面どうしの距離。階段の段もふくむ)。奥行き + ずれより せまくすると、重なったビルが消えて穴があく */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "10.0"))
	float RowSpacing = 1300.0f;

	/** 今の大きさの列(階段の奥の、いちばん手前の列)の高さ(m)の、いちばん低い値と高い値 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "1.0"))
	FVector2D RowHeightRange = FVector2D(15000.0, 35000.0);

	/** うしろの列は、1 列うしろになるごとに、何倍の高さにするか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.1"))
	float BackRowHeightMultiplier = 1.3f;

	/** ビル 1 本の、道路にそった長さ(m)の範囲 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "10.0"))
	FVector2D RowWidthRange = FVector2D(400.0, 900.0);

	/** ビル 1 本の奥行き(m)の範囲 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "10.0"))
	FVector2D RowDepthRange = FVector2D(400.0, 900.0);

	/** 同じ列の、となりのビルとのすき間(m)の範囲 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.0"))
	FVector2D RowGapRange = FVector2D(40.0, 250.0);

	/** 「荒く整列」のずれ:ビルごとに、列から外側へ最大で何 m ずらすか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.0"))
	float RowJitter = 250.0f;

	/** 「荒く整列」の向きのずれ:ビルごとに、最大で何度まで回すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float RowYawJitter = 4.0f;

	/** 外側の列のビルの、段々の数の最大 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0", ClampMax = "6"))
	int32 RowMaxSetbacks = 3;

	/** 外側の列のビルに、てっぺんの塔(アンテナ)を付ける確率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Outer Rows", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RowSpireChance = 0.3f;

	// ---------- あいだのビル群 ----------

	/** 道路のまん中から、あいだのビル群が始まる距離(m)。ここから外側の列の手前まで建てる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "0.0"))
	float InnerStart = 300.0f;

	/** 区画 1 つの大きさ(1 辺 m)。親ビルはこの中に 1 本建つ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "20.0"))
	float InnerLotSize = 1200.0f;

	/** 区画の何割をビルにするか(いちばん小さい値と大きい値) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	FVector2D InnerFillRatio = FVector2D(0.8, 0.95);

	/** 親のビルの高さ(m)の範囲(子ビルはふくまない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "1.0"))
	FVector2D InnerHeightRange = FVector2D(5200.0, 6000.0);

	/** 区画を空き地にする確率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InnerEmptyChance = 0.08f;

	/** 親のビルの、段々の数の最大(少ないほど屋上が広い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "0", ClampMax = "6"))
	int32 InnerMaxSetbacks = 0;

	/** 親のビルに、てっぺんの塔(アンテナ)を付ける確率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InnerSpireChance = 0.3f;

	/** 屋上の街(親のビルの屋上に建てる、たくさんの子ビル) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Inner")
	FCityRooftopChildren Children;
};

/**
 * 地面と道路の光の設定(L_Map3 で、屋上から見下ろしたときに真っ黒な地面が見えないように)。
 * 長さは全部「メートル」。色は「明るさもふくんだ色」(1 より大きいと強く光る)
 */
USTRUCT(BlueprintType)
struct FCityStreets
{
	GENERATED_BODY()

	/** 地面と道路の光を作るか(Street Material を入れておくこと) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = false;

	/** 地面の上の面の高さ(m。この Actor から見た高さ。ほかの床とちらつくときは、少し下げる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	float GroundZ = -0.3f;

	/** 地面の広さ(まん中からの半径 m)。0 なら、いちばん遠い敷き詰めゾーンまで自動でおおう */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float GroundRadius = 0.0f;

	/** 地面の色(真っ黒より、ほんの少しだけ明るい色にすると「地面がある」と分かる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FLinearColor GroundColor = FLinearColor(0.012f, 0.014f, 0.024f);

	/** 道路の光を引く範囲(まん中からの距離 m)。遠くは高いビルの壁で見えないので、ここまでで十分 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "50.0"))
	float MaxDistance = 2200.0f;

	/** 光の線の太さ(m)。区画が大きい(遠い)ゾーンでは、自動で太くなる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.05"))
	float LineWidth = 0.8f;

	/** 道路のまん中にネオンの線を引く確率(0 〜 1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NeonLineChance = 0.5f;

	/** ネオンの線の色(この中からランダムに選ぶ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	TArray<FLinearColor> NeonColors;

	/** 車のライトの流れ(白い列と赤い列)がある道路の確率(0 〜 1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TrafficChance = 0.45f;

	/** 車の混みぐあい(道路のうち、車のライトでうまっている割合。0.1 = すいている 〜 0.8 = 渋滞) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float TrafficDensity = 0.3f;

	/**
	 * 車 1 台ぶんのライトの長さ(m)の、いちばん短い値と長い値。この間でランダム。
	 * 区画が大きい(遠い)ゾーンでは、自動で長くなる。本物の車は 4〜5m くらい
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.2"))
	FVector2D CarLengthRange = FVector2D(3.0, 9.0);

	/** 前から来る車のライト(ヘッドライト)の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FLinearColor HeadlightColor = FLinearColor(3.0f, 2.7f, 2.2f);

	/** 向こうへ行く車のライト(テールライト)の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FLinearColor TaillightColor = FLinearColor(3.0f, 0.08f, 0.04f);
};

/**
 * 戦う場所(Play Area Half Size の四角)の下の地面に、低いビルを建てる設定。
 * 戦う場所のビル(ステージ)のすき間から見下ろしたとき、下に街が見えるようにする。長さは全部「メートル」
 */
USTRUCT(BlueprintType)
struct FCityUnderPlayArea
{
	GENERATED_BODY()

	/** 戦う場所の下に低いビルを建てるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bEnabled = false;

	/** 区画 1 つの大きさ(1 辺 m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "5.0"))
	float LotSize = 18.0f;

	/** 区画の何割をビルにするか(いちばん小さい値と大きい値) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	FVector2D FillRatio = FVector2D(0.55, 0.85);

	/** 高さ(m)のいちばん低い値と高い値。屋上(150m)より十分低くする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "1.0"))
	FVector2D HeightRange = FVector2D(15.0, 90.0);

	/** 区画を空き地にする確率(空き地からは地面と道路の光が見える) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EmptyChance = 0.2f;
};

/**
 * ビルのてっぺんの赤い航空灯の「点滅」の設定。
 * Beacon Material(M_AviationLights)を入れたときだけ点滅する(入れていなければ、光りっぱなし)。
 * 点滅のタイミング(何秒ごとか・いつ光るか)はビルごとにランダムなので、全部のビルがバラバラに光る。
 * 同じビルに付いている航空灯は、本物と同じように同時に光る
 */
USTRUCT(BlueprintType)
struct FCityBeacons
{
	GENERATED_BODY()

	/** 航空灯の色(明るさもふくむ。1 より大きいほど強く光る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FLinearColor Color = FLinearColor(20.0f, 0.4f, 0.15f);

	/**
	 * 1 回の点滅にかかる時間(秒)の、いちばん短い値と長い値。ビルごとにこの間でランダム。
	 * 本物の赤い航空障害灯は 1 分に 20〜60 回(= 1〜3 秒に 1 回)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.2", ClampMax = "10.0"))
	FVector2D PeriodRange = FVector2D(1.5, 3.0);

	/** 1 回の点滅のうち、光っている時間の割合(0.5 = 半分の時間だけ光る)。ビルごとにこの間でランダム */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	FVector2D OnRatioRange = FVector2D(0.35, 0.5);
};

UCLASS()
class FPS_RM_API ACityBackdrop : public AActor
{
	GENERATED_BODY()

public:
	ACityBackdrop();

	/** シンボルのツインタワー(いちばん先に建てる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FCityTwinTowers TwinTowers;

	/** 桁違いの 1 棟(ツインタワーの次に建てる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FCityMegaStructure MegaStructure;

	/** 変な形のタワー(メガストラクチャーの次に建てる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	TArray<FCityOddTower> OddTowers;

	/**
	 * 巨大ビル(変な形のタワーの次に建てる)。
	 * 好きな位置に、好きな大きさで置ける。足もとには、ほかのビルを建てない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	TArray<FCityGiantBuilding> GiantBuildings;

	/** ハイウェイの谷(巨大ビルの次に建てる。L_Map4 用) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FCityCorridor Corridor;

	/** ビルの種類(段)。上から順に建てるので、大きいビルを上に書くと、よい場所を取りやすい */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	TArray<FCityBuildingTier> Tiers;

	/**
	 * 敷き詰めゾーン(いちばん最後に建てる)。ここまでに建てたビルと、戦う場所の中には建てない。
	 * ゾーンどうしは、距離の範囲が重ならないようにする
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	TArray<FCityFillZone> FillZones;

	/** 地面と道路の光(ビルのすき間の地面に、ネオンの線と車のライトの流れ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FCityStreets Streets;

	/** 戦う場所の下の低いビル */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	FCityUnderPlayArea UnderPlayArea;

	/** 並び方を決める数字。変えると、別の並び方になる(同じ数字なら、いつも同じ並び方) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	int32 Seed = 1;

	/** ここには建てない四角(戦う場所)の半分の大きさ(m)。40 なら、まん中から ±40m(80m 四方) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	FVector2D PlayAreaHalfSize = FVector2D(40.0, 40.0);

	/** ビルとビルのすき間(m)。0 にすると、くっついて建つこともある */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City", meta = (ClampMin = "0.0"))
	float Spacing = 4.0f;

	/** ビルの形(初期設定はエンジンの 1m の立方体。まん中が基準の点) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	TObjectPtr<UStaticMesh> BuildingMesh;

	/** ビルのマテリアル(光る窓のマテリアル M_CityWindows を入れる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	TObjectPtr<UMaterialInterface> BuildingMaterial;

	/**
	 * 地面と道路の光のマテリアル(M_StreetLights を入れる)。
	 * 箱ごとの色を、インスタンスのカスタムデータ [0][1][2](赤・緑・青)でマテリアルに渡す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	TObjectPtr<UMaterialInterface> StreetMaterial;

	/**
	 * 赤い航空灯を点滅させるマテリアル(M_AviationLights を入れる)。
	 * 入れると、航空灯だけ別の部品(BeaconPieces)に分けて、ビルごとにバラバラのタイミングで点滅させる。
	 * 空のままなら、 M_CityWindows で光りっぱなし。
	 * 箱ごとに [0][1][2] = 色(赤・緑・青)、[3] = タイミングのずれ(0〜1)、[4] = 1 回の点滅の秒数、[5] = 光っている割合
	 * をインスタンスのカスタムデータでマテリアルに渡す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	TObjectPtr<UMaterialInterface> BeaconMaterial;

	/** 航空灯の点滅の設定(色・何秒ごとか・光っている割合) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	FCityBeacons Beacons;

	/**
	 * true なら、数字を変えるたびにビルを全部建て直す。
	 * ビルが多くてエディタが重いときは false にして、数字を全部変えてから Regenerate ボタンを押す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City")
	bool bAutoRegenerate = true;

	/** ビルの影を出すか(夜は月の光が弱いので、出さなくてもほとんど変わらない。出さないほうが軽い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "City|Look")
	bool bCastShadows = false;

	/** ビルを全部建て直す(詳細パネルのボタンからも押せる) */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "City")
	void Regenerate();

	/**
	 * L_Map3(ビルの上で戦うマップ)用の数字を、まとめて入れる(詳細パネルのボタンから押す)。
	 * 遠くほど高いビルでぐるっと囲むクレーターの形(敷き詰めゾーン 5 つ、半径 16km まで)
	 * + 大きなツインタワー + 変な形のタワー 5 本 + メガストラクチャー。
	 * 今の Tiers は消える(敷き詰めゾーンにまかせる)ので、押す前の数字が必要なら Ctrl + Z でもどせる
	 */
	UFUNCTION(CallInEditor, Category = "City")
	void ApplyMegaCityPreset();

	/**
	 * L_Map4(NEO新宿:ハイウェイ)用の数字を、まとめて入れる(詳細パネルのボタンから押す)。
	 * ハイウェイの谷を ON にして、四方のビル(敷き詰めゾーン・ツインタワー・巨大ビル)を OFF にする(数字は残す)。
	 * 変な形のタワーは消える。メガストラクチャーは -X の奥(18km 先)に建てる。
	 * 押す前の数字にもどしたいときは Ctrl + Z
	 */
	UFUNCTION(CallInEditor, Category = "City")
	void ApplyHighwayCorridorPreset();

	/** 今ある箱の数(段々や塔もふくむ) */
	UFUNCTION(BlueprintPure, Category = "City")
	int32 GetBuildingCount() const;

protected:
	/** エディタで置いたり、数字を変えたりしたときに呼ばれる → ビルを建て直す */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** ビルを並べる箱(同じ形をまとめて描く) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "City")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Buildings;

	/** 地面と道路の光を並べる箱(ビルとはマテリアルが別なので、別の部品にする) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "City")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> StreetPieces;

	/** 点滅する赤い航空灯を並べる箱(Beacon Material を入れたときだけ使う) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "City")
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> BeaconPieces;

private:
	/** 地面と道路の光を、全部作り直す(Regenerate から呼ぶ) */
	void RegenerateStreets();

	/** 箱 1 つぶん(位置・大きさ)と、マテリアルに渡す数字(スタイル・ランダム) */
	struct FPiece
	{
		FTransform Transform;
		float Style = 0.0f;
		float Random = 0.0f;
	};

	/** 点滅する赤い航空灯を、全部作り直す(Regenerate から呼ぶ。BeaconList が空なら全部消すだけ) */
	void RegenerateBeacons(const TArray<FPiece>& BeaconList);

	/**
	 * ビルのてっぺん(いちばん上の段の屋上)の情報(子ビルを建てるのに使う)。長さは m
	 */
	struct FTowerTop
	{
		float SizeX = 0.0f;
		float SizeY = 0.0f;
		float TopZ = 0.0f;
		float AntennaHalf = 0.0f;
	};

	/**
	 * ビル 1 本を、箱の組み合わせにして Pieces に足す(長さは m)。
	 * 段々(Setbacks)の数だけ上に行くほど細くなり、SpireHeight > 0 ならてっぺんに塔と赤い航空灯を付ける。
	 * Yaw = ビルの向き(度)、StartZ = ビルの下の面の高さ(子ビルのときは、親の屋上の高さ)、
	 * OutTop = 空でなければ、てっぺんの情報をここに入れて返す
	 */
	static void AddTower(TArray<FPiece>& Pieces, const FVector2D& Center, float SizeX, float SizeY, float Height,
		int32 Setbacks, float SpireHeight, float Style, float RandomValue, FRandomStream& Random, float Yaw = 0.0f,
		float StartZ = 0.0f, FTowerTop* OutTop = nullptr);

	/** 箱 1 つ(下の面の高さ BaseZ から、高さ Height。長さは m。Yaw = 向き(度))を Pieces に足す */
	static void AddBox(TArray<FPiece>& Pieces, const FVector2D& Center, float SizeX, float SizeY, float BaseZ, float Height,
		float Style, float RandomValue, float Yaw = 0.0f);

	/** 変な形のタワー 1 本を Pieces に足す */
	static void AddOddTower(TArray<FPiece>& Pieces, const FCityOddTower& Tower, const FVector2D& Center, float Yaw,
		float RandomValue, FRandomStream& Random);

	/** メガストラクチャーを Pieces に足す */
	static void AddMegaStructure(TArray<FPiece>& Pieces, const FCityMegaStructure& Mega, const FVector2D& Center, float Yaw,
		float RandomValue);
};
