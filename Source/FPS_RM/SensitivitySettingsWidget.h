// SensitivitySettingsWidget.h
// マウス感度とスコープ感度のスライダーを動かすための親クラス(準備画面と、武器選択画面の感度変更で共通)。
// Blueprint のウィジェット(WBP_Sensitivity など)の親をこのクラスにして、
// 下の名前の部品をデザイナーで置いておくと、自動でつながる。置かなかった部品は使われないだけ。
//
//   MouseSensitivitySlider … マウス感度のスライダー(Slider)
//   MouseSensitivityText   … マウス感度の数字(Text)  例:1.00
//   ScopeSensitivitySlider … スコープ感度のスライダー(Slider)
//   ScopeSensitivityText   … スコープ感度の数字(Text)  例:0.90 倍
//   AimModeButton          … スコープの操作を「押しているあいだ」⇔「切りかえ」に変えるボタン(Button)
//   AimModeText            … AimModeButton の中の文字(Text)
//
// スライダーを動かすとすぐに感度が変わり、はなしたときと、画面が閉じるときに PC に保存される。
// ※ 準備画面(UReadyScreenWidget)は、このクラスの子クラス

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SensitivitySettingsWidget.generated.h"

class USlider;
class UTextBlock;
class UButton;
class AFPSPlayerController;

UCLASS(Abstract)
class FPS_RM_API USensitivitySettingsWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<USlider> MouseSensitivitySlider;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MouseSensitivityText;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<USlider> ScopeSensitivitySlider;

	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ScopeSensitivityText;

	/** スコープの操作を「押しているあいだ」⇔「切りかえ」に変えるボタン */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UButton> AimModeButton;

	/** AimModeButton の中の文字(「スコープ:押しているあいだ」など。C++ が入れる) */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AimModeText;

	AFPSPlayerController* GetFPSPlayerController() const;

private:
	UFUNCTION()
	void HandleMouseSensitivityChanged(float Value);

	UFUNCTION()
	void HandleScopeSensitivityChanged(float Value);

	/** スライダーをはなしたとき(ここで PC に保存する) */
	UFUNCTION()
	void HandleSliderReleased();

	/** スコープの操作のボタンが押されたとき(切りかえて、保存する) */
	UFUNCTION()
	void HandleAimModeClicked();

	/** 数字の文字を、今の感度に合わせる */
	void RefreshTexts();
};
