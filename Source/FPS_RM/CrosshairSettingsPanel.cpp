// CrosshairSettingsPanel.cpp

#include "CrosshairSettingsPanel.h"
#include "FPSUIHelpers.h"
#include "FPSPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	constexpr float PreviewSize = 130.0f;		// 見本の四角の大きさ
	constexpr float RowLabelWidth = 110.0f;		// 「種類」「色」などの名前の横の長さ
	constexpr float SizeSliderWidth = 260.0f;	// 大きさのスライダーの横の長さ

	const FLinearColor SelectedButtonColor(0.3f, 0.75f, 1.0f);	// 選ばれているボタンの色
	const FLinearColor NormalButtonColor(1.0f, 1.0f, 1.0f);		// ふつうのボタンの色

	/** 横に並べる箱に、すき間付きで足す */
	UHorizontalBoxSlot* AddToRow(UHorizontalBox* Row, UWidget* Widget, float RightPadding)
	{
		UHorizontalBoxSlot* NewSlot = Row->AddChildToHorizontalBox(Widget);
		if (NewSlot)
		{
			NewSlot->SetPadding(FMargin(0.0f, 0.0f, RightPadding, 0.0f));
			NewSlot->SetVerticalAlignment(VAlign_Center);
		}
		return NewSlot;
	}
}

// ========== 番号付きのボタン ==========

void UFPSChoiceButton::Setup(int32 InIndex, TFunction<void(int32)> InOnChosen)
{
	Index = InIndex;
	OnChosen = MoveTemp(InOnChosen);
	OnClicked.AddUniqueDynamic(this, &UFPSChoiceButton::HandleClicked);
}

void UFPSChoiceButton::HandleClicked()
{
	if (OnChosen)
	{
		OnChosen(Index);
	}
}

// ========== 照準の設定の部品 ==========

TSharedRef<SWidget> UCrosshairSettingsPanel::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	// 形: Horizontal Box
	//   ├ 見本(灰色の四角の中に照準)
	//   └ Vertical Box(種類・色・大きさ・ふち)
	UHorizontalBox* Root = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	WidgetTree->RootWidget = Root;

	// --- 見本 ---
	{
		USizeBox* PreviewBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PreviewBox->SetWidthOverride(PreviewSize);
		PreviewBox->SetHeightOverride(PreviewSize);

		// 背景は、明るい所と暗い所の両方で見え方がわかるように、上半分を明るく、下半分を暗くする
		UVerticalBox* Halves = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const FLinearColor HalfColors[] = { FLinearColor(0.55f, 0.6f, 0.65f), FLinearColor(0.08f, 0.08f, 0.1f) };
		for (const FLinearColor& HalfColor : HalfColors)
		{
			UBorder* Half = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Half->SetBrushColor(HalfColor);
			if (UVerticalBoxSlot* HalfSlot = Halves->AddChildToVerticalBox(Half))
			{
				HalfSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}

		// 灰色のわく
		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Frame->SetBrushColor(FLinearColor(0.3f, 0.3f, 0.3f));
		Frame->SetPadding(FMargin(2.0f));
		PreviewBox->SetContent(Frame);

		// 見本の照準(bAlwaysVisible = スコープ中などでも隠さない)。四角のまん中(明るい所と暗い所のさかい目)に描かれる
		UCrosshairWidget* Preview = WidgetTree->ConstructWidget<UCrosshairWidget>(UCrosshairWidget::StaticClass());
		Preview->bAlwaysVisible = true;

		// 背景(上と下)の上に照準を重ねる。Overlay = 中身を同じ場所に重ねる箱
		UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		if (UOverlaySlot* HalvesSlot = Layers->AddChildToOverlay(Halves))
		{
			HalvesSlot->SetHorizontalAlignment(HAlign_Fill);
			HalvesSlot->SetVerticalAlignment(VAlign_Fill);
		}
		if (UOverlaySlot* PreviewSlot = Layers->AddChildToOverlay(Preview))
		{
			PreviewSlot->SetHorizontalAlignment(HAlign_Fill);
			PreviewSlot->SetVerticalAlignment(VAlign_Fill);
		}
		Frame->SetContent(Layers);

		if (UHorizontalBoxSlot* PreviewSlot = AddToRow(Root, PreviewBox, 20.0f))
		{
			PreviewSlot->SetVerticalAlignment(VAlign_Top);
		}
	}

	// --- 右側の項目 ---
	UVerticalBox* Items = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddToRow(Root, Items, 0.0f);

	// 種類のボタン(3 つ)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		TWeakObjectPtr<UCrosshairSettingsPanel> WeakThis(this);
		for (int32 i = 0; i < static_cast<int32>(ECrosshairType::Count); ++i)
		{
			UFPSChoiceButton* Button = WidgetTree->ConstructWidget<UFPSChoiceButton>(UFPSChoiceButton::StaticClass());
			Button->SetContent(FPSUI::MakeText(WidgetTree, UCrosshairWidget::GetTypeName(static_cast<ECrosshairType>(i)),
				16, FLinearColor(0.05f, 0.05f, 0.05f), ETextJustify::Center));
			Button->Setup(i, [WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->HandleTypeChosen(Index); } });
			TypeButtons.Add(Button);
			AddToRow(Row, Button, 8.0f);
		}
		AddLabeledRow(Items, TEXT("種類"), Row);
	}

	// 色のボタン(色の数だけ)。まわりの白いわくで、選ばれている色がわかる
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		TWeakObjectPtr<UCrosshairSettingsPanel> WeakThis(this);
		for (int32 i = 0; i < UCrosshairWidget::GetColorCount(); ++i)
		{
			const FLinearColor Color = UCrosshairWidget::GetColor(i);

			// ボタンの見た目を、その色の四角にする(マウスを乗せると少し暗く、押すともっと暗く)
			FButtonStyle Style;
			Style.SetNormal(FSlateColorBrush(Color));
			Style.SetHovered(FSlateColorBrush(Color * 0.8f));
			Style.SetPressed(FSlateColorBrush(Color * 0.6f));
			Style.SetNormalPadding(FMargin(0.0f));
			Style.SetPressedPadding(FMargin(0.0f));

			UFPSChoiceButton* Button = WidgetTree->ConstructWidget<UFPSChoiceButton>(UFPSChoiceButton::StaticClass());
			Button->SetStyle(Style);
			USizeBox* Swatch = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			Swatch->SetWidthOverride(34.0f);
			Swatch->SetHeightOverride(24.0f);
			Button->SetContent(Swatch);
			Button->Setup(i, [WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->HandleColorChosen(Index); } });
			ColorButtons.Add(Button);

			UBorder* ColorFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			ColorFrame->SetPadding(FMargin(3.0f));
			ColorFrame->SetContent(Button);
			ColorFrames.Add(ColorFrame);
			AddToRow(Row, ColorFrame, 6.0f);
		}
		ColorNameText = FPSUI::MakeText(WidgetTree, TEXT(""), 18, FLinearColor(1.0f, 0.85f, 0.4f));
		AddToRow(Row, ColorNameText, 0.0f);
		AddLabeledRow(Items, TEXT("色"), Row);
	}

	// 大きさのスライダー
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
		const FVector2D SizeRange = PC ? PC->CrosshairSizeRange : FVector2D(0.5, 3.0);

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		SizeSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
		SizeSlider->SetMinValue(SizeRange.X);
		SizeSlider->SetMaxValue(SizeRange.Y);
		SizeSlider->SetStepSize(0.05f);
		AddToRow(Row, FPSUI::WrapWidth(WidgetTree, SizeSlider, SizeSliderWidth), 12.0f);
		SizeValueText = FPSUI::MakeText(WidgetTree, TEXT(""), 18, FLinearColor(1.0f, 0.85f, 0.4f));
		AddToRow(Row, SizeValueText, 0.0f);
		AddLabeledRow(Items, TEXT("大きさ"), Row);
	}

	// 黒いふち(押すたびに あり / なし)
	{
		UTextBlock* Label = nullptr;
		OutlineButton = FPSUI::MakeButton(WidgetTree, TEXT(""), 16, Label);
		OutlineLabel = Label;
		AddLabeledRow(Items, TEXT("黒いふち"), FPSUI::WrapWidth(WidgetTree, OutlineButton, 140.0f));
	}

	return Super::RebuildWidget();
}

void UCrosshairSettingsPanel::AddLabeledRow(UVerticalBox* Into, const FString& Label, UWidget* Content)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	AddToRow(Row, FPSUI::WrapWidth(WidgetTree, FPSUI::MakeText(WidgetTree, Label, 18, FLinearColor::White), RowLabelWidth), 8.0f);
	AddToRow(Row, Content, 0.0f);
	if (UVerticalBoxSlot* RowSlot = Into->AddChildToVerticalBox(Row))
	{
		RowSlot->SetPadding(FMargin(0.0f, 4.0f));
	}
}

void UCrosshairSettingsPanel::NativeConstruct()
{
	Super::NativeConstruct();

	if (SizeSlider)
	{
		SizeSlider->OnValueChanged.AddUniqueDynamic(this, &UCrosshairSettingsPanel::HandleSizeChanged);
		SizeSlider->OnMouseCaptureEnd.AddUniqueDynamic(this, &UCrosshairSettingsPanel::HandleSizeReleased);
	}
	if (OutlineButton)
	{
		OutlineButton->OnClicked.AddUniqueDynamic(this, &UCrosshairSettingsPanel::HandleOutlineClicked);
	}

	bHasShownSettings = false;
	RefreshWidgets();
}

void UCrosshairSettingsPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 設定画面と準備画面の両方に出ているときなど、ほかの所で変わったら、表示を合わせる
	const FCrosshairSettings Current = GetCurrentSettings();
	if (!bHasShownSettings || Current.Type != ShownSettings.Type || Current.ColorIndex != ShownSettings.ColorIndex
		|| !FMath::IsNearlyEqual(Current.Size, ShownSettings.Size) || Current.bOutline != ShownSettings.bOutline)
	{
		RefreshWidgets();
	}
}

FCrosshairSettings UCrosshairSettingsPanel::GetCurrentSettings() const
{
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	return PC ? PC->GetCrosshairSettings() : FCrosshairSettings();
}

void UCrosshairSettingsPanel::ApplySettings(const FCrosshairSettings& NewSettings, bool bSave)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetCrosshairSettings(NewSettings);
		if (bSave)
		{
			PC->SaveSettings();
		}
	}
	RefreshWidgets();
}

void UCrosshairSettingsPanel::RefreshWidgets()
{
	const FCrosshairSettings Current = GetCurrentSettings();
	ShownSettings = Current;
	bHasShownSettings = true;

	// 種類:選ばれているボタンを青くする
	for (UFPSChoiceButton* Button : TypeButtons)
	{
		if (Button)
		{
			const bool bSelected = Button->GetIndex() == static_cast<int32>(Current.Type);
			Button->SetBackgroundColor(bSelected ? SelectedButtonColor : NormalButtonColor);
		}
	}

	// 色:選ばれている色のわくを白くする(ほかは透明)
	for (int32 i = 0; i < ColorFrames.Num(); ++i)
	{
		if (ColorFrames[i])
		{
			ColorFrames[i]->SetBrushColor(i == Current.ColorIndex ? FLinearColor::White : FLinearColor::Transparent);
		}
	}
	if (ColorNameText)
	{
		ColorNameText->SetText(FText::FromString(UCrosshairWidget::GetColorName(Current.ColorIndex)));
	}

	// 大きさ(スライダーを動かしている最中は、スライダーはさわらない)
	if (SizeSlider && !SizeSlider->HasMouseCapture())
	{
		SizeSlider->SetValue(Current.Size);
	}
	if (SizeValueText)
	{
		SizeValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2f 倍"), Current.Size)));
	}

	// 黒いふち
	if (OutlineLabel)
	{
		OutlineLabel->SetText(FText::FromString(Current.bOutline ? TEXT("あり") : TEXT("なし")));
	}
}

void UCrosshairSettingsPanel::HandleTypeChosen(int32 Index)
{
	FCrosshairSettings NewSettings = GetCurrentSettings();
	NewSettings.Type = static_cast<ECrosshairType>(Index);
	ApplySettings(NewSettings, true);
}

void UCrosshairSettingsPanel::HandleColorChosen(int32 Index)
{
	FCrosshairSettings NewSettings = GetCurrentSettings();
	NewSettings.ColorIndex = Index;
	ApplySettings(NewSettings, true);
}

void UCrosshairSettingsPanel::HandleSizeChanged(float Value)
{
	FCrosshairSettings NewSettings = GetCurrentSettings();
	NewSettings.Size = Value;
	ApplySettings(NewSettings, false);   // 動かしている最中は保存しない(手をはなしたときに保存)
}

void UCrosshairSettingsPanel::HandleSizeReleased()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SaveSettings();
	}
}

void UCrosshairSettingsPanel::HandleOutlineClicked()
{
	FCrosshairSettings NewSettings = GetCurrentSettings();
	NewSettings.bOutline = !NewSettings.bOutline;
	ApplySettings(NewSettings, true);
}
