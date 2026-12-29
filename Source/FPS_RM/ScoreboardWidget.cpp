// ScoreboardWidget.cpp

#include "ScoreboardWidget.h"
#include "FPSUIHelpers.h"
#include "FPSRoundGameState.h"
#include "FPSRoundGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/World.h"

TSharedRef<SWidget> UScoreboardWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (!WidgetTree->RootWidget)
	{
		// 画面いっぱいのうすい黒(うしろが見える)。中身はまん中
		UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		Background->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
		Background->SetHorizontalAlignment(HAlign_Center);
		Background->SetVerticalAlignment(VAlign_Center);
		WidgetTree->RootWidget = Background;

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Background->SetContent(Column);

		if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(
			FPSUI::MakeText(WidgetTree, TEXT("スコアボード"), 30, FLinearColor::White, ETextJustify::Center)))
		{
			TitleSlot->SetHorizontalAlignment(HAlign_Center);
			TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));
		}

		Table = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Column->AddChildToVerticalBox(Table);
	}
	return Super::RebuildWidget();
}

void UScoreboardWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// クリックは、うしろ(武器を選ぶ画面やゲーム)に通す
	SetVisibility(ESlateVisibility::HitTestInvisible);
	RefreshTable();
}

void UScoreboardWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	RefreshCountdown -= InDeltaTime;
	if (RefreshCountdown <= 0.0f)
	{
		RefreshTable();
	}
}

void UScoreboardWidget::RefreshTable()
{
	RefreshCountdown = 0.25f;
	if (!Table)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const APlayerController* PC = GetOwningPlayer();

	if (!RoundState)
	{
		return;
	}

	const int32 MyTeam = RoundState->GetViewerTeamId(PC);
	const int32 MyKey = PC ? AFPSRoundGameState::GetScoreKeyOfPlayerState(PC->PlayerState) : 0;

	// 中身が前回と同じなら、作り直さない(作り直すと一瞬文字が消えて、点滅して見えるため)
	const FString Signature = FPSUI::MakeScoreTableSignature(RoundState, MyTeam, MyKey);
	if (Signature == LastTableSignature)
	{
		return;
	}
	LastTableSignature = Signature;

	Table->ClearChildren();
	FPSUI::BuildScoreTable(WidgetTree, Table, RoundState, MyTeam, MyKey, false);
}
