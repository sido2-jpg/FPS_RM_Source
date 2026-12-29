// ReadyScreenWidget.cpp

#include "ReadyScreenWidget.h"
#include "FPSPlayerController.h"
#include "FPSRoundGameState.h"
#include "FPSUIHelpers.h"
#include "CrosshairSettingsPanel.h"
#include "Engine/World.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

void UReadyScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (bAddedExtraWidgets || !WidgetTree)
	{
		return;
	}
	bAddedExtraWidgets = true;

	// 足す部品:見出し「照準」・照準の設定・「設定(Esc)」ボタン
	UTextBlock* Title = FPSUI::MakeText(WidgetTree, TEXT("照準"), 22, FLinearColor(0.4f, 0.8f, 1.0f));
	UCrosshairSettingsPanel* CrosshairPanel = WidgetTree->ConstructWidget<UCrosshairSettingsPanel>(UCrosshairSettingsPanel::StaticClass());
	UTextBlock* SettingsLabel = nullptr;
	const FString SettingsText = GIsEditor ? TEXT("設定(Esc / F10)") : TEXT("設定(Esc)");
	UButton* SettingsButton = FPSUI::MakeButton(WidgetTree, SettingsText, 18, SettingsLabel);
	SettingsButton->OnClicked.AddUniqueDynamic(this, &UReadyScreenWidget::HandleOpenSettingsClicked);

	// 準備OK ボタンが入っている Vertical Box を探す(ボタンから親をたどる)
	UWidget* ReadyButton = WidgetTree->FindWidget(TEXT("ReadyButton"));
	UVerticalBox* Column = nullptr;
	UWidget* ChildInColumn = ReadyButton;
	while (ChildInColumn)
	{
		UPanelWidget* Parent = ChildInColumn->GetParent();
		if (UVerticalBox* ParentColumn = Cast<UVerticalBox>(Parent))
		{
			Column = ParentColumn;
			break;
		}
		ChildInColumn = Parent;
	}

	if (Column)
	{
		// 準備OK ボタンの上に、順番に入れる
		int32 InsertIndex = Column->GetChildIndex(ChildInColumn);
		auto InsertRow = [Column, &InsertIndex](UWidget* Widget, const FMargin& RowPadding)
		{
			Column->InsertChildAt(InsertIndex++, Widget);
			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Widget->Slot))
			{
				RowSlot->SetPadding(RowPadding);
				RowSlot->SetHorizontalAlignment(HAlign_Center);
			}
		};
		InsertRow(Title, FMargin(0.0f, 16.0f, 0.0f, 4.0f));
		InsertRow(CrosshairPanel, FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		InsertRow(SettingsButton, FMargin(0.0f, 0.0f, 0.0f, 16.0f));
		return;
	}

	// Vertical Box が見つからないとき:いちばん外の Canvas Panel の、左下に置く
	if (UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(WidgetTree->RootWidget))
	{
		UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Box->AddChildToVerticalBox(Title);
		Box->AddChildToVerticalBox(CrosshairPanel);
		Box->AddChildToVerticalBox(SettingsButton);
		if (UCanvasPanelSlot* BoxSlot = RootCanvas->AddChildToCanvas(Box))
		{
			BoxSlot->SetAnchors(FAnchors(0.0f, 1.0f));
			BoxSlot->SetAlignment(FVector2D(0.0, 1.0));
			BoxSlot->SetPosition(FVector2D(40.0, -40.0));
			BoxSlot->SetAutoSize(true);
		}
	}
}

void UReadyScreenWidget::HandleOpenSettingsClicked()
{
	if (AFPSPlayerController* PC = GetFPSPlayerController())
	{
		PC->OpenSettings();
	}
}

void UReadyScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const AFPSPlayerController* PC = GetFPSPlayerController();

	// 視点を試しているあいだは、黒い背景ごと全部消す。それ以外は出す。
	// SelfHitTestInvisible = 「背景そのものはクリックを受け取らない(ゲームの画面に届く)。中のボタンやスライダーは押せる」
	if (ReadyContent)
	{
		const bool bTesting = PC && PC->IsTestingLook();
		ReadyContent->SetVisibility(bTesting ? ESlateVisibility::Hidden : ESlateVisibility::SelfHitTestInvisible);
	}

	// 「1対1  準備OK を押してください (0/1)」は、HUD のまん中の文字と同じものを出す
	if (LobbyStatusText)
	{
		const UWorld* World = GetWorld();
		const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
		LobbyStatusText->SetText(RoundState ? RoundState->GetStatusText(GetOwningPlayer()) : FText::GetEmpty());
	}
}
