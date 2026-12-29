// WeaponSelectWidget.cpp

#include "WeaponSelectWidget.h"
#include "WeaponBase.h"
#include "FPSCharacterBase.h"
#include "FPSPlayerController.h"
#include "FPSPlayerState.h"
#include "FPSRoundGameState.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/ScaleBox.h"
#include "Components/Image.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "FPSUIHelpers.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"

// ======================================================================
// ボタン 1 つぶん
// ======================================================================

UTextBlock* UWeaponSelectButton::MakeText(const FText& Text, int32 Size, const FLinearColor& Color, bool bWrap) const
{
	UTextBlock* NewText = OwnerWidget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	NewText->SetText(Text);
	NewText->SetJustification(ETextJustify::Center);
	NewText->SetColorAndOpacity(FSlateColor(Color));
	NewText->SetAutoWrapText(bWrap);   // true = 箱の幅で折り返す

	FSlateFontInfo Font = NewText->GetFont();
	Font.Size = Size;
	NewText->SetFont(Font);
	return NewText;
}

void UWeaponSelectButton::Setup(UWeaponSelectWidget* InOwnerWidget, int32 InWeaponIndex, TSubclassOf<AWeaponBase> InWeaponClass)
{
	OwnerWidget = InOwnerWidget;
	WeaponIndex = InWeaponIndex;
	WeaponName = AWeaponBase::GetDisplayNameOfClass(InWeaponClass);

	// 押してもキーボードの入力を取らない(Tab や Esc がゲームに届くように)。画面に出す前に決める
	InitIsFocusable(false);

	// CDO(クラスのデフォルトオブジェクト)= その武器の「設定の見本」。武器を作らなくても画像や数字を読める
	const AWeaponBase* Defaults = InWeaponClass ? InWeaponClass->GetDefaultObject<AWeaponBase>() : nullptr;

	if (OwnerWidget && OwnerWidget->WidgetTree)
	{
		UWidgetTree* Tree = OwnerWidget->WidgetTree;

		// カードの形:
		//   ボタン
		//   └ SizeBox(カードの横の長さを決める)
		//      └ Vertical Box(上から順に並べる)
		//         ├ SizeBox(画像の場所)└ ScaleBox(形を変えずにおさめる)└ Image(武器の画像)
		//         ├ 名前
		//         ├ 説明
		//         └ 数字
		USizeBox* CardBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		CardBox->SetWidthOverride(OwnerWidget->CardWidth);
		AddChild(CardBox);

		UVerticalBox* Column = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		CardBox->AddChild(Column);

		// --- 画像 ---
		USizeBox* ImageBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ImageBox->SetWidthOverride(OwnerWidget->CardImageSize.X);
		ImageBox->SetHeightOverride(OwnerWidget->CardImageSize.Y);
		if (UVerticalBoxSlot* ImageSlot = Column->AddChildToVerticalBox(ImageBox))
		{
			ImageSlot->SetHorizontalAlignment(HAlign_Center);
			ImageSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 4.0f));
		}

		if (Defaults && Defaults->WeaponIcon)
		{
			UScaleBox* Scale = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass());
			Scale->SetStretch(EStretch::ScaleToFit);   // 画像の形(横と縦の比)を変えずに、箱におさめる
			ImageBox->AddChild(Scale);

			UImage* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass());
			Icon->SetBrushFromTexture(Defaults->WeaponIcon, true);   // true = 画像の元の大きさを使う
			Scale->AddChild(Icon);
		}
		// 画像がなければ、場所だけあけておく(カードの高さがそろうように)

		// --- 名前 ---
		Label = MakeText(WeaponName, OwnerWidget->FontSize, FLinearColor::White, false);
		if (UVerticalBoxSlot* NameSlot = Column->AddChildToVerticalBox(Label))
		{
			NameSlot->SetHorizontalAlignment(HAlign_Fill);
			NameSlot->SetPadding(FMargin(8.0f, 4.0f));
		}

		// --- 説明 ---
		if (Defaults && !Defaults->WeaponDescription.IsEmpty())
		{
			UTextBlock* Description = MakeText(Defaults->WeaponDescription, OwnerWidget->DescriptionFontSize,
				OwnerWidget->DescriptionColor, true);
			if (UVerticalBoxSlot* DescriptionSlot = Column->AddChildToVerticalBox(Description))
			{
				DescriptionSlot->SetHorizontalAlignment(HAlign_Fill);
				DescriptionSlot->SetPadding(FMargin(12.0f, 2.0f));
			}
		}

		// --- 数字(ダメージ・連射・弾)---
		if (Defaults)
		{
			UTextBlock* Stats = MakeText(Defaults->GetStatsText(), OwnerWidget->StatsFontSize, OwnerWidget->StatsColor, true);
			if (UVerticalBoxSlot* StatsSlot = Column->AddChildToVerticalBox(Stats))
			{
				StatsSlot->SetHorizontalAlignment(HAlign_Fill);
				StatsSlot->SetPadding(FMargin(12.0f, 6.0f, 12.0f, 10.0f));
			}
		}
	}

	// 押されたら HandleClicked が呼ばれるようにする
	OnClicked.AddUniqueDynamic(this, &UWeaponSelectButton::HandleClicked);

	SetSelected(false);
}

void UWeaponSelectButton::SetSelected(bool bSelected)
{
	if (!Label)
	{
		return;
	}

	// 選ばれているボタンには「▶」を付ける
	if (bSelected)
	{
		Label->SetText(FText::Format(FText::FromString(TEXT("▶ {0}")), WeaponName));
	}
	else
	{
		Label->SetText(WeaponName);
	}
}

void UWeaponSelectButton::HandleClicked()
{
	if (OwnerWidget)
	{
		OwnerWidget->SelectWeaponByIndex(WeaponIndex);
	}
}

// ======================================================================
// 武器を選ぶ画面
// ======================================================================

void UWeaponSelectWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RebuildButtons();
	CreatePauseCountdownButtonIfNeeded();

	// 「もう行けます!」のボタンが押されたら HandleSkipClicked が呼ばれるようにする
	if (SkipButton)
	{
		SkipButton->OnClicked.AddUniqueDynamic(this, &UWeaponSelectWidget::HandleSkipClicked);
	}

	// 「設定」(前の「感度変更」)と「戻る」のボタン
	if (SensitivityButton)
	{
		SensitivityButton->OnClicked.AddUniqueDynamic(this, &UWeaponSelectWidget::HandleSensitivityClicked);

		// ボタンの中の文字を「設定」にする(デザイナーで「感度変更」と書いてあっても、C++ が書きかえる)
		if (UTextBlock* Label = Cast<UTextBlock>(SensitivityButton->GetContent()))
		{
			Label->SetText(FText::FromString(TEXT("設定")));
		}
	}
	if (PauseCountdownButton)
	{
		PauseCountdownButton->OnClicked.AddUniqueDynamic(this, &UWeaponSelectWidget::HandlePauseCountdownClicked);
	}
	if (BackButton)
	{
		BackButton->OnClicked.AddUniqueDynamic(this, &UWeaponSelectWidget::HandleBackClicked);
	}

	RefreshContentVisibility();
}

void UWeaponSelectWidget::NativeDestruct()
{
	// 感度変更を開いたまま画面が閉じたら、閉じたことにする(カウントダウンが止まったままにならないように)
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		if (PC->IsSensitivityMenuOpen())
		{
			PC->SetSensitivityMenuOpen(false);
		}
	}
	Super::NativeDestruct();
}

void UWeaponSelectWidget::HandleSensitivityClicked()
{
	// 感度は設定画面にまとめたので、設定画面を開く(カウントダウンは止まらない)
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->OpenSettings();
	}
}

void UWeaponSelectWidget::HandlePauseCountdownClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->ToggleCountdownPause();
	}
}

void UWeaponSelectWidget::CreatePauseCountdownButtonIfNeeded()
{
	// デザイナーで置いてあれば、それを使う(中の文字は C++ が書きかえる)
	if (PauseCountdownButton)
	{
		PauseCountdownLabel = Cast<UTextBlock>(PauseCountdownButton->GetContent());
		return;
	}
	if (!WidgetTree)
	{
		return;
	}

	// 武器を選ぶ部品の箱(Canvas Panel)の、下のまん中に作る
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(WeaponSelectContent);
	if (!Canvas)
	{
		return;
	}

	UTextBlock* Label = nullptr;
	PauseCountdownButton = FPSUI::MakeButton(WidgetTree, TEXT("カウントダウン停止"), 22, Label);
	PauseCountdownLabel = Label;

	if (UCanvasPanelSlot* ButtonSlot = Canvas->AddChildToCanvas(PauseCountdownButton))
	{
		ButtonSlot->SetAnchors(FAnchors(0.5f, 1.0f));      // 画面の下のまん中を基準に
		ButtonSlot->SetAlignment(FVector2D(0.5f, 1.0f));   // ボタンの下のまん中を合わせる
		ButtonSlot->SetPosition(FVector2D(0.0f, -50.0f));  // 下から 50 上(「もう行けます!」「設定」の下)
		ButtonSlot->SetAutoSize(true);                     // 大きさは文字に合わせる
	}
}

void UWeaponSelectWidget::HandleBackClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->SetSensitivityMenuOpen(false);
	}
	RefreshContentVisibility();
}

void UWeaponSelectWidget::RefreshContentVisibility()
{
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const bool bMenuOpen = PC && PC->IsSensitivityMenuOpen();
	const bool bTesting = PC && PC->IsTestingLook();

	// 武器を選ぶ部品:感度変更を開いていなければ出す
	if (WeaponSelectContent)
	{
		WeaponSelectContent->SetVisibility(bMenuOpen ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	// 感度変更の部品:開いていて、視点を試していないときだけ出す
	// (SelfHitTestInvisible = 箱そのものはクリックを受け取らず、うしろのゲームの画面に届く。中のスライダーやボタンは押せる)
	if (SensitivityContent)
	{
		ESlateVisibility NewVisibility = ESlateVisibility::Collapsed;
		if (bMenuOpen)
		{
			NewVisibility = bTesting ? ESlateVisibility::Hidden : ESlateVisibility::SelfHitTestInvisible;
		}
		SensitivityContent->SetVisibility(NewVisibility);
	}
}

void UWeaponSelectWidget::HandleSkipClicked()
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->RequestSkipCountdown();
	}
}

void UWeaponSelectWidget::RefreshSkipButton()
{
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	if (!RoundState)
	{
		return;
	}

	int32 Pressed = 0;
	int32 Total = 0;
	RoundState->GetSkipCountdownCount(Pressed, Total);

	// 自分がもう押したか
	bool bIPressed = false;
	if (const APlayerController* PC = GetOwningPlayer())
	{
		if (const AFPSPlayerState* FPSState = PC->GetPlayerState<AFPSPlayerState>())
		{
			bIPressed = FPSState->bWantsToSkipCountdown;
		}
	}

	// 押したあとは、もう押せないようにする(押した人の数は、全員の画面に出る)
	if (SkipButton)
	{
		SkipButton->SetIsEnabled(!bIPressed);
	}
	if (SkipButtonText)
	{
		const TCHAR* Label = bIPressed ? TEXT("待っています") : TEXT("もう行けます!");
		SkipButtonText->SetText(FText::FromString(FString::Printf(TEXT("%s (%d/%d)"), Label, Pressed, Total)));
	}
}

void UWeaponSelectWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// ネット対戦では、選べる武器のリストが少し遅れて届くことがあるので、変わっていたら作り直す
	const TArray<TSubclassOf<AWeaponBase>>* Weapons = GetSelectableWeapons();
	if (Weapons && *Weapons != BuiltWeapons)
	{
		RebuildButtons();
	}

	// 選んでいる武器が変わったら、ボタンの見た目を変える
	RefreshSelection();

	// 「カウントダウン停止 / 再開」の文字(自分が止めていれば「再開」)
	if (PauseCountdownLabel)
	{
		const AFPSPlayerController* MyPC = Cast<AFPSPlayerController>(GetOwningPlayer());
		PauseCountdownLabel->SetText(FText::FromString((MyPC && MyPC->IsCountdownPausedByMe()) ? TEXT("カウントダウン再開") : TEXT("カウントダウン停止")));
	}

	// 「もう行けます!」の人数を更新する
	RefreshSkipButton();

	// ラウンドの番号・マップ・カウントダウン(HUD のまん中の文字と同じ)
	if (StatusText)
	{
		const UWorld* World = GetWorld();
		if (const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr)
		{
			StatusText->SetText(RoundState->GetStatusText(GetOwningPlayer()));
		}
	}

	// 感度変更を開いているか・視点を試しているかで、出す箱を変える
	RefreshContentVisibility();
}

const TArray<TSubclassOf<AWeaponBase>>* UWeaponSelectWidget::GetSelectableWeapons() const
{
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	return RoundState ? &RoundState->SelectableWeapons : nullptr;
}

void UWeaponSelectWidget::RebuildButtons()
{
	if (!WeaponList || !WidgetTree)
	{
		return;
	}

	// 前のボタンを全部消す
	WeaponList->ClearChildren();
	Buttons.Reset();
	BuiltWeapons.Reset();
	LastSelectedIndex = INDEX_NONE - 1;   // 次の RefreshSelection で必ず見た目を更新する

	const TArray<TSubclassOf<AWeaponBase>>* Weapons = GetSelectableWeapons();
	if (!Weapons)
	{
		return;
	}
	BuiltWeapons = *Weapons;

	// 武器 1 つにつき、ボタンを 1 つ作って、WeaponList に上から並べる
	for (int32 Index = 0; Index < BuiltWeapons.Num(); ++Index)
	{
		UWeaponSelectButton* Button = WidgetTree->ConstructWidget<UWeaponSelectButton>(UWeaponSelectButton::StaticClass());
		Button->Setup(this, Index, BuiltWeapons[Index]);
		Button->SetBackgroundColor(NormalColor);

		// 箱に入れて、カードとカードのあいだを少しあける
		const float HalfSpacing = CardSpacing * 0.5f;
		UPanelSlot* PanelSlot = WeaponList->AddChild(Button);
		if (UHorizontalBoxSlot* RowSlot = Cast<UHorizontalBoxSlot>(PanelSlot))
		{
			// 横に並べる:カードの高さはいちばん高いカードにそろえる
			RowSlot->SetPadding(FMargin(HalfSpacing, 0.0f));
			RowSlot->SetVerticalAlignment(VAlign_Fill);
		}
		else if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(PanelSlot))
		{
			// 縦に並べる
			BoxSlot->SetPadding(FMargin(0.0f, HalfSpacing));
			BoxSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		Buttons.Add(Button);
	}
}

void UWeaponSelectWidget::RefreshSelection()
{
	const int32 SelectedIndex = GetSelectedWeaponIndex();
	if (SelectedIndex == LastSelectedIndex)
	{
		return;
	}
	const bool bFirstTime = (LastSelectedIndex == INDEX_NONE - 1);
	LastSelectedIndex = SelectedIndex;

	for (UWeaponSelectButton* Button : Buttons)
	{
		if (Button)
		{
			const bool bSelected = (Button->GetWeaponIndex() == SelectedIndex);
			Button->SetSelected(bSelected);
			Button->SetBackgroundColor(bSelected ? SelectedColor : NormalColor);
		}
	}

	// 画面を開いた直後は「変わった」とは言わない(音が鳴らないように)
	if (!bFirstTime)
	{
		OnSelectedWeaponChanged(SelectedIndex);
	}
}

void UWeaponSelectWidget::SelectWeaponByIndex(int32 WeaponIndex)
{
	// サーバーに「この武器にしたい」を送る(本当に持ちかえるかはサーバーが決める)
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		PC->RequestSelectWeapon(WeaponIndex);
	}
}

int32 UWeaponSelectWidget::GetSelectedWeaponIndex() const
{
	const TArray<TSubclassOf<AWeaponBase>>* Weapons = GetSelectableWeapons();
	if (!Weapons)
	{
		return INDEX_NONE;
	}

	// 1. 選んだ武器があれば、それ
	TSubclassOf<AWeaponBase> Selected = nullptr;
	if (const APlayerController* PC = GetOwningPlayer())
	{
		if (const AFPSPlayerState* FPSState = PC->GetPlayerState<AFPSPlayerState>())
		{
			Selected = FPSState->SelectedWeaponClass;
		}
	}

	// 2. まだ選んでいなければ、今持っている武器
	if (!Selected)
	{
		if (const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetOwningPlayerPawn()))
		{
			if (MyCharacter->CurrentWeapon)
			{
				Selected = MyCharacter->CurrentWeapon->GetClass();
			}
		}
	}

	return Selected ? Weapons->IndexOfByKey(Selected) : INDEX_NONE;
}

float UWeaponSelectWidget::GetTimeRemaining() const
{
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	return RoundState ? RoundState->GetPhaseTimeRemaining() : 0.0f;
}
