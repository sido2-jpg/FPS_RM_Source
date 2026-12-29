// MatchResultWidget.cpp

#include "MatchResultWidget.h"
#include "FPSUIHelpers.h"
#include "FPSPlayerController.h"
#include "FPSPlayerState.h"
#include "FPSRoundGameState.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"

namespace
{
	/** 縦に並べる箱に、まん中そろえ・すき間付きで足す */
	void AddCentered(UVerticalBox* Into, UWidget* Widget, const FMargin& Padding)
	{
		if (UVerticalBoxSlot* RowSlot = Into->AddChildToVerticalBox(Widget))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Center);
			RowSlot->SetPadding(Padding);
		}
	}
}

TSharedRef<SWidget> UMatchResultWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (!WidgetTree->RootWidget)
	{
		// 画面いっぱいの黒(少しだけうしろが見える)。中身はまん中
		UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		Background->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
		Background->SetHorizontalAlignment(HAlign_Center);
		Background->SetVerticalAlignment(VAlign_Center);
		WidgetTree->RootWidget = Background;

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Background->SetContent(Column);

		// --- 勝利 / 敗北 ---
		ResultTitle = FPSUI::MakeText(WidgetTree, TEXT(""), 52, FLinearColor::White, ETextJustify::Center);
		AddCentered(Column, ResultTitle, FMargin(0.0f, 0.0f, 0.0f, 6.0f));

		// --- MVP ---
		MVPText = FPSUI::MakeText(WidgetTree, TEXT(""), 26, FLinearColor(1.0f, 0.8f, 0.25f), ETextJustify::Center);
		AddCentered(Column, MVPText, FMargin(0.0f, 0.0f, 0.0f, 20.0f));

		// --- 全員の戦績 ---
		Table = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		AddCentered(Column, Table, FMargin(0.0f, 0.0f, 0.0f, 24.0f));

		// --- ボタン(もう一度遊ぶ / やめる) ---
		UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* PlayLabel = nullptr;
		PlayAgainButton = FPSUI::MakeButton(WidgetTree, TEXT("もう一度遊ぶ"), 24, PlayLabel);
		PlayAgainLabel = PlayLabel;
		UTextBlock* QuitLabel = nullptr;
		QuitButton = FPSUI::MakeButton(WidgetTree, TEXT("やめる"), 24, QuitLabel);
		if (UHorizontalBoxSlot* PlaySlot = Buttons->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, PlayAgainButton, 280.0f)))
		{
			PlaySlot->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 0.0f));
		}
		Buttons->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, QuitButton, 200.0f));
		AddCentered(Column, Buttons, FMargin(0.0f, 0.0f, 0.0f, 12.0f));

		// --- 押した人数・残り時間 ---
		InfoText = FPSUI::MakeText(WidgetTree, TEXT(""), 18, FLinearColor(0.85f, 0.85f, 0.85f), ETextJustify::Center);
		AddCentered(Column, InfoText, FMargin(0.0f, 0.0f, 0.0f, 4.0f));

		// --- ホストへの注意(ホストの画面だけ) ---
		HostNoteText = FPSUI::MakeText(WidgetTree, TEXT("※ ホストが「やめる」を押すと、全員の試合が終わります"),
			15, FLinearColor(1.0f, 0.55f, 0.45f), ETextJustify::Center);
		AddCentered(Column, HostNoteText, FMargin(0.0f));
	}
	return Super::RebuildWidget();
}

void UMatchResultWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (PlayAgainButton)
	{
		PlayAgainButton->OnClicked.AddUniqueDynamic(this, &UMatchResultWidget::HandlePlayAgainClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &UMatchResultWidget::HandleQuitClicked);
	}

	// ホスト(サーバーもかねている PC)の画面だけ、注意を出す
	if (HostNoteText)
	{
		const UWorld* World = GetWorld();
		const bool bIsHost = World && World->GetNetMode() == NM_ListenServer;
		HostNoteText->SetVisibility(bIsHost ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	Refresh();
}

void UMatchResultWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	RefreshCountdown -= InDeltaTime;
	if (RefreshCountdown <= 0.0f)
	{
		Refresh();
	}
}

void UMatchResultWidget::Refresh()
{
	RefreshCountdown = 0.25f;

	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const APlayerController* PC = GetOwningPlayer();
	if (!RoundState)
	{
		return;
	}

	const int32 MyTeam = RoundState->GetViewerTeamId(PC);
	const int32 MyKey = PC ? AFPSRoundGameState::GetScoreKeyOfPlayerState(PC->PlayerState) : 0;

	// --- 勝利 / 敗北 ---
	if (ResultTitle)
	{
		const bool bWin = (RoundState->MatchWinner == MyTeam);
		ResultTitle->SetText(FText::FromString(FString::Printf(TEXT("%s   %d - %d"),
			bWin ? TEXT("勝利!") : TEXT("敗北…"),
			RoundState->GetTeamScore(MyTeam), RoundState->GetTeamScore(MyTeam == 0 ? 1 : 0))));
		ResultTitle->SetColorAndOpacity(FSlateColor(bWin ? FLinearColor(0.4f, 0.8f, 1.0f) : FLinearColor(1.0f, 0.45f, 0.45f)));
	}

	// --- MVP ---
	if (MVPText)
	{
		const FScoreboardEntry* MVP = RoundState->FindScoreboardEntry(RoundState->MVPKey);
		MVPText->SetText(MVP
			? FText::FromString(FString::Printf(TEXT("★ MVP:%s(%d 点)"), *MVP->Name, FMath::RoundToInt(MVP->GetMVPScore())))
			: FText::GetEmpty());
	}

	// --- 戦績の表 ---
	// (中身が前回と同じなら作り直さない。作り直すと一瞬文字が消えて、点滅して見えるため)
	const FString Signature = FPSUI::MakeScoreTableSignature(RoundState, MyTeam, MyKey);
	if (Table && Signature != LastTableSignature)
	{
		LastTableSignature = Signature;
		Table->ClearChildren();
		FPSUI::BuildScoreTable(WidgetTree, Table, RoundState, MyTeam, MyKey, true);
	}

	// --- ボタン:押したあとは「待っています」にして、もう押せないようにする ---
	const AFPSPlayerState* MyState = PC ? PC->GetPlayerState<AFPSPlayerState>() : nullptr;
	const bool bVoted = MyState && MyState->bVotedPlayAgain;
	if (PlayAgainButton)
	{
		PlayAgainButton->SetIsEnabled(!bVoted);
	}
	if (PlayAgainLabel)
	{
		PlayAgainLabel->SetText(FText::FromString(bVoted ? TEXT("待っています") : TEXT("もう一度遊ぶ")));
	}

	// --- 押した人数と残り時間 ---
	if (InfoText)
	{
		int32 Voted = 0;
		int32 Total = 0;
		RoundState->GetPlayAgainCount(Voted, Total);
		InfoText->SetText(FText::FromString(FString::Printf(TEXT("もう一度遊ぶ:%d / %d 人   あと %d 秒で準備画面にもどります"),
			Voted, Total, FMath::CeilToInt(RoundState->GetPhaseTimeRemaining()))));
	}
}

void UMatchResultWidget::HandlePlayAgainClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->RequestPlayAgain();
	}
}

void UMatchResultWidget::HandleQuitClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->QuitGameFromResult();
	}
}
