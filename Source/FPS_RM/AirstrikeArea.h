// AirstrikeArea.h
// 予約爆撃(空爆)で「地点を選べる範囲」の箱。空爆を使うマップ(L_Map1)に 1 つ置く。
//   - 箱の中の地面を、地図の画面でクリックして選ぶ
//   - 地図の絵は、ゲーム中に箱の真上からカメラで撮って作る(地図の絵を用意しなくていい)
//   - 箱は回さないで置く(地図は、上が +X・右が +Y の向きで撮る)
//   - 地図は正方形。箱が細長いときは、長いほうに合わせた正方形を撮る(はみ出した所はクリックしても選べない)
//   - 箱はエディタでだけ見える(ゲーム中は見えない・当たり判定なし)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AirstrikeArea.generated.h"

class UBoxComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS()
class FPS_RM_API AAirstrikeArea : public AActor
{
	GENERATED_BODY()

public:
	AAirstrikeArea();

	/** 地図の絵の大きさ(ピクセル。正方形) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "128", ClampMax = "4096"))
	int32 MapImageSize = 1024;

	/** 地図を撮るカメラを、箱のいちばん上から、どれだけ上に置くか(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.0"))
	float CaptureHeightAboveTop = 1000.0f;

	/** 地図を撮るときに霧を消すか(true なら消す。霧で地図が白くならないように) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike")
	bool bHideFogInMap = true;

	/** 地図の正方形の 1 辺の長さ(cm) */
	float GetMapSideLength() const;

	/**
	 * 地図の上の点(0〜1。左上が (0, 0)、右下が (1, 1))を、世界の場所(X・Y)にする。
	 * Z は箱のいちばん上の高さ
	 */
	FVector MapToWorld(const FVector2D& MapPoint) const;

	/** 世界の場所を、地図の上の点(0〜1)にする */
	FVector2D WorldToMap(const FVector& WorldLocation) const;

	/** その世界の場所(X・Y だけ見る)が、箱の中か */
	bool IsInsideXY(const FVector& WorldLocation) const;

	/** 箱の中の、ランダムな地図の上の点(0〜1)。ボットだけのチームの空爆に使う */
	FVector2D GetRandomMapPoint() const;

	/** 箱のいちばん上の高さ(Z)と、いちばん下の高さ(Z) */
	float GetTopZ() const;
	float GetBottomZ() const;

	/**
	 * 選んだ地点の地面を探す(真上から真下へ線を引いて、最初に当たった「動かない物」の上)。
	 * 見つかれば true と OutGround(地面の上の点)。キャラクターや武器・剣などには当たらない
	 */
	bool FindGround(const FVector2D& MapPoint, FVector& OutGround) const;

	/**
	 * 箱の真上からカメラで地図を撮って、絵(Render Target)を返す(それぞれの PC で呼ぶ)。
	 * キャラクターと武器は写さない(相手の場所がわからないように)
	 */
	UTextureRenderTarget2D* CaptureMapImage();

	/** 地図を撮るのをやめる(地図の画面を閉じたときに呼ぶ。撮りつづけると重いので) */
	void StopMapCapture();

protected:

	/** 選べる範囲の箱(エディタでだけ見える) */
	UPROPERTY(VisibleAnywhere, Category = "Airstrike")
	TObjectPtr<UBoxComponent> Area;

	/** 地図を撮るカメラ(地図を撮るときに作る) */
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> MapCapture;

	/** 撮った地図の絵 */
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> MapImage;
};
