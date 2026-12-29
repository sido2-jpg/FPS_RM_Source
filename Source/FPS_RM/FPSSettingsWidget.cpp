// FPSSettingsWidget.cpp

#include "FPSSettingsWidget.h"
#include "FPSUIHelpers.h"
#include "FPSCredits.h"
#include "FPSPlayerController.h"
#include "FPSRoundGameState.h"
#include "FPSSound.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "CrosshairSettingsPanel.h"

namespace
{
	// 行の名前の横の長さ・スライダーの横の長さ・値の横の長さ
	// (長い名前が 2 行に折り返さない幅)
	constexpr float LabelWidth = 480.0f;
	constexpr float SliderWidth = 330.0f;
	constexpr float ValueWidth = 100.0f;

	// 画面の中身の大きさ(これより項目が多くなったら、ホイールでスクロール)
	// (「画面モード」の「ウィンドウ」のボタンが右で切れない幅)
	constexpr float PanelWidth = 1100.0f;
	constexpr float ScrollHeight = 600.0f;

	/** 縦に並べる箱に、すき間付きで足す */
	UVerticalBoxSlot* AddRow(UVerticalBox* Into, UWidget* Widget, const FMargin& Padding, EHorizontalAlignment HAlign = HAlign_Left)
	{
		UVerticalBoxSlot* RowSlot = Into->AddChildToVerticalBox(Widget);
		if (RowSlot)
		{
			RowSlot->SetPadding(Padding);
			RowSlot->SetHorizontalAlignment(HAlign);
		}
		return RowSlot;
	}

	/** 0〜1 の音量を「80%」の形にする */
	FText PercentText(float Value)
	{
		return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.0f)));
	}

	/** 感度を「1.00」の形にする */
	FText SensitivityText(float Value)
	{
		return FText::FromString(FString::Printf(TEXT("%.2f"), Value));
	}

	/** 画面のゆれの強さを「オフ」「50%(弱め)」「100%(ふつう)」「150%(強め)」の形にする */
	FText ScreenShakeText(float Value)
	{
		const int32 Percent = FMath::RoundToInt(Value * 100.0f);
		if (Percent <= 0) {
			return FText::FromString(TEXT("オフ"));
		}
		FString Label;
		if (Percent < 100) {
			Label = TEXT("弱め");
		}
		else if (Percent == 100) {
			Label = TEXT("ふつう");
		}
		else {
			Label = TEXT("強め");
		}
		FString Result;
		Result = FString::FromInt(Percent) + TEXT("%(") + Label + TEXT(")");
		return FText::FromString(Result);
	}

	// ===== 画面の設定の選びかた =====

	/** フレームレートの上限のボタン(0 = 無制限) */
	const float FrameRateOptions[] = { 60.0f, 120.0f, 144.0f, 165.0f, 240.0f, 0.0f };

	/** 画面モードのボタン */
	const EWindowMode::Type WindowModeOptions[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };

	/** UE の画面の設定(画質・フレームレート・画面モード。GameUserSettings.ini に保存される) */
	UGameUserSettings* GetUserSettings()
	{
		return GEngine ? GEngine->GetGameUserSettings() : nullptr;
	}
}

void UFPSSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// キーボードの入力を受け取れるようにする(Esc で閉じるため)。画面を作る前に決める
	SetIsFocusable(true);
}

TSharedRef<SWidget> UFPSSettingsWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	// 画面の形:
	//   Border(画面いっぱいの黒。少しうしろが見える。中身はまん中)
	//   └ SizeBox(横の長さ)└ Vertical Box
	//      ├ 「設定」・「Esc で閉じる」・カウントダウンの表示
	//      ├ SizeBox(高さ)└ ScrollBox(ホイールでスクロール)└ Vertical Box(項目)
	//      └ ボタン(カウントダウン停止 / 閉じる)
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Background->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	Background->SetHorizontalAlignment(HAlign_Center);
	Background->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Background;

	USizeBox* PanelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	PanelSize->SetWidthOverride(PanelWidth);
	Background->SetContent(PanelSize);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	PanelSize->SetContent(Column);

	// --- タイトル ---
	// (文字は、下の SetShowingCredits が入れる。クレジットを見せているときは変わるため)
	TitleText = FPSUI::MakeText(WidgetTree, TEXT(""), 40, FLinearColor::White, ETextJustify::Center);
	AddRow(Column, TitleText, FMargin(0.0f, 0.0f, 0.0f, 2.0f), HAlign_Center);
	HintText = FPSUI::MakeText(WidgetTree, TEXT(""), 15, FLinearColor(0.6f, 0.6f, 0.6f), ETextJustify::Center);
	AddRow(Column, HintText, FMargin(0.0f, 0.0f, 0.0f, 4.0f), HAlign_Center);
	StatusText = FPSUI::MakeText(WidgetTree, TEXT(""), 18, FLinearColor(1.0f, 0.85f, 0.4f), ETextJustify::Center);
	AddRow(Column, StatusText, FMargin(0.0f, 0.0f, 0.0f, 12.0f), HAlign_Center);

	// --- 項目(ホイールでスクロール) ---
	USizeBox* ScrollSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ScrollSize->SetMaxDesiredHeight(ScrollHeight);
	ScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	ScrollSize->SetContent(ScrollBox);
	AddRow(Column, ScrollSize, FMargin(0.0f, 0.0f, 0.0f, 16.0f), HAlign_Fill);
	SettingsArea = ScrollSize;

	// --- クレジット(設定の項目と同じ場所に出る。ふだんは隠れている) ---
	CreditsArea = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	CreditsArea->SetMaxDesiredHeight(ScrollHeight);
	UScrollBox* CreditsScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	CreditsArea->SetContent(CreditsScroll);
	UVerticalBox* CreditsList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	CreditsScroll->AddChild(CreditsList);
	BuildCredits(CreditsList);
	AddRow(Column, CreditsArea, FMargin(0.0f, 0.0f, 0.0f, 16.0f), HAlign_Fill);

	UVerticalBox* Items = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	ScrollBox->AddChild(Items);

	// ===== 操作 =====
	AddSectionTitle(Items, TEXT("操作"));
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const FVector2D MouseRange = PC ? PC->MouseSensitivityRange : FVector2D(0.1, 3.0);
	const FVector2D ScopeRange = PC ? PC->ScopeSensitivityRange : FVector2D(0.1, 2.0);
	MouseSensitivityValue = AddSliderRow(Items, TEXT("マウス感度"), MouseRange.X, MouseRange.Y, 0.01f, MouseSensitivitySlider);
	ScopeSensitivityValue = AddSliderRow(Items, TEXT("スコープ感度(マウス感度の何倍か)"), ScopeRange.X, ScopeRange.Y, 0.01f, ScopeSensitivitySlider);

	// スコープの操作(押すたびに切りかわるボタン)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree,
			FPSUI::MakeText(WidgetTree, TEXT("スコープの操作"), 20, FLinearColor::White), LabelWidth)))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
			LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));   // スライダーの行とそろえる
		}
		UTextBlock* Label = nullptr;
		AimModeButton = FPSUI::MakeButton(WidgetTree, TEXT(""), 18, Label);
		AimModeLabel = Label;
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, AimModeButton, SliderWidth));
		AddRow(Items, Row, FMargin(12.0f, 6.0f));
	}

	// 操作の表示(押すたびに「表示する / 表示しない」が切りかわるボタン。上のスコープの操作と同じ形)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree,
			FPSUI::MakeText(WidgetTree, TEXT("操作の表示(右下)"), 20, FLinearColor::White), LabelWidth)))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
			LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		}
		UTextBlock* Label = nullptr;
		ControlHintsButton = FPSUI::MakeButton(WidgetTree, TEXT(""), 18, Label);
		ControlHintsLabel = Label;
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, ControlHintsButton, SliderWidth));
		AddRow(Items, Row, FMargin(12.0f, 6.0f));
	}

	// ===== 照準 =====
	// (種類・色・大きさ・黒いふち。準備画面にも同じ部品がある)
	AddSectionTitle(Items, TEXT("照準"));
	AddRow(Items, WidgetTree->ConstructWidget<UCrosshairSettingsPanel>(UCrosshairSettingsPanel::StaticClass()), FMargin(12.0f, 6.0f));

	// ===== 画面 =====
	AddSectionTitle(Items, TEXT("画面"));
	const FVector2D FovRange = PC ? PC->FieldOfViewRange : FVector2D(80.0, 110.0);
	FieldOfViewValue = AddSliderRow(Items, TEXT("視野角(大きいほど広く見える)"), FovRange.X, FovRange.Y, 1.0f, FieldOfViewSlider);

	// 明るさ(1.0 = マップのまま。自分の画面だけ明るくなる)
	const FVector2D BrightnessRange = PC ? PC->BrightnessRange : FVector2D(0.5, 2.0);
	BrightnessSliderValue = AddSliderRow(Items, TEXT("明るさ(暗い所が見やすくなる)"), BrightnessRange.X, BrightnessRange.Y, 0.01f, BrightnessSlider);

	// 画面のゆれ(0 = ゆれない・1.0 = ふつう。最初は 0)
	const FVector2D ShakeRange = PC ? PC->ScreenShakeRange : FVector2D(0.0, 1.5);
	ScreenShakeValue = AddSliderRow(Items, TEXT("画面のゆれ(剣を振ったときなど。酔う人は 0)"), ShakeRange.X, ShakeRange.Y, 0.05f, ScreenShakeSlider);
	{
		TWeakObjectPtr<UFPSSettingsWidget> WeakThis(this);
		AddChoiceRow(Items, TEXT("画質(重いときは下げる)"), { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("最高") }, QualityButtons,
			[WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->HandleQualityChosen(Index); } });

		TArray<FString> FrameRateNames;
		for (const float Rate : FrameRateOptions)
		{
			FrameRateNames.Add(Rate > 0.0f ? FString::Printf(TEXT("%d"), FMath::RoundToInt(Rate)) : FString(TEXT("無制限")));
		}
		AddChoiceRow(Items, TEXT("フレームレートの上限"), FrameRateNames, FrameRateButtons,
			[WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->HandleFrameRateChosen(Index); } });

		const FString WindowLabel = GIsEditor ? TEXT("画面モード(エディタのテスト中は変わらない)") : TEXT("画面モード");
		AddChoiceRow(Items, WindowLabel, { TEXT("フルスクリーン"), TEXT("ボーダーレス"), TEXT("ウィンドウ") }, WindowModeButtons,
			[WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->HandleWindowModeChosen(Index); } });
	}

	// ===== 音量 =====
	// (BGM などを足すときは、ここに AddSliderRow を 1 行足して、FPSSound.h の EFPSSoundCategory にも足す)
	AddSectionTitle(Items, TEXT("音量"));
	MasterVolumeValue = AddSliderRow(Items, TEXT("全体(マスターボリューム)"), 0.0f, 1.0f, 0.01f, MasterVolumeSlider);
	WeaponVolumeValue = AddSliderRow(Items, TEXT("銃声(リロード・チャージもふくむ)"), 0.0f, 1.0f, 0.01f, WeaponVolumeSlider);
	FootstepVolumeValue = AddSliderRow(Items, TEXT("足音"), 0.0f, 1.0f, 0.01f, FootstepVolumeSlider);
	OwnFootstepVolumeValue = AddSliderRow(Items, TEXT("自分の足音(ほかの人の足音の何%か)"), 0.0f, 1.0f, 0.01f, OwnFootstepVolumeSlider);
	FeedbackVolumeValue = AddSliderRow(Items, TEXT("効果音(当てた音・撃たれた音)"), 0.0f, 1.0f, 0.01f, FeedbackVolumeSlider);

	// --- ボタン(カウントダウン停止 / クレジット / 閉じる) ---
	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* PauseText = nullptr;
	PauseButton = FPSUI::MakeButton(WidgetTree, TEXT("カウントダウン停止"), 20, PauseText);
	PauseLabel = PauseText;
	if (UHorizontalBoxSlot* PauseSlot = Buttons->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, PauseButton, 300.0f)))
	{
		PauseSlot->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 0.0f));
	}
	UTextBlock* CreditsText = nullptr;
	CreditsButton = FPSUI::MakeButton(WidgetTree, TEXT(""), 20, CreditsText);
	CreditsLabel = CreditsText;
	if (UHorizontalBoxSlot* CreditsSlot = Buttons->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, CreditsButton, 200.0f)))
	{
		CreditsSlot->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 0.0f));
	}
	UTextBlock* CloseText = nullptr;
	CloseButton = FPSUI::MakeButton(WidgetTree, TEXT("閉じる"), 20, CloseText);
	Buttons->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, CloseButton, 200.0f));
	AddRow(Column, Buttons, FMargin(0.0f), HAlign_Center);

	SetShowingCredits(false);

	return Super::RebuildWidget();
}

void UFPSSettingsWidget::BuildCredits(UVerticalBox* Into)
{
	const TArray<FString> Lines = FPSCredits::MakeCreditLines(FPSCredits::GetAllEntries());
	for (const FString& Line : Lines)
	{
		if (Line.StartsWith(TEXT("■")))
		{
			AddSectionTitle(Into, Line);
			continue;
		}

		const bool bDetail = Line.StartsWith(TEXT(" "));
		UTextBlock* Text = FPSUI::MakeText(WidgetTree, Line, bDetail ? 14 : 18, bDetail ? FLinearColor(0.6f, 0.6f, 0.6f) : FLinearColor::White);
		Text->SetAutoWrapText(true);
		AddRow(Into, Text, FMargin(12.0f, bDetail ? 0.0f : 6.0f, 12.0f, 0.0f), HAlign_Fill);
	}

	// Unreal Engine の表記(クレジットのあるゲームでは書くきまり)
	AddSectionTitle(Into, TEXT("■ ゲームエンジン"));
	UTextBlock* EngineText = FPSUI::MakeText(WidgetTree,
		TEXT("FPS_RM uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.\n")
		TEXT("Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved."), 14, FLinearColor(0.6f, 0.6f, 0.6f));
	EngineText->SetAutoWrapText(true);
	AddRow(Into, EngineText, FMargin(12.0f, 6.0f), HAlign_Fill);
}

void UFPSSettingsWidget::SetShowingCredits(bool bShow)
{
	bShowingCredits = bShow;

	if (SettingsArea) { SettingsArea->SetVisibility(bShow ? ESlateVisibility::Collapsed : ESlateVisibility::Visible); }
	if (CreditsArea) { CreditsArea->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); }
	if (TitleText) { TitleText->SetText(FText::FromString(bShow ? TEXT("クレジット") : TEXT("設定"))); }
	if (CreditsLabel) { CreditsLabel->SetText(FText::FromString(bShow ? TEXT("設定にもどる") : TEXT("クレジット"))); }
	if (HintText)
	{
		const FString KeyName = GIsEditor ? TEXT("Esc(エディタのテスト中は F10)") : TEXT("Esc ");
		HintText->SetText(FText::FromString(KeyName + (bShow ? TEXT("で設定にもどる") : TEXT("で閉じる"))));
	}
}

void UFPSSettingsWidget::AddSectionTitle(UVerticalBox* Into, const FString& Title)
{
	AddRow(Into, FPSUI::MakeText(WidgetTree, Title, 24, FLinearColor(0.4f, 0.8f, 1.0f)), FMargin(0.0f, 12.0f, 0.0f, 4.0f));
}

UTextBlock* UFPSSettingsWidget::AddSliderRow(UVerticalBox* Into, const FString& Label, float MinValue, float MaxValue, float StepSize, TObjectPtr<USlider>& OutSlider)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	// 左:名前(列の幅に入りきらないときは折り返す。スライダーに重ならないように)
	UTextBlock* LabelText = FPSUI::MakeText(WidgetTree, Label, 20, FLinearColor::White);
	LabelText->SetAutoWrapText(true);
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, LabelText, LabelWidth)))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));   // 名前とスライダーのあいだを少しあける
	}

	// まん中:スライダー
	OutSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
	OutSlider->SetMinValue(MinValue);
	OutSlider->SetMaxValue(MaxValue);
	OutSlider->SetStepSize(StepSize);
	if (UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, OutSlider, SliderWidth)))
	{
		SliderSlot->SetVerticalAlignment(VAlign_Center);
	}
	AllSliders.Add(OutSlider);

	// 右:今の値
	UTextBlock* ValueText = FPSUI::MakeText(WidgetTree, TEXT(""), 20, FLinearColor(1.0f, 0.85f, 0.4f), ETextJustify::Right);
	Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, ValueText, ValueWidth));

	AddRow(Into, Row, FMargin(12.0f, 6.0f));
	return ValueText;
}

void UFPSSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	LoadValuesToWidgets();

	// スライダーとボタンをつなぐ
	if (MouseSensitivitySlider) { MouseSensitivitySlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleMouseSensitivityChanged); }
	if (ScopeSensitivitySlider) { ScopeSensitivitySlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleScopeSensitivityChanged); }
	if (MasterVolumeSlider) { MasterVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleMasterVolumeChanged); }
	if (WeaponVolumeSlider) { WeaponVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleWeaponVolumeChanged); }
	if (FootstepVolumeSlider) { FootstepVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleFootstepVolumeChanged); }
	if (FeedbackVolumeSlider) { FeedbackVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleFeedbackVolumeChanged); }
	if (OwnFootstepVolumeSlider) { OwnFootstepVolumeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleOwnFootstepVolumeChanged); }
	if (FieldOfViewSlider) { FieldOfViewSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleFieldOfViewChanged); }
	if (BrightnessSlider) { BrightnessSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleBrightnessSliderChanged); }
	if (ScreenShakeSlider) { ScreenShakeSlider->OnValueChanged.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleScreenShakeSliderChanged); }
	for (USlider* Slider : AllSliders)
	{
		if (Slider)
		{
			Slider->OnMouseCaptureEnd.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleSliderReleased);
		}
	}
	if (AimModeButton) { AimModeButton->OnClicked.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleAimModeClicked); }
	if (ControlHintsButton) { ControlHintsButton->OnClicked.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleControlHintsClicked); }
	if (PauseButton) { PauseButton->OnClicked.AddUniqueDynamic(this, &UFPSSettingsWidget::HandlePauseClicked); }
	if (CloseButton) { CloseButton->OnClicked.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleCloseClicked); }
	if (CreditsButton) { CreditsButton->OnClicked.AddUniqueDynamic(this, &UFPSSettingsWidget::HandleCreditsClicked); }
}

void UFPSSettingsWidget::NativeDestruct()
{
	// 閉じるときに、PC に保存する(次に起動したときも同じ設定)
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SaveSettings();
	}
	Super::NativeDestruct();
}

void UFPSSettingsWidget::LoadValuesToWidgets()
{
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	if (!PC)
	{
		return;
	}
	if (MouseSensitivitySlider) { MouseSensitivitySlider->SetValue(PC->GetMouseSensitivity()); }
	if (ScopeSensitivitySlider) { ScopeSensitivitySlider->SetValue(PC->GetScopeSensitivityMultiplier()); }
	if (MasterVolumeSlider) { MasterVolumeSlider->SetValue(FPSSound::GetMasterVolume()); }
	if (WeaponVolumeSlider) { WeaponVolumeSlider->SetValue(FPSSound::GetCategoryVolume(EFPSSoundCategory::Weapon)); }
	if (FootstepVolumeSlider) { FootstepVolumeSlider->SetValue(FPSSound::GetCategoryVolume(EFPSSoundCategory::Footstep)); }
	if (FeedbackVolumeSlider) { FeedbackVolumeSlider->SetValue(FPSSound::GetCategoryVolume(EFPSSoundCategory::Feedback)); }
	if (OwnFootstepVolumeSlider) { OwnFootstepVolumeSlider->SetValue(FPSSound::GetOwnFootstepVolume()); }
	if (FieldOfViewSlider) { FieldOfViewSlider->SetValue(PC->GetFieldOfView()); }
	if (BrightnessSlider) { BrightnessSlider->SetValue(PC->GetBrightness()); }
	if (ScreenShakeSlider) { ScreenShakeSlider->SetValue(PC->GetScreenShakeScale()); }
	RefreshValueTexts();
	RefreshDisplayChoices();
}

void UFPSSettingsWidget::RefreshValueTexts()
{
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	if (!PC)
	{
		return;
	}
	if (MouseSensitivityValue) { MouseSensitivityValue->SetText(SensitivityText(PC->GetMouseSensitivity())); }
	if (ScopeSensitivityValue) { ScopeSensitivityValue->SetText(SensitivityText(PC->GetScopeSensitivityMultiplier())); }
	if (AimModeLabel) { AimModeLabel->SetText(FText::FromString(PC->IsToggleAim() ? TEXT("1回押すと切りかえ") : TEXT("押しているあいだ"))); }
	if (ControlHintsLabel) { ControlHintsLabel->SetText(FText::FromString(PC->IsShowControlHints() ? TEXT("表示する") : TEXT("表示しない"))); }
	if (MasterVolumeValue) { MasterVolumeValue->SetText(PercentText(FPSSound::GetMasterVolume())); }
	if (WeaponVolumeValue) { WeaponVolumeValue->SetText(PercentText(FPSSound::GetCategoryVolume(EFPSSoundCategory::Weapon))); }
	if (FootstepVolumeValue) { FootstepVolumeValue->SetText(PercentText(FPSSound::GetCategoryVolume(EFPSSoundCategory::Footstep))); }
	if (FeedbackVolumeValue) { FeedbackVolumeValue->SetText(PercentText(FPSSound::GetCategoryVolume(EFPSSoundCategory::Feedback))); }
	if (OwnFootstepVolumeValue) { OwnFootstepVolumeValue->SetText(PercentText(FPSSound::GetOwnFootstepVolume())); }
	if (FieldOfViewValue) { FieldOfViewValue->SetText(FText::FromString(FString::Printf(TEXT("%d 度"), FMath::RoundToInt(PC->GetFieldOfView())))); }
	if (BrightnessSliderValue) { BrightnessSliderValue->SetText(PercentText(PC->GetBrightness())); }
	if (ScreenShakeValue) { ScreenShakeValue->SetText(ScreenShakeText(PC->GetScreenShakeScale())); }
}

// ===== どれか 1 つを選ぶボタン(画質など) =====

void UFPSSettingsWidget::AddChoiceRow(UVerticalBox* Into, const FString& Label, const TArray<FString>& Options,
	TArray<TObjectPtr<UFPSChoiceButton>>& OutButtons, TFunction<void(int32)> OnChosen)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	// 左:名前(スライダーの行とそろえる)
	UTextBlock* LabelText = FPSUI::MakeText(WidgetTree, Label, 20, FLinearColor::White);
	LabelText->SetAutoWrapText(true);
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, LabelText, LabelWidth)))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	// 右:ボタンを横に並べる
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		UFPSChoiceButton* Button = WidgetTree->ConstructWidget<UFPSChoiceButton>(UFPSChoiceButton::StaticClass());
		Button->SetContent(FPSUI::MakeText(WidgetTree, Options[i], 16, FLinearColor(0.05f, 0.05f, 0.05f), ETextJustify::Center));
		Button->Setup(i, OnChosen);
		OutButtons.Add(Button);
		if (UHorizontalBoxSlot* ButtonSlot = Row->AddChildToHorizontalBox(Button))
		{
			ButtonSlot->SetVerticalAlignment(VAlign_Center);
			ButtonSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}
	}

	AddRow(Into, Row, FMargin(12.0f, 6.0f));
}

void UFPSSettingsWidget::HighlightChoice(const TArray<TObjectPtr<UFPSChoiceButton>>& Buttons, int32 SelectedIndex)
{
	for (UFPSChoiceButton* Button : Buttons)
	{
		if (Button)
		{
			const bool bSelected = Button->GetIndex() == SelectedIndex;
			Button->SetBackgroundColor(bSelected ? FLinearColor(0.3f, 0.75f, 1.0f) : FLinearColor::White);
		}
	}
}

void UFPSSettingsWidget::RefreshDisplayChoices()
{
	const UGameUserSettings* UserSettings = GetUserSettings();
	if (!UserSettings)
	{
		return;
	}

	// 画質:0 = 低 〜 3 = 最高(細かく変えて、どれにも当てはまらないときは -1 = どれも光らない)
	HighlightChoice(QualityButtons, UserSettings->GetOverallScalabilityLevel());

	// フレームレートの上限:いちばん近いボタン
	const float CurrentRate = UserSettings->GetFrameRateLimit();
	int32 RateIndex = -1;
	for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(FrameRateOptions)); ++i)
	{
		if (FMath::IsNearlyEqual(FrameRateOptions[i], CurrentRate, 0.5f))
		{
			RateIndex = i;
		}
	}
	HighlightChoice(FrameRateButtons, RateIndex);

	// 画面モード
	int32 ModeIndex = -1;
	for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(WindowModeOptions)); ++i)
	{
		if (WindowModeOptions[i] == UserSettings->GetFullscreenMode())
		{
			ModeIndex = i;
		}
	}
	HighlightChoice(WindowModeButtons, ModeIndex);
}

void UFPSSettingsWidget::HandleQualityChosen(int32 Index)
{
	if (UGameUserSettings* UserSettings = GetUserSettings())
	{
		// 影・草・遠くの見え方・光の反射などを、まとめて変える
		UserSettings->SetOverallScalabilityLevel(Index);
		UserSettings->ApplyNonResolutionSettings();
		UserSettings->SaveSettings();
	}
	RefreshDisplayChoices();
}

void UFPSSettingsWidget::HandleFrameRateChosen(int32 Index)
{
	if (UGameUserSettings* UserSettings = GetUserSettings())
	{
		if (Index >= 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(FrameRateOptions)))
		{
			UserSettings->SetFrameRateLimit(FrameRateOptions[Index]);
			UserSettings->ApplyNonResolutionSettings();
			UserSettings->SaveSettings();
		}
	}
	RefreshDisplayChoices();
}

void UFPSSettingsWidget::HandleWindowModeChosen(int32 Index)
{
	UGameUserSettings* UserSettings = GetUserSettings();
	if (!UserSettings || Index < 0 || Index >= static_cast<int32>(UE_ARRAY_COUNT(WindowModeOptions)))
	{
		return;
	}

	const EWindowMode::Type NewMode = WindowModeOptions[Index];
	UserSettings->SetFullscreenMode(NewMode);

	// 画面の大きさ:フルスクリーンならモニターと同じ大きさ。ウィンドウなら、モニターの 3/4 の大きさ
	const FIntPoint Desktop = UserSettings->GetDesktopResolution();
	if (NewMode == EWindowMode::Windowed)
	{
		UserSettings->SetScreenResolution(FIntPoint(Desktop.X * 3 / 4, Desktop.Y * 3 / 4));
	}
	else
	{
		UserSettings->SetScreenResolution(Desktop);
	}

	// エディタのテスト中に変えると、エディタのウィンドウがおかしくなることがあるので、保存だけする
	if (!GIsEditor)
	{
		UserSettings->ApplyResolutionSettings(false);
	}
	UserSettings->SaveSettings();
	RefreshDisplayChoices();
}

void UFPSSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const bool bPreRound = RoundState && RoundState->Phase == ERoundPhase::PreRound;

	// カウントダウン停止ボタンは、ラウンド開始前だけ出す
	if (PauseButton)
	{
		PauseButton->SetVisibility(bPreRound ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (PauseLabel && PC)
	{
		PauseLabel->SetText(FText::FromString(PC->IsCountdownPausedByMe() ? TEXT("カウントダウン再開") : TEXT("カウントダウン停止")));
	}

	// 上の黄色い文字:ラウンド開始前なら、残り時間(止まっていれば、止めている人)
	if (StatusText)
	{
		StatusText->SetText((bPreRound && RoundState) ? RoundState->GetStatusText(PC) : FText::GetEmpty());
	}
}

FReply UFPSSettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || (GIsEditor && Key == EKeys::F10))
	{
		if (bShowingCredits)
		{
			SetShowingCredits(false);
			return FReply::Handled();
		}
		HandleCloseClicked();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// ===== スライダー・ボタン =====

void UFPSSettingsWidget::HandleMouseSensitivityChanged(float Value)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetMouseSensitivity(Value);
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleScopeSensitivityChanged(float Value)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetScopeSensitivityMultiplier(Value);
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleMasterVolumeChanged(float Value)
{
	FPSSound::SetMasterVolume(Value);
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleWeaponVolumeChanged(float Value)
{
	FPSSound::SetCategoryVolume(EFPSSoundCategory::Weapon, Value);
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleFootstepVolumeChanged(float Value)
{
	FPSSound::SetCategoryVolume(EFPSSoundCategory::Footstep, Value);
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleFeedbackVolumeChanged(float Value)
{
	FPSSound::SetCategoryVolume(EFPSSoundCategory::Feedback, Value);
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleOwnFootstepVolumeChanged(float Value)
{
	FPSSound::SetOwnFootstepVolume(Value);
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleFieldOfViewChanged(float Value)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetFieldOfView(Value);   // カメラは毎フレームこの値を読むので、すぐに変わる
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleBrightnessSliderChanged(float Value)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetBrightness(Value);
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleScreenShakeSliderChanged(float Value)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetScreenShakeScale(Value);
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleSliderReleased()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SaveSettings();
	}
}

void UFPSSettingsWidget::HandleAimModeClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetToggleAim(!PC->IsToggleAim());
		PC->SaveSettings();
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandleControlHintsClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetShowControlHints(!PC->IsShowControlHints());
		PC->SaveSettings();
	}
	RefreshValueTexts();
}

void UFPSSettingsWidget::HandlePauseClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->ToggleCountdownPause();
	}
}

void UFPSSettingsWidget::HandleCreditsClicked()
{
	SetShowingCredits(!bShowingCredits);
}

void UFPSSettingsWidget::HandleCloseClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->CloseSettings();
	}
}
