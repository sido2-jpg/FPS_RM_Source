// SpectateInfoWidget.cpp

#include "SpectateInfoWidget.h"
#include "FPSUIHelpers.h"
#include "FPSPlayerController.h"
#include "FPSPlayerCameraManager.h"
#include "FPSRoundGameState.h"
#include "FPSCharacterBase.h"
#include "ControlHintsWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"

namespace
// (まとめてビルドされるので、ほかのファイルと同じ名前にしない。名前の頭に Spectate を付ける)
{
	constexpr float SpectateRefreshInterval = 0.1f;

	const FLinearColor SpectateTextColor(1.0f, 1.0f, 1.0f);
	const FLinearColor SpectateHintColor(1.0f, 0.85f, 0.35f);
	const FLinearColor SpectateAllyColor(0.1f, 0.5f, 1.0f);
	const FLinearColor SpectateEnemyColor(1.0f, 0.15f, 0.1f);
	const FLinearColor SpectatePanelColor(0.0f, 0.0f, 0.0f, 0.45f);

	/** 影の付いた文字を 1 つ作る(明るい背景でも読めるように) */
	UTextBlock* MakeSpectateText(UWidgetTree* Tree, const FLinearColor& Color)
	{
		UTextBlock* Text = FPSUI::MakeText(Tree, FString(), 22, Color);
		Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
		return Text;
	}

	/** 文字の大きさを変える */
	void SetSpectateFontSize(UTextBlock* Text, int32 Size)
	{
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
	}
}

// ========== 部品を作る ==========

TSharedRef<SWidget> USpectateInfoWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (!WidgetTree->RootWidget)
	{
		// 画面いっぱいの縦の箱:上の段(決闘の表示)・まん中(すき間)・下の段(観戦の表示)
		Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;

		// ----- 上の段:「決闘中:A vs B」 -----
		DuelBanner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DuelBanner"));
		DuelBanner->SetBrushColor(SpectatePanelColor);
		DuelBanner->SetPadding(FMargin(14.0f, 6.0f));
		TopSlot = Root->AddChildToVerticalBox(DuelBanner);
		TopSlot->SetHorizontalAlignment(HAlign_Center);

		UHorizontalBox* DuelRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DuelRow"));
		DuelBanner->SetContent(DuelRow);
		DuelLabelText = MakeSpectateText(WidgetTree, SpectateTextColor);
		DuelNameAText = MakeSpectateText(WidgetTree, SpectateTextColor);
		DuelVsText = MakeSpectateText(WidgetTree, SpectateTextColor);
		DuelNameBText = MakeSpectateText(WidgetTree, SpectateTextColor);
		DuelLabelText->SetText(FText::FromString(TEXT("決闘中:")));
		DuelVsText->SetText(FText::FromString(TEXT(" vs ")));
		DuelRow->AddChildToHorizontalBox(DuelLabelText);
		DuelRow->AddChildToHorizontalBox(DuelNameAText);
		DuelRow->AddChildToHorizontalBox(DuelVsText);
		DuelRow->AddChildToHorizontalBox(DuelNameBText);

		// ----- まん中:すき間(上と下の段を、画面のはしへ押しやる) -----
		USpacer* Middle = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("Middle"));
		UVerticalBoxSlot* MiddleSlot = Root->AddChildToVerticalBox(Middle);
		MiddleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

		// ----- 下の段:「観戦中:名前  [左クリック] 味方を切りかえ」 -----
		SpectatePanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SpectatePanel"));
		SpectatePanel->SetBrushColor(SpectatePanelColor);
		SpectatePanel->SetPadding(FMargin(14.0f, 6.0f));
		BottomSlot = Root->AddChildToVerticalBox(SpectatePanel);
		BottomSlot->SetHorizontalAlignment(HAlign_Center);

		UHorizontalBox* SpectateRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SpectateRow"));
		SpectatePanel->SetContent(SpectateRow);
		SpectateNameText = MakeSpectateText(WidgetTree, SpectateTextColor);
		SpectateHintText = MakeSpectateText(WidgetTree, SpectateHintColor);
		SpectateRow->AddChildToHorizontalBox(SpectateNameText);
		if (UHorizontalBoxSlot* HintSlot = SpectateRow->AddChildToHorizontalBox(SpectateHintText))
		{
			HintSlot->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
			HintSlot->SetVerticalAlignment(VAlign_Center);
		}

		LastFontSize = -1;
	}
	return Super::RebuildWidget();
}

void USpectateInfoWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Refresh();
}

void USpectateInfoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshCountdown -= InDeltaTime;
	if (RefreshCountdown <= 0.0f)
	{
		Refresh();
	}
}

// ========== 中身を新しくする ==========

void USpectateInfoWidget::Refresh()
{
	RefreshCountdown = SpectateRefreshInterval;
	if (!Root || !DuelBanner || !SpectatePanel)
	{
		return;
	}

	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const bool bRoundActive = RoundState
		&& (RoundState->Phase == ERoundPhase::InProgress || RoundState->Phase == ERoundPhase::RoundOver);
	if (!PC || !bRoundActive)
	{
		DuelBanner->SetVisibility(ESlateVisibility::Collapsed);
		SpectatePanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 場所と文字の大きさを、PlayerController の数字に合わせる
	TopSlot->SetPadding(FMargin(0.0f, PC->DuelBannerTopOffset, 0.0f, 0.0f));
	BottomSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, PC->SpectateInfoBottomOffset));
	if (PC->SpectateInfoFontSize != LastFontSize)
	{
		LastFontSize = PC->SpectateInfoFontSize;
		UTextBlock* Texts[] = { DuelLabelText, DuelNameAText, DuelVsText, DuelNameBText, SpectateNameText };
		for (UTextBlock* Text : Texts)
		{
			SetSpectateFontSize(Text, LastFontSize);
		}
		SetSpectateFontSize(SpectateHintText, FMath::RoundToInt(LastFontSize * 0.75f));
	}

	// 今、画面に映している人(自分のキャラクターか、観戦している味方)
	const AFPSPlayerCameraManager* Camera = Cast<AFPSPlayerCameraManager>(PC->PlayerCameraManager);
	const AFPSCharacterBase* ViewCharacter = Camera ? Cast<AFPSCharacterBase>(Camera->GetViewTargetPawn()) : nullptr;

	// ----- 上の段:「決闘中:A vs B」 -----
	// 決闘中で、しかも今の画面が決闘の舞台ではない(自分も、観戦している味方も、決闘中ではない)ときだけ出す
	const bool bShowDuel = RoundState->IsDuelInProgress() && !(ViewCharacter && ViewCharacter->IsInDuel());

	// 決闘のアニメ中:2 人とも「真剣勝負！！」(引きずりこむ人は黄色・引きずりこまれる人は赤)
	// (引きずりこむ人は、画面に映しているのが後ろのカメラなので、ViewCharacter ではなく、自分のキャラ(GetPawn)で調べる)
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(PC->GetPawn());
	const EDuelIntroRole MyIntroRole = MyCharacter ? MyCharacter->GetDuelIntroRole() : EDuelIntroRole::None;
	const bool bShowIntro = MyIntroRole != EDuelIntroRole::None;
	const ESlateVisibility NameVisibility = bShowIntro ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
	DuelNameAText->SetVisibility(NameVisibility);
	DuelVsText->SetVisibility(NameVisibility);
	DuelNameBText->SetVisibility(NameVisibility);

	if (bShowIntro)
	{
		// 2 人とも同じ文「真剣勝負！！」にした。
		//   (色の出し分け = 下の SetColorAndOpacity は、そのまま残す)
		const FString IntroLine = TEXT("真剣勝負！！");
		DuelLabelText->SetText(FText::FromString(IntroLine));
		DuelLabelText->SetColorAndOpacity(FSlateColor(MyIntroRole == EDuelIntroRole::Target ? SpectateEnemyColor : SpectateHintColor));
		DuelBanner->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else if (bShowDuel)
	{
		DuelLabelText->SetText(FText::FromString(TEXT("決闘中:")));
		DuelLabelText->SetColorAndOpacity(FSlateColor(SpectateTextColor));
		const int32 MyTeam = RoundState->GetViewerTeamId(PC);
		DuelNameAText->SetText(FText::FromString(RoundState->DuelNameA));
		DuelNameBText->SetText(FText::FromString(RoundState->DuelNameB));
		DuelNameAText->SetColorAndOpacity(FSlateColor(RoundState->DuelTeamA == MyTeam ? SpectateAllyColor : SpectateEnemyColor));
		DuelNameBText->SetColorAndOpacity(FSlateColor(RoundState->DuelTeamB == MyTeam ? SpectateAllyColor : SpectateEnemyColor));
		DuelBanner->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		DuelBanner->SetVisibility(ESlateVisibility::Collapsed);
	}

	// ----- 下の段:「観戦中:名前」 -----
	const bool bSpectating = Camera && Camera->IsSpectatingOther() && ViewCharacter;
	if (bSpectating)
	{
		FString NameLine = TEXT("観戦中:") + ViewCharacter->GetPlayerDisplayName();
		if (ViewCharacter->IsInDuel())
		{
			NameLine += TEXT("(決闘中)");
		}
		SpectateNameText->SetText(FText::FromString(NameLine));

		// 1 チーム 3 人以上のときだけ、切りかえの説明を出す(2 人だと、生きている味方は 1 人しかいないので)
		if (RoundState->TeamSize >= 3)
		{
			SpectateHintText->SetText(FText::FromString(
				TEXT("[") + UControlHintsWidget::GetKeyLabel(PC->SpectateNextKey) + TEXT("] 味方を切りかえ")));
			SpectateHintText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			SpectateHintText->SetVisibility(ESlateVisibility::Collapsed);
		}
		SpectatePanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		SpectatePanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}
