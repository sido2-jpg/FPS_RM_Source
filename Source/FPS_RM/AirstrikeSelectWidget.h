// AirstrikeSelectWidget.h
// 予約爆撃(空爆)の地点を選ぶ画面。「空爆の地点を選ぶ時間」のあいだ、FPSPlayerController が出す。
//   - 左:マップを真上から見た地図(AAirstrikeArea が、その場でカメラで撮る)
//       左クリック = 地点を置く(地点 1 → 地点 2 → 地点 1 … の順番に置きかわる)、右クリック = いちばん近い地点を消す
//   - 右:地点ごとに「何秒後に落とすか」のスライダー(5〜30 秒)
//   - 選んだ内容は、変わるたびにサーバーに送る(時間切れのときの内容で決まる。何も置かなければ辞退)
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Airstrike Select Widget Class の初期値がこのクラス)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AirstrikeSelectWidget.generated.h"

class UImage;
class UTextBlock;
class USlider;
class UCanvasPanel;
class UHorizontalBox;
class AAirstrikeArea;
class UOverlay;

UCLASS()
class FPS_RM_API UAirstrikeSelectWidget : public UUserWidget
{
	GENERATED_BODY()

protected:

	/** キーボードやマウスの入力を受け取れるようにする(画面を作る前に決める) */
	virtual void NativeOnInitialized() override;

	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:地図を撮る */
	virtual void NativeConstruct() override;

	/** 消したとき:地図を撮るのをやめる */
	virtual void NativeDestruct() override;

	/** 毎フレーム:残り時間・地点の数・スライダーの数字を新しくして、変わっていればサーバーに送る */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** マウスのボタンを押したとき:地図の上なら、地点を置く(左)/ 消す(右) */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:

	/** いちばん多いときの地点の数(画面の行をこの数だけ作っておいて、使う分だけ見せる) */
	static constexpr int32 MaxSlots = 4;

	/** 地図を出す大きさ(画面の上の長さ。正方形) */
	static constexpr float MapDisplaySize = 640.0f;

	/** このプレイヤーが決められる地点の数(PlayerState の Airstrike Slots) */
	int32 GetSlotCount() const;

	/**
	 * 地図の向きを決める:自分のチームのスタート地点が「手前(下)」に来るように、
	 * 地図を 90 度ずつ回す。「味方スポーン」「敵スポーン」の文字も地図の上に置く。わかったら true
	 */
	bool UpdateMapOrientation();

	/** 地点の印(① など)の場所を、地図の上に合わせる */
	void UpdateMarkers();

	/** 今の内容をサーバーに送る */
	void SendTargets();

	/** 上の文字(残り時間・次に置く地点) */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	/** 地図の絵 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> MapImage;

	/** 地図の絵と印を重ねている箱(これを回すと、地図と印がいっしょに回る) */
	UPROPERTY(Transient)
	TObjectPtr<UOverlay> MapOverlay;

	/** 地図の上の「味方スポーン」「敵スポーン」の文字 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> OwnSpawnLabel;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EnemySpawnLabel;

	/** 地図を回している角度(度。0・90・180・270)。時計回り */
	float MapAngle = 0.0f;

	/** 地図の向きを、もう決めたか */
	bool bOrientationReady = false;

	/** 地点の印を置く板(地図と同じ大きさで、地図の上に重ねる) */
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> MarkerCanvas;

	/** 地点ごとの印・行・状態の文字・スライダー・秒数の文字 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> Markers;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHorizontalBox>> SlotRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> SlotStatusTexts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USlider>> DelaySliders;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> DelayTexts;

	/** 地図を撮っている、空爆の範囲の箱 */
	TWeakObjectPtr<AAirstrikeArea> Area;

	/** 地点ごとの、地図の上の点(0〜1)と、置いたか */
	TArray<FVector2D> Points;
	TArray<bool> bHasPoint;

	/** 前のフレームのスライダーの値(変わったかを調べる) */
	TArray<float> LastDelays;

	/** 次にクリックしたときに置く地点の番号(0 から) */
	int32 NextSlot = 0;

	/** サーバーに送る必要があるか(内容が変わったら true) */
	bool bDirty = false;

	/** 前にサーバーに送った時刻(送りすぎないように、0.2 秒あける) */
	float LastSendTime = -1000.0f;
};
