// ScoreboardWidget.h
// Tab キーを押しているあいだ出す「スコアボード」。
//   - 上に自分のチーム、下に相手のチーム。キルの多い順(同じなら名前順)
//   - 名前・キル・デス・アシスト・与えたダメージ。自分の行は黄色
//   - 背景はうすい黒(うしろのゲームの画面が見える)。クリックはうしろに通す
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Scoreboard Widget Class の初期値がこのクラス)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ScoreboardWidget.generated.h"

class UVerticalBox;

UCLASS()
class FPS_RM_API UScoreboardWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:すぐ表を作る */
	virtual void NativeConstruct() override;

	/** 0.25 秒ごとに表を作り直す(撃ち合いでキル数が変わるので) */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** 表を作り直す */
	void RefreshTable();

	/** 表を入れる箱 */
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Table;

	/** 前回作った表の中身(同じなら作り直さない。作り直すと一瞬点滅するため) */
	FString LastTableSignature;

	/** 次に表を作り直すまでの時間 */
	float RefreshCountdown = 0.0f;
};
