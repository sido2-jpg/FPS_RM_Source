// SpectateInfoWidget.h
// 観戦と決闘の表示。
//   - 画面の上のまん中:「決闘中:A vs B」(決闘が行われていて、自分が決闘の舞台を見ていないときだけ。名前はチームの色)
//   - 画面の下のまん中:「観戦中:名前」(倒されて味方を観戦しているときだけ)。
//     1 チーム 3 人以上のときは「[左クリック] 味方を切りかえ」も出す(2 人だと、切りかえる相手がいないので)
//   - 出すのはラウンド中とラウンド終了の表示中だけ
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Spectate Info Widget Class の初期値がこのクラス)
// 【場所・大きさを変えるとき】BP_FirstPersonPlayerController の詳細パネルの「Spectate」
//   (Duel Banner Top Offset・Spectate Info Bottom Offset・Spectate Info Font Size)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SpectateInfoWidget.generated.h"

class UBorder;
class UTextBlock;
class UVerticalBox;
class UVerticalBoxSlot;

UCLASS()
class FPS_RM_API USpectateInfoWidget : public UUserWidget
{
	GENERATED_BODY()

protected:

	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:クリックをうしろに通して、すぐ中身を作る */
	virtual void NativeConstruct() override;

	/** 0.1 秒ごとに中身を新しくする */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:

	/** 今の状態を見て、出す文字と色・出すか消すかを決める */
	void Refresh();

	/** いちばん外の箱(中身を上・まん中のすき間・下に縦に並べる) */
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Root;

	/** 上の「決闘中:A vs B」の、うすい黒の背景 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> DuelBanner;

	/** 「決闘中:A vs B」の文字(左から「決闘中:」「A」「 vs 」「B」の 4 つ。A と B だけチームの色) */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DuelLabelText;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DuelNameAText;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DuelVsText;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DuelNameBText;

	/** 下の「観戦中:名前」の、うすい黒の背景 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> SpectatePanel;

	/** 「観戦中:名前」の文字 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpectateNameText;

	/** 「[左クリック] 味方を切りかえ」の文字(1 チーム 3 人以上のときだけ) */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpectateHintText;

	/** 上と下の、画面のはしからのすき間を入れる場所(PlayerController の数字を毎回入れる) */
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBoxSlot> TopSlot;
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBoxSlot> BottomSlot;

	/** 前回の文字の大きさ(変わったときだけ、文字の部品に入れ直す) */
	int32 LastFontSize = -1;

	/** 次に中身を新しくするまでの時間(秒) */
	float RefreshCountdown = 0.0f;
};
