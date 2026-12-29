// SensitivitySettingsWidget.cpp

#include "SensitivitySettingsWidget.h"
#include "FPSPlayerController.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"

AFPSPlayerController* USensitivitySettingsWidget::GetFPSPlayerController() const
{
	return Cast<AFPSPlayerController>(GetOwningPlayer());
}

void USensitivitySettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	const AFPSPlayerController* PC = GetFPSPlayerController();
	if (!PC)
	{
		return;
	}

	// スライダーの範囲と、今の感度(保存してあった値)を入れる
	if (MouseSensitivitySlider)
	{
		MouseSensitivitySlider->SetMinValue(PC->MouseSensitivityRange.X);
		MouseSensitivitySlider->SetMaxValue(PC->MouseSensitivityRange.Y);
		MouseSensitivitySlider->SetStepSize(0.01f);
		MouseSensitivitySlider->SetValue(PC->GetMouseSensitivity());
		MouseSensitivitySlider->OnValueChanged.AddUniqueDynamic(this, &USensitivitySettingsWidget::HandleMouseSensitivityChanged);
		MouseSensitivitySlider->OnMouseCaptureEnd.AddUniqueDynamic(this, &USensitivitySettingsWidget::HandleSliderReleased);
	}
	if (ScopeSensitivitySlider)
	{
		ScopeSensitivitySlider->SetMinValue(PC->ScopeSensitivityRange.X);
		ScopeSensitivitySlider->SetMaxValue(PC->ScopeSensitivityRange.Y);
		ScopeSensitivitySlider->SetStepSize(0.01f);
		ScopeSensitivitySlider->SetValue(PC->GetScopeSensitivityMultiplier());
		ScopeSensitivitySlider->OnValueChanged.AddUniqueDynamic(this, &USensitivitySettingsWidget::HandleScopeSensitivityChanged);
		ScopeSensitivitySlider->OnMouseCaptureEnd.AddUniqueDynamic(this, &USensitivitySettingsWidget::HandleSliderReleased);
	}
	if (AimModeButton)
	{
		AimModeButton->OnClicked.AddUniqueDynamic(this, &USensitivitySettingsWidget::HandleAimModeClicked);
	}

	RefreshTexts();
}

void USensitivitySettingsWidget::HandleAimModeClicked()
{
	// 「押しているあいだ」⇔「切りかえ」を入れかえて、すぐ保存する
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->SetToggleAim(!PC->IsToggleAim());
		PC->SaveSettings();
	}
	RefreshTexts();
}

void USensitivitySettingsWidget::NativeDestruct()
{
	// 画面が閉じるとき(準備OK のあと、カウントダウンが始まったときなど)にも保存しておく
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->SaveSettings();
	}
	Super::NativeDestruct();
}

void USensitivitySettingsWidget::HandleMouseSensitivityChanged(float Value)
{
	// 動かしたらすぐに感度を変える(マウスのボタンを押して、すぐに試せる)
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->SetMouseSensitivity(Value);
	}
	RefreshTexts();
}

void USensitivitySettingsWidget::HandleScopeSensitivityChanged(float Value)
{
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->SetScopeSensitivityMultiplier(Value);
	}
	RefreshTexts();
}

void USensitivitySettingsWidget::HandleSliderReleased()
{
	// 動かしているあいだに毎回ファイルに書くと重いので、はなしたときに 1 回だけ保存する
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->SaveSettings();
	}
}

void USensitivitySettingsWidget::RefreshTexts()
{
	const AFPSPlayerController* PC = GetFPSPlayerController();
	if (!PC)
	{
		return;
	}

	// 小数点以下 2 けたで表示する(例:1.00 / 0.90 倍)
	if (MouseSensitivityText)
	{
		MouseSensitivityText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), PC->GetMouseSensitivity())));
	}
	if (ScopeSensitivityText)
	{
		ScopeSensitivityText->SetText(FText::FromString(FString::Printf(TEXT("%.2f 倍"), PC->GetScopeSensitivityMultiplier())));
	}
	if (AimModeText)
	{
		AimModeText->SetText(FText::FromString(PC->IsToggleAim()
			? TEXT("スコープ:1回押すと切りかえ")
			: TEXT("スコープ:押しているあいだ")));
	}
}
