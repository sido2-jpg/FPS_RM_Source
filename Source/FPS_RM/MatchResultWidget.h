// MatchResultWidget.h
// 試合が終わったときに、全員の画面に出す「リザルト画面」。
//   - 勝利 / 敗北、MVP、全員のキル・デス・アシスト・与えたダメージ(上に自分のチーム、下に相手のチーム)
//   - 「もう一度遊ぶ」:押した人は待つ。人間のプレイヤー全員が押したら準備画面へ
//   - 「やめる」:ゲームを閉じる(ホストが押すと、全員の試合が終わる)
//   - GameMode の Match Over Time(60 秒)たったら、押していない人も「もう一度遊ぶ」あつかいで準備画面へ
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Match Result Widget Class の初期値がこのクラス)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MatchResultWidget.generated.h"

class UVerticalBox;
class UTextBlock;
class UButton;

UCLASS()
class FPS_RM_API UMatchResultWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:ボタンをつなぐ・表を作る */
	virtual void NativeConstruct() override;

	/** 0.25 秒ごとに表示を新しくする(残り時間・押した人数) */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** 表示を全部新しくする */
	void Refresh();

	UFUNCTION()
	void HandlePlayAgainClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResultTitle;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MVPText;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Table;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PlayAgainButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlayAgainLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InfoText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HostNoteText;

	/** 前回作った表の中身(同じなら作り直さない。作り直すと一瞬点滅するため) */
	FString LastTableSignature;

	/** 次に表示を新しくするまでの時間 */
	float RefreshCountdown = 0.0f;
};
