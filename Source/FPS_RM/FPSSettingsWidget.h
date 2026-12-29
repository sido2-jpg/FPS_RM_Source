// FPSSettingsWidget.h
// 設定画面。武器を選ぶ画面の「設定」ボタン、またはゲーム中・観戦中の Esc キーで開く。
//   - 操作:マウス感度・スコープ感度・スコープの操作(押しているあいだ / 1回押すと切りかえ)
//   - 照準:種類(十字・すき間のある十字・ドット)・色・大きさ・黒いふち(UCrosshairSettingsPanel)
//   - 画面:視野角・明るさ・画面のゆれ・画質(低〜最高)・フレームレートの上限・画面モード(フルスクリーン / ボーダーレス / ウィンドウ)
//   - 音量:全体(マスターボリューム)・銃声・足音・自分の足音・効果音(当てた音など)
//   - 項目が画面に入りきらなくなったら、マウスのホイールでスクロールできる
//   - ラウンド開始前だけ「カウントダウン停止 / 再開」ボタンが出る
//   - 「クレジット」ボタンで、使っている素材と作者のリストに切りかわる(中身は FPSCredits.cpp)
//   - Esc キー(エディタのテスト中は F10 も)か「閉じる」で閉じる。閉じるときに PC に保存する
//   - 設定画面を開いていても、ゲームは止まらない(ネット対戦なので)
//
// 【Blueprint はいらない】部品は全部 C++ が作る(FPSPlayerController の Settings Widget Class の初期値がこのクラス)
//
// 【項目を増やすとき】RebuildWidget の中で AddSliderRow を 1 行足す(音量なら、FPSSound.h の EFPSSoundCategory にも足す)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FPSSettingsWidget.generated.h"

class UVerticalBox;
class UTextBlock;
class UButton;
class USlider;
class UScrollBox;
class USizeBox;
class UFPSChoiceButton;

UCLASS()
class FPS_RM_API UFPSSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** キーボードの入力を受け取れるようにする(Esc で閉じるため) */
	virtual void NativeOnInitialized() override;

	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:今の設定をスライダーに入れて、ボタンやスライダーをつなぐ */
	virtual void NativeConstruct() override;

	/** 閉じたとき:PC に保存する */
	virtual void NativeDestruct() override;

	/** カウントダウン停止ボタンの文字や、残り時間の表示を新しくする */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Esc(エディタでは F10 も)で閉じる */
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	/** 見出しを 1 つ足す(例:「操作」「音量」) */
	void AddSectionTitle(UVerticalBox* Into, const FString& Title);

	/**
	 * スライダーの行を 1 つ足す(左に名前、まん中にスライダー、右に今の値)。
	 * 右の値の文字を返す(値が変わったときに書きかえる)
	 */
	UTextBlock* AddSliderRow(UVerticalBox* Into, const FString& Label, float MinValue, float MaxValue, float StepSize, TObjectPtr<USlider>& OutSlider);

	/** 今の設定を、スライダーと文字に入れる */
	void LoadValuesToWidgets();

	/** 右の値の文字を、今の数字に合わせる */
	void RefreshValueTexts();

	// ----- スライダー・ボタンが動いたとき -----

	UFUNCTION()
	void HandleMouseSensitivityChanged(float Value);

	UFUNCTION()
	void HandleScopeSensitivityChanged(float Value);

	UFUNCTION()
	void HandleMasterVolumeChanged(float Value);

	UFUNCTION()
	void HandleWeaponVolumeChanged(float Value);

	UFUNCTION()
	void HandleFootstepVolumeChanged(float Value);

	UFUNCTION()
	void HandleFeedbackVolumeChanged(float Value);

	UFUNCTION()
	void HandleOwnFootstepVolumeChanged(float Value);

	//画面の明るさのスライダー
	UFUNCTION()
	void HandleBrightnessSliderChanged(float Value);

	// 画面のゆれのスライダー
	UFUNCTION()
	void HandleScreenShakeSliderChanged(float Value);

	UFUNCTION()
	void HandleFieldOfViewChanged(float Value);

	/** 画質・フレームレートの上限・画面モードのボタンが押されたとき(Index = 何番目のボタンか) */
	void HandleQualityChosen(int32 Index);
	void HandleFrameRateChosen(int32 Index);
	void HandleWindowModeChosen(int32 Index);

	/**
	 * 「どれか 1 つを選ぶボタン」の行を 1 つ足す(左に名前、右にボタンを横に並べる)。
	 * ボタンが押されると OnChosen(何番目か) が呼ばれる
	 */
	void AddChoiceRow(UVerticalBox* Into, const FString& Label, const TArray<FString>& Options,
		TArray<TObjectPtr<UFPSChoiceButton>>& OutButtons, TFunction<void(int32)> OnChosen);

	/** 選ばれているボタンだけ青くする(SelectedIndex が -1 なら、どれも選ばれていない) */
	static void HighlightChoice(const TArray<TObjectPtr<UFPSChoiceButton>>& Buttons, int32 SelectedIndex);

	/** 画質・フレームレートの上限・画面モードの、今選ばれているボタンを光らせる */
	void RefreshDisplayChoices();

	/** スライダーから手をはなしたとき:保存する */
	UFUNCTION()
	void HandleSliderReleased();

	UFUNCTION()
	void HandleAimModeClicked();

	/** 「操作の表示」のボタンが押されたとき(表示する / 表示しない を切りかえる) */
	UFUNCTION()
	void HandleControlHintsClicked();

	UFUNCTION()
	void HandlePauseClicked();

	UFUNCTION()
	void HandleCloseClicked();

	/** 「クレジット / 設定にもどる」ボタンが押されたとき */
	UFUNCTION()
	void HandleCreditsClicked();

	/** 素材と作者の文を、箱にならべる */
	void BuildCredits(UVerticalBox* Into);

	/** true ならクレジット、false なら設定の項目を見せる */
	void SetShowingCredits(bool bShow);

	// ----- 部品 -----

	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> ScrollBox;

	UPROPERTY(Transient) TObjectPtr<USlider> MouseSensitivitySlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MouseSensitivityValue;
	UPROPERTY(Transient) TObjectPtr<USlider> ScopeSensitivitySlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ScopeSensitivityValue;
	UPROPERTY(Transient) TObjectPtr<UButton> AimModeButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> AimModeLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> ControlHintsButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ControlHintsLabel;

	UPROPERTY(Transient) TObjectPtr<USlider> MasterVolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MasterVolumeValue;
	UPROPERTY(Transient) TObjectPtr<USlider> WeaponVolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> WeaponVolumeValue;
	UPROPERTY(Transient) TObjectPtr<USlider> FootstepVolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FootstepVolumeValue;
	UPROPERTY(Transient) TObjectPtr<USlider> FeedbackVolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FeedbackVolumeValue;
	UPROPERTY(Transient) TObjectPtr<USlider> OwnFootstepVolumeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OwnFootstepVolumeValue;

	// 画面
	UPROPERTY(Transient) TObjectPtr<USlider> FieldOfViewSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FieldOfViewValue;
	UPROPERTY(Transient) TArray<TObjectPtr<UFPSChoiceButton>> QualityButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UFPSChoiceButton>> FrameRateButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UFPSChoiceButton>> WindowModeButtons;

	UPROPERTY(Transient) TObjectPtr<UButton> PauseButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> PauseLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;

	// クレジット
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HintText;
	UPROPERTY(Transient) TObjectPtr<USizeBox> SettingsArea;
	UPROPERTY(Transient) TObjectPtr<USizeBox> CreditsArea;
	UPROPERTY(Transient) TObjectPtr<UButton> CreditsButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CreditsLabel;

	bool bShowingCredits = false;

	UPROPERTY(Transient) TObjectPtr<USlider> BrightnessSlider;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> BrightnessSliderValue;

	// 画面のゆれ
	UPROPERTY(Transient) TObjectPtr<USlider> ScreenShakeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ScreenShakeValue;
	/** すべてのスライダー(手をはなしたときの保存を、まとめてつなぐため) */
	UPROPERTY(Transient) TArray<TObjectPtr<USlider>> AllSliders;
};
