// MarsBackdrop.h
// L_Map1(オリンポス)の「行けない場所の景色」を自動で作る Actor。
// マップに 1 つ置くだけで、次のものができる。
//   - オリンポス山:遠く(90km)にある、なだらかで巨大な火山。頂上は平らで火口(カルデラ)がある
//       マテリアル M_MarsMountain は霧をかけない(L_Map1 の霧がこく、かけると山が空ととけて見えなくなるため)
//       ふもとは砂っぽく、急な所ほど岩っぽい色(頂点カラーの R にどれだけ岩か、を入れて、マテリアルが色を混ぜる)
//   - 空の惑星 2 つ:輪のあるガス惑星(Ringed Planet)と、輪のない惑星(Plain Planet)
//   - 巨大な衛星(Moon):灰色の岩とクレーター。地平線から半分だけ見える
//       自分で光るマテリアル(Unlit)。太陽の向きで昼と夜の側ができる
//       ※ Is Sky(霧がかからない設定)は使えない(ふつうの空が描かれなくなり、空がまっ黒 + 警告の文字になるため)
//   - 大地:戦う場所(丸)のまわりの「低いへり → 丸い谷 → 地平線まで続く砂漠」
//       そのまわりをドーナツの形で作る
//   - 戦う場所の地面:砂丘の高さを入れた丸い地面(当たり判定あり・ボットも歩ける)

//   - 丸い見えない壁:戦う場所のふちに、人だけを止める見えない壁(弾は通す)
//   - 数字を変えると、エディタでその場で形が変わる(OnConstruction で作り直す)
//   - 戦う場所の地面と見えない壁のほかは当たり判定なし・ナビメッシュ(ボットの歩ける所)に影響しない・ネットには送らない(マップに置いてあるので、全員の PC にある)
//   - 遠くの長さの数字は「km」、戦う場所のまわりの数字は「m」。方角は 0 度 = 東(+X)、90 度 = +Y、-90 度 = -Y
//
// 決闘の舞台(L_Duel)は東(+X)35km・高さ 1.5km にあるので、山を重ねない

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MarsBackdrop.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

/** 空の惑星 1 つぶんの設定 */
USTRUCT(BlueprintType)
struct FMarsPlanetSettings
{
	GENERATED_BODY()

	/** 見せるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	bool bVisible = true;

	/** 方角(度。0 = 東(+X)、90 = +Y、-90 = -Y、180 = 西) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float DirectionYawDegrees = -90.0f;

	/** 地平線からの高さ(度。0 = 地平線、90 = 真上) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "-10.0", ClampMax = "90.0"))
	float ElevationDegrees = 25.0f;

	/** 見た目の大きさ(直径が何度に見えるか。手をのばしたにぎりこぶし 1 つ ≒ 10 度) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0.5", ClampMax = "120.0"))
	float ApparentSizeDegrees = 20.0f;

	/** 距離(km。山より遠くにする。見た目の大きさは Apparent Size で決まるので、距離を変えても大きさは同じ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "50.0"))
	float DistanceKm = 600.0f;

	/** 惑星の軸のかたむき(度。しま模様と輪がかたむく) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float AxisTiltDegrees = 20.0f;

	/** 軸のまわりの向き(度。かたむきの向きが変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float SpinDegrees = 0.0f;

	/** しま模様の色 1・2・3 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	FLinearColor ColorA = FLinearColor(0.80f, 0.62f, 0.42f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	FLinearColor ColorB = FLinearColor(0.55f, 0.36f, 0.24f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	FLinearColor ColorC = FLinearColor(0.92f, 0.86f, 0.74f);

	/** しま模様の細かさ(大きいほど、しまの数が多い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "1.0"))
	float BandFrequency = 28.0f;

	/** しま模様のうずの強さ(0 = まっすぐなしま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0.0"))
	float Turbulence = 1.2f;

	/** 模様の種(数字を変えると、しまの並びが変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float Seed = 1.0f;

	/** 明るさ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0.0"))
	float Brightness = 1.0f;

	/** 夜の側の明るさ(0 = 真っ暗、1 = 昼と同じ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NightBrightness = 0.08f;

	/** 輪を付けるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Ring")
	bool bHasRing = false;

	/** 輪の内側と外側の半径(惑星の半径の何倍か) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Ring")
	FVector2D RingRadiusRange = FVector2D(1.35, 2.3);

	/** 輪の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Ring")
	FLinearColor RingColor = FLinearColor(0.85f, 0.75f, 0.60f);

	/** 輪のこさ(0 = 見えない、1 = こい) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Ring", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RingOpacity = 0.8f;

	/** クレーターの多さ(衛星のマテリアル M_MarsMoon だけが使う。大きいほど小さなクレーターがたくさん) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Moon", meta = (ClampMin = "0.5"))
	float CraterDensity = 4.0f;

	/** クレーターのでこぼこの強さ(衛星だけ。0 = つるつる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Moon", meta = (ClampMin = "0.0"))
	float CraterStrength = 0.6f;
};

UCLASS()
class FPS_RM_API AMarsBackdrop : public AActor
{
	GENERATED_BODY()

public:
	AMarsBackdrop();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** 山と惑星を全部作り直す(詳細パネルのボタンからも押せる。Python からも呼べる) */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Mars")
	void Rebuild();

	virtual void BeginPlay() override;

	// ===== 山 =====

	/** 山を見せるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain")
	bool bShowMountain = true;

	/** 山の方角(度。0 = 東(+X)、90 = +Y、-90 = -Y)。太陽(西)の反対の東よりにすると、山の正面に光が当たる。
	 *  東(0 度)の 35km には決闘の舞台があるので、山のすそがかぶらないようにする(-45 度・90km・半径 65km なら、舞台から 69km はなれる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain")
	float MountainYawDegrees = -45.0f;

	/** この Actor の位置から、山の頂上(まん中)までの距離(km)。すその半径より大きくする(戦う場所が山の中に入らないように)。
	 *  遠すぎるとかすみで見えなくなる(160km では見えない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "1.0"))
	float MountainDistanceKm = 90.0f;

	/** 山の高さ(km)。本物のオリンポス山は約 22km */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.1"))
	float MountainHeightKm = 22.0f;

	/** 山のすその半径(km。まん中から、すそのはしまで)。高さよりずっと大きくすると、なだらかな山(たて状火山)になる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.5"))
	float MountainRadiusKm = 65.0f;

	/** 山の坂の形。高さの割合 = (1 − 距離の割合²) の この数 乗。
	 *  1 = まるいドーム、大きいほど すそが長く広がる。1 より大きければ、すそは崖にならない(なめらかに地面につながる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "1.0", ClampMax = "6.0"))
	float ProfileExponent = 1.6f;

	/** 頂上の火口(カルデラ)の半径(すその半径の何倍か。0 = 火口なし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float CalderaRadiusRatio = 0.08f;

	/** 火口の深さ(山の高さの何倍か) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float CalderaDepthRatio = 0.06f;

	/** 尾根(ぎざぎざ)の強さ(0 = つるつるの山、1 = とてもぎざぎざ)。なだらかな火山なので弱め */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RidgeStrength = 0.12f;

	/** 尾根の数の多さ(大きいほど、細かい尾根がたくさん) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.1"))
	float RidgeScale = 6.0f;

	/** 尾根の並びの種(数字を変えると、山の形が変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain")
	int32 MountainSeed = 7;

	/** 山のマス目の数(1 辺。大きいほどなめらかだが重い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "16", ClampMax = "400"))
	int32 MountainResolution = 220;

	/** 岩の色になりはじめる坂の急さ(0 = 平ら 〜 1 = かべ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RockSlopeStart = 0.25f;

	/** 完全に岩の色になる坂の急さ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RockSlopeEnd = 0.55f;

	/** 山のマテリアル(M_MarsMountain。頂点カラーの R = どれだけ岩か) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Mountain")
	TObjectPtr<UMaterialInterface> MountainMaterial;

	// ===== 大地(戦う場所のまわりの谷と、地平線まで続く砂漠) =====
	// 戦う場所のまん中(この Actor の場所)から外へ:見えない壁 → 低いへり → 丸い谷 → 砂丘のある砂漠 → 平らな砂漠

	/** 大地を見せるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground")
	bool bShowGround = true;

	/** 戦う場所の半径(m)。ここに見えない壁があり、ここから外が作った大地になる。スタート地点(まん中から約 45m)より大きくする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "10.0"))
	float ArenaRadiusM = 50.0f;

	/** へり(戦う場所のふちの、少し盛り上がった所)のはば(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.5"))
	float RimWidthM = 3.0f;

	/** へりの高さ(m。戦う場所の地面より、どれだけ盛り上がるか) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0"))
	float RimHeightM = 0.0f;

	/** 谷のはば(m。へりの外側から、向こう岸まで) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "1.0"))
	float ValleyWidthM = 30.0f;

	/** 谷の深さ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0"))
	float ValleyDepthM = 40.0f;

	/** 谷の形(1 = なめらかな U の字、小さいほど かべが急で、底が平ら) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float ValleyShapeExponent = 0.6f;

	// ----- 砂漠:本物の砂漠のように、3 つの大きさの丘を重ねる -----
	//   1. 砂丘:風に向かってゆるく上り、てっぺん(とがった所)の向こうは急に落ちる。てっぺんの線はくねくね曲がって、ところどころ切れる
	//   2. 大きな砂丘(ドラー):砂丘の何倍も大きい、ゆったりした丘。少しちがう向きに並ぶ
	//   3. 遠くのうねり:地平線の線がまっすぐにならないように、とても大きくうねらせる
	//   遠くは大地のマス目があらいので、マス目より小さい丘は自動でだんだん消す(ギザギザにならないように)

	/** 砂丘(砂の丘)の高さ(m。0 = 砂丘なし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0"))
	float DuneHeightM = 14.0f;

	/** 砂丘と砂丘のあいだ(m。風の向きにそって測る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "10.0"))
	float DuneSpacingM = 320.0f;

	/** 風の向き(度。0 = 東(+X)へふく、90 = +Y へふく)。砂丘のてっぺんの線は、風と直角にならぶ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground")
	float DuneWindYawDegrees = 30.0f;

	/** 急な面(てっぺんの風下がわ)の長さの割合(0.05 〜 0.5。小さいほど急なかべになる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float DuneSlipFaceRatio = 0.15f;

	/** てっぺんの線が切れる強さ(0 = どこまでも続く長い線、1 = ばらばらの丘) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DuneCrestBreakup = 0.6f;

	/** 大きな砂丘の高さ(m。0 = なし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0"))
	float MegaDuneHeightM = 40.0f;

	/** 大きな砂丘どうしのあいだ(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "100.0"))
	float MegaDuneSpacingM = 2000.0f;

	/** 遠くのうねりの高さ(m。0 = なし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.0"))
	float RollingHeightM = 50.0f;

	/** 遠くのうねりの大きさ(km。うねり 1 つの長さ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.5"))
	float RollingSpacingKm = 8.0f;

	/** 谷の向こう岸から、砂丘が育ちきるまでの距離(m。小さいと、谷のすぐ外に高い丘がそびえる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "1.0"))
	float DuneFadeInM = 150.0f;

	/** 砂丘の並びの種(数字を変えると、砂丘の場所が変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground")
	int32 DuneSeed = 3;

	/** ここ(km)より遠くは、丘がなくなって平らになる(遠くは霧でかすむので) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "0.1"))
	float DuneFadeRadiusKm = 120.0f;

	/** 大地のいちばん外のはし(km。地平線より遠くまで作る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "1.0"))
	float GroundRadiusKm = 600.0f;

	/** 大地のまわりの分け方(大きいほど丸がなめらかだが重い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "64", ClampMax = "1024"))
	int32 GroundAngleSegments = 256;

	/** 大地のマテリアル(あとで戦う場所の地面と同じものにする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground")
	TObjectPtr<UMaterialInterface> GroundMaterial;

	/** 戦う場所のふちに、丸い見えない壁を作るか(人だけを止める。弾は通す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground")
	bool bUseArenaWall = true;

	/** 見えない壁の高さ(m。戦う場所の地面から上へ。ジャンプでこえられない高さにする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "5.0"))
	float WallHeightM = 100.0f;

	/** 見えない壁のまわりの分け方(板の枚数) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Ground", meta = (ClampMin = "8", ClampMax = "256"))
	int32 WallSegments = 64;

	// ===== 戦う場所の地面 =====
	// 高さは、1m ごとの数字を SetArenaFloorHeights で入れたもの

	/** 戦う場所の地面を作るか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Floor")
	bool bBuildArenaFloor = true;

	/** ここ(まん中からの m)より外の地面は、高さ 0 の平らにする(まん中の丘のすそは 43m くらい) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Floor", meta = (ClampMin = "0.0"))
	float FloorFlatRadiusM = 43.5f;

	/** 平らにするときに、なめらかにつなぐはば(m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Floor", meta = (ClampMin = "0.1"))
	float FloorFlatBlendM = 1.5f;

	/**
	 * 戦う場所の地面の高さを入れる(Python から呼ぶ)。
	 * Heights = 高さ(cm。この Actor から見た高さ)を、マス目の左下から X の順に並べたもの(GridSize × GridSize 個)
	 * GridSize = 1 辺のマス目の点の数、CellCm = 点と点のあいだ(cm)。マス目のまん中が、この Actor の場所
	 */
	UFUNCTION(BlueprintCallable, Category = "Mars|Floor")
	void SetArenaFloorHeights(const TArray<float>& Heights, int32 GridSize, float CellCm);

	// ===== 惑星 =====

	/** 輪のあるガス惑星 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	FMarsPlanetSettings RingedPlanet;

	/** 輪のない惑星 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	FMarsPlanetSettings PlainPlanet;

	/** 惑星のマテリアル(M_GasPlanet。色などは上の設定から入れる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	TObjectPtr<UMaterialInterface> PlanetMaterial;

	/** 輪のマテリアル(M_PlanetRing) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	TObjectPtr<UMaterialInterface> RingMaterial;

	/** 巨大な衛星。灰色の岩とクレーター。地平線から半分だけ出す(Elevation 0)。
	 *  山・輪の惑星・太陽(西)の方角はさける。輪の設定は使わない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	FMarsPlanetSettings Moon;

	/** 衛星のマテリアル(M_MarsMoon。色 A = 明るい岩、色 B = 暗い岩) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars|Planets")
	TObjectPtr<UMaterialInterface> MoonMaterial;

	/** 山や惑星が見えない(裏返っている)ときに ON にする(三角形の向きを逆にする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mars")
	bool bFlipWinding = false;

	/**
	 * 山の坂の形を決める。
	 * DistanceRatio = 山のまん中からの距離の割合(0 = 頂上、1 = すそのはし)
	 * 返す値 = その場所の高さの割合(0 〜 1。1 = 頂上の高さ、0 = 地面)
	 */
	float GetMountainProfile(float DistanceRatio) const;

	/**
	 * 谷の形を決める。
	 * Ratio = 谷のはばの中のどこか(0 = こちら側のふち、0.5 = 谷のまん中、1 = 向こう岸)
	 * 返す値 = その場所の深さの割合(0 〜 1。0 = 深さなし、1 = いちばん深い)
	 */
	float GetValleyProfile(float Ratio) const;

private:

	/** 山の形の部品 */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> MountainMesh;

	/** 輪のある惑星の球・輪、輪のない惑星の球・輪(輪は bHasRing のときだけ作る) */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> RingedPlanetMesh;
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> RingedPlanetRingMesh;
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> PlainPlanetMesh;
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> PlainPlanetRingMesh;

	/** 衛星の球の部品(輪はない) */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> MoonMesh;

	/** 大地(へり・谷・砂漠)の形の部品 */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> GroundMesh;

	/** 戦う場所の地面の部品(当たり判定あり・ボットの歩ける所にもなる) */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> FloorMesh;

	/** 戦う場所の地面の高さ(cm)。SetArenaFloorHeights で入れる。詳細パネルには出さない(数が多いので) */
	UPROPERTY()
	TArray<float> FloorHeightsCm;

	/** 高さのマス目の 1 辺の点の数 */
	UPROPERTY()
	int32 FloorGridSize = 0;

	/** 高さのマス目の点と点のあいだ(cm) */
	UPROPERTY()
	float FloorCellCm = 100.0f;

	/** 戦う場所の地面を作り直す */
	void BuildArenaFloor();

	/** 戦う場所の地面の高さ(cm)。この Actor から見た場所 X・Y(cm)から、マス目の高さをなめらかにつないで決める */
	float GetFloorHeight(float X, float Y) const;

	/** 丸い見えない壁の部品(形は作らず、当たり判定だけを作る) */
	UPROPERTY(VisibleAnywhere, Category = "Mars")
	TObjectPtr<UProceduralMeshComponent> ArenaWallMesh;

	/** 山を作り直す */
	void BuildMountain();

	/** 大地を作り直す */
	void BuildGround();

	/** 丸い見えない壁を作り直す */
	void BuildArenaWall();

	/** 大地の高さ(cm)。この Actor から見た場所 X・Y(cm)から決める */
	float GetGroundHeight(float X, float Y) const;

	/**
	 * 砂丘の列 1 つぶんの形(0 〜 1)。X・Y = 場所(cm)、SpacingCm = 砂丘のあいだ(cm)、WindYawRad = 風の向き(ラジアン)、
	 * SlipRatio = 急な面の割合、Breakup = てっぺんの線の切れ方、SeedOffset = 種のずらし
	 */
	float GetDuneRidge(float X, float Y, float SpacingCm, float WindYawRad, float SlipRatio, float Breakup, float SeedOffset) const;

	/** 尾根のぎざぎざ(0 〜 1)。山の中の場所(cm)から決める */
	float GetRidgeNoise(float X, float Y) const;

	/** 惑星 1 つ(球と輪)を作り直す。SphereMaterial = 球に貼るマテリアル。RingMeshComp が nullptr なら輪は作らない */
	void BuildPlanet(const FMarsPlanetSettings& Settings, UProceduralMeshComponent* SphereMesh, UProceduralMeshComponent* RingMeshComp, UMaterialInterface* SphereMaterial);

	/** 三角形の向きを、決めた向き(WantedNormal)に表が向くようにそろえて足す */
	void AddTriangle(TArray<int32>& Triangles, const TArray<FVector>& Vertices, int32 A, int32 B, int32 C, const FVector& WantedNormal) const;
};
