// ControlHintsWidget.h
// 操作の表示。プレイ中の画面の右下(武器の名前の上)に、今使える操作を小さく出す。
//   - 1 行 =「[キー] 操作の名前  状態」。例:「[F] ぶった切り  あと 0.6 秒」「[G] 決闘  のこり 1 回」
//   - 剣を持っているとき:[右クリック] ガード・[F] ぶった切り・[Q] ワープ・[G] 決闘
//   - 弾のある銃のとき:[R] リロード
//   - いつも:[Tab] スコアボード・[Esc] 設定(エディタのテスト中は「Esc / F10」)
//   - 待ち時間中は灰色 +「あと ○ 秒」、回数があるもの(決闘)は「のこり ○ 回」
//   - キーの文字は AFPSPlayerController の SwordCleaveKey などから読む(キーを変えると表示も変わる)
//   - 出すのはラウンド開始前とラウンド中だけ。設定画面の「操作の表示」で消せる
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Control Hints Widget Class の初期値がこのクラス)
// 【場所を変えるとき】BP_FirstPersonPlayerController の詳細パネルの Control Hints Offset(右から・下から)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "ControlHintsWidget.generated.h"

class UBorder;
class UGridPanel;
class UTextBlock;

/** 操作の表示の 1 行ぶん */
struct FControlHintRow
{
	FString Key;
	FString Name;
	FString State;
	bool bAvailable = true;
};

UCLASS()
class FPS_RM_API UControlHintsWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** キーを、画面に出す文字にする(マウスのボタンは「右クリック」など日本語にする) */
	static FString GetKeyLabel(const FKey& Key);

protected:

	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:クリックをうしろに通して、すぐ中身を作る */
	virtual void NativeConstruct() override;

	/** 0.1 秒ごとに中身を新しくする(待ち時間の秒数が変わるので) */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/**
	 * 今出す行を集める(今の武器・マップ・待ち時間を見て決める)。
	 * 【行を足すとき】ここに AddRow を 1 行足す
	 */
	void GatherRows(TArray<FControlHintRow>& OutRows) const;

	/** 行を 1 つ足す(GatherRows の中で使う) */
	static void AddRow(TArray<FControlHintRow>& Rows, const FKey& Key, const FString& Name,
		const FString& State = FString(), bool bAvailable = true);

	/** 待ち時間のある行を 1 つ足す(残りが 0 より大きければ、灰色 +「あと ○ 秒」) */
	static void AddCooldownRow(TArray<FControlHintRow>& Rows, const FKey& Key, const FString& Name, float CooldownRemaining);

private:

	/** 行を集めて、画面の文字を新しくする */
	void RefreshRows();

	/** 行の数や中身(キー・名前)が変わったときだけ、文字の部品を作り直す */
	void RebuildRowWidgets(const TArray<FControlHintRow>& Rows, int32 FontSize);

	/** 画面いっぱいの、見えない箱(中身を右下に寄せるため) */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Root;

	/** うすい黒の背景(行がないときは、これごと消す) */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Panel;

	/** 行を並べる表(列が自動でそろう) */
	UPROPERTY(Transient)
	TObjectPtr<UGridPanel> Grid;

	/** 各行の文字の部品(キー・名前・状態)。行の番号で取り出す */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> KeyTexts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> NameTexts;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> StateTexts;

	/** 前回作った行の形(キー・名前・文字の大きさ)。同じなら部品を作り直さない(作り直すと一瞬点滅するため) */
	FString LastLayoutSignature;

	/** 次に中身を新しくするまでの時間(秒) */
	float RefreshCountdown = 0.0f;
};
