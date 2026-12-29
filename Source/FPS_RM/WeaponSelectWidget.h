// WeaponSelectWidget.h
// ラウンド開始前に出す「武器を選ぶ画面」の親クラス。
// Blueprint のウィジェット(WBP_WeaponSelect)の親をこのクラスにして、
// 「WeaponList」という名前の Horizontal Box(横にならべる箱)を置いておくと、
// 選べる武器の「カード」(ボタン)が、その中に自動で並ぶ。ボタンを押すと、その武器に持ちかわる。
// (Vertical Box にすると縦に並ぶ)
//
//   - カードの中身(上から):武器の画像(Weapon Icon)・名前・短い説明・数字(ダメージ・連射・弾)
//   - 選べる武器のリストは GameState(全員に送られる)から読む
//   - 今選んでいる武器のカードは、色が変わって「▶」が付く
//   - 「StatusText」という名前の文字を置くと、ラウンドの番号やカウントダウンが出る
//     (この画面は HUD より手前に出るので、HUD のまん中の文字はうすい黒の背景に隠れるため)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "WeaponSelectWidget.generated.h"

class UPanelWidget;
class UTextBlock;
class AWeaponBase;
class UWeaponSelectWidget;

/**
 * 武器を選ぶ画面の、武器 1 つぶんのカード(ボタン。C++ が自動で作る)。
 * ふつうのボタンに「何番目の武器か」を覚えさせて、中に画像・名前・説明・数字を入れたもの
 */
UCLASS()
class FPS_RM_API UWeaponSelectButton : public UButton
{
	GENERATED_BODY()

public:
	/** カードを作る(何番目の武器か・押されたときに知らせる画面・どの武器か) */
	void Setup(UWeaponSelectWidget* InOwnerWidget, int32 InWeaponIndex, TSubclassOf<AWeaponBase> InWeaponClass);

	/** 選ばれているかどうかで、見た目(色と ▶)を変える */
	void SetSelected(bool bSelected);

	int32 GetWeaponIndex() const { return WeaponIndex; }

private:
	/** 押されたときに呼ばれる */
	UFUNCTION()
	void HandleClicked();

	/** このボタンが並んでいる画面 */
	UPROPERTY(Transient)
	TObjectPtr<UWeaponSelectWidget> OwnerWidget;

	/** カードの中の、武器の名前の文字 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;

	/** 文字を 1 つ作る(大きさ・色・折り返すか) */
	UTextBlock* MakeText(const FText& Text, int32 Size, const FLinearColor& Color, bool bWrap) const;

	/** 選べる武器のリストの何番目か(0 から) */
	int32 WeaponIndex = INDEX_NONE;

	/** 武器の名前 */
	FText WeaponName;
};

UCLASS(Abstract)
class FPS_RM_API UWeaponSelectWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** その番号の武器を選ぶ(ボタンから呼ばれる。Blueprint から呼んでもよい) */
	UFUNCTION(BlueprintCallable, Category = "Weapon Select")
	void SelectWeaponByIndex(int32 WeaponIndex);

	/** 今選んでいる武器が、リストの何番目か(わからなければ -1) */
	UFUNCTION(BlueprintPure, Category = "Weapon Select")
	int32 GetSelectedWeaponIndex() const;

	/** 武器を選ぶ時間の残り(秒)。画面に「あと 5 秒」などと出したいときに使う */
	UFUNCTION(BlueprintPure, Category = "Weapon Select")
	float GetTimeRemaining() const;

	/** 選んでいる武器が変わったときに呼ばれる(Blueprint で音を鳴らすなどに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon Select")
	void OnSelectedWeaponChanged(int32 NewWeaponIndex);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/**
	 * 「カウントダウン停止 / 再開」ボタン。
	 * デザイナーで Button の名前を「PauseCountdownButton」にすると、それを使う。
	 * 置いていなければ、C++ が WeaponSelectContent(Canvas Panel)の下のまん中に自動で作る
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PauseCountdownButton;

	/**
	 * ボタンを並べる箱。ウィジェットのデザイナーで、Vertical Box の名前を「WeaponList」にすると自動でつながる。
	 * (BindWidget = これがないと、Blueprint のコンパイルでエラーになる)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select", meta = (BindWidget))
	TObjectPtr<UPanelWidget> WeaponList;

	/**
	 * ラウンドの番号・マップ・カウントダウンを出す文字(HUD のまん中の文字と同じ内容)。
	 * デザイナーで Text の名前を「StatusText」にすると自動でつながる(置かなくてもエラーにはならない)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/**
	 * 「もう行けます!」のボタン。デザイナーで Button の名前を「SkipButton」にすると自動でつながる。
	 * 押すと、サーバーに「もう行けます」が送られる(置かなくてもエラーにはならない)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SkipButton;

	/**
	 * SkipButton の中の文字。名前を「SkipButtonText」にすると、
	 * 「もう行けます! (0/2)」→ 押したあとは「待っています (1/2)」のように自動で変わる
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SkipButtonText;

	// ===== 感度変更 =====

	/** 武器を選ぶ部品をまとめた箱。「感度変更」を開いているあいだは消える */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select|Sensitivity", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> WeaponSelectContent;

	/** 感度変更の部品(WBP_Sensitivity と 戻る ボタン)をまとめた箱。「感度変更」を開いているあいだだけ出る */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select|Sensitivity", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SensitivityContent;

	/** 「感度変更」ボタン。押すと感度変更を開いて、全員のカウントダウンが一時停止する */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select|Sensitivity", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SensitivityButton;

	/** 「戻る」ボタン。押すと武器を選ぶ画面に戻って、カウントダウンが再開する(ほかに開いている人がいなければ) */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon Select|Sensitivity", meta = (BindWidgetOptional))
	TObjectPtr<UButton> BackButton;

	/** 選んでいるカードの色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select")
	FLinearColor SelectedColor = FLinearColor(0.2f, 0.8f, 0.3f);

	/** 選んでいないカードの色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select")
	FLinearColor NormalColor = FLinearColor(0.6f, 0.6f, 0.6f);

	/** 武器の名前の文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select", meta = (ClampMin = "8"))
	int32 FontSize = 30;

	/** 説明の文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card", meta = (ClampMin = "8"))
	int32 DescriptionFontSize = 16;

	/** 数字(ダメージ・連射・弾)の文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card", meta = (ClampMin = "8"))
	int32 StatsFontSize = 15;

	/** カード 1 枚の横の長さ(説明の文字は、この中で折り返す) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card", meta = (ClampMin = "50.0"))
	float CardWidth = 380.0f;

	/** カードの中の、画像の場所の大きさ(横・たて)。画像は形を変えずに、この中におさまる大きさになる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card")
	FVector2D CardImageSize = FVector2D(340.0, 170.0);

	/** カードとカードのあいだ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card", meta = (ClampMin = "0.0"))
	float CardSpacing = 16.0f;

	/** 説明の文字の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card")
	FLinearColor DescriptionColor = FLinearColor(0.9f, 0.9f, 0.9f);

	/** 数字の文字の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select|Card")
	FLinearColor StatsColor = FLinearColor(0.75f, 0.85f, 1.0f);

	// カードを作るときに、上の設定を読むため
	friend class UWeaponSelectButton;

private:
	/** 「もう行けます!」が押されたとき */
	UFUNCTION()
	void HandleSkipClicked();

	/** 「もう行けます!」のボタンの文字と、押せるかどうかを更新する */
	void RefreshSkipButton();

	/** 「設定」(前の「感度変更」)ボタンが押されたとき:設定画面を開く */
	UFUNCTION()
	void HandleSensitivityClicked();

	/** 「カウントダウン停止 / 再開」が押されたとき */
	UFUNCTION()
	void HandlePauseCountdownClicked();

	/** 置いていなければ、「カウントダウン停止」ボタンを作る */
	void CreatePauseCountdownButtonIfNeeded();

	/** 「カウントダウン停止」ボタンの中の文字 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PauseCountdownLabel;

	/** 「戻る」が押されたとき */
	UFUNCTION()
	void HandleBackClicked();

	/** 感度変更を開いているか・視点を試しているかで、どの箱を出すかを決める */
	void RefreshContentVisibility();

	/** 選べる武器のリストを見て、ボタンを作り直す */
	void RebuildButtons();

	/** 今選んでいる武器に合わせて、ボタンの見た目を変える */
	void RefreshSelection();

	/** GameState にある、選べる武器のリスト(まだ届いていなければ nullptr) */
	const TArray<TSubclassOf<AWeaponBase>>* GetSelectableWeapons() const;

	/** 作ったボタン */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWeaponSelectButton>> Buttons;

	/** ボタンを作ったときの、武器のリスト(リストが変わったら作り直すため) */
	TArray<TSubclassOf<AWeaponBase>> BuiltWeapons;

	/** 前回の「選んでいる武器の番号」(変わったときだけ見た目を変えるため) */
	int32 LastSelectedIndex = INDEX_NONE - 1;
};
