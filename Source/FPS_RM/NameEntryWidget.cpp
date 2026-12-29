// NameEntryWidget.cpp

#include "NameEntryWidget.h"
#include "FPSPlayerController.h"
#include "FPSRoundGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

UWidget* UNameEntryWidget::GetFocusTarget() const
{
	return NameTextBox;
}

TSharedRef<SWidget> UNameEntryWidget::RebuildWidget()
{
	// Blueprint で部品を置いていなければ(C++ のクラスをそのまま使うとき)、ここで部品を作る
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (!WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	return Super::RebuildWidget();
}

UTextBlock* UNameEntryWidget::MakeText(const FString& Text, int32 Size, const FLinearColor& Color)
{
	UTextBlock* NewText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	NewText->SetText(FText::FromString(Text));
	NewText->SetJustification(ETextJustify::Center);
	NewText->SetColorAndOpacity(FSlateColor(Color));

	FSlateFontInfo Font = NewText->GetFont();
	Font.Size = Size;
	NewText->SetFont(Font);
	return NewText;
}

void UNameEntryWidget::BuildDefaultLayout()
{
	// 画面の形:
	//   Border(画面いっぱいのまっ黒。中身はまん中に置く)
	//   └ Vertical Box(上から順に並べる)
	//      ├ 「あなたの名前を入力してください」
	//      ├ 「キルログや味方の頭の上に出ます(12 文字まで)」
	//      ├ SizeBox(横の長さ)└ 名前の入力欄
	//      ├ 注意の文字(ふだんは空)
	//      └ SizeBox(横の長さ)└ OK ボタン └「OK」
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Background->SetBrushColor(BackgroundColor);
	Background->SetHorizontalAlignment(HAlign_Center);
	Background->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Background;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Background->SetContent(Column);

	// 上から順に足す(RowPadding = まわりのすき間)
	// ※ 名前を「Padding」にすると、親クラス(UUserWidget)の Padding とぶつかってエラーになる
	auto AddRow = [Column](UWidget* Widget, const FMargin& RowPadding)
	{
		if (UVerticalBoxSlot* RowSlot = Column->AddChildToVerticalBox(Widget))
		{
			RowSlot->SetHorizontalAlignment(HAlign_Center);
			RowSlot->SetPadding(RowPadding);
		}
	};

	// --- 説明の文字 ---
	AddRow(MakeText(TEXT("あなたの名前を入力してください"), 40, FLinearColor::White), FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	AddRow(MakeText(FString::Printf(TEXT("キルログや味方の頭の上に出ます(%d 文字まで)"), AFPSRoundGameMode::MaxPlayerNameLength),
		18, FLinearColor(0.6f, 0.6f, 0.6f)), FMargin(0.0f, 0.0f, 0.0f, 32.0f));

	// --- 名前の入力欄 ---
	USizeBox* TextBoxSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	TextBoxSize->SetWidthOverride(520.0f);
	NameTextBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("NameTextBox"));
	NameTextBox->SetHintText(FText::FromString(TEXT("名前")));
	NameTextBox->SetJustification(ETextJustify::Center);
	NameTextBox->SetSelectAllTextWhenFocused(true);   // 前の名前が入っていたら、全部選んだ状態にする(すぐ打ちかえられる)
	{
		// 文字を大きくして、色を黒にする(入力欄の背景が明るい灰色なので、そのままだと文字が見えにくい)
		FEditableTextBoxStyle Style = NameTextBox->GetWidgetStyle();
		FSlateFontInfo Font = Style.TextStyle.Font;
		Font.Size = 30;
		Style.SetFont(Font);

		const FSlateColor TextColor(FLinearColor(0.02f, 0.02f, 0.02f));
		Style.ForegroundColor = TextColor;          // ふだんの文字の色
		Style.FocusedForegroundColor = TextColor;   // 入力中(カーソルがあるとき)の文字の色
		Style.TextStyle.ColorAndOpacity = TextColor;
		Style.BackgroundColor = FSlateColor(FLinearColor(0.95f, 0.95f, 0.95f));   // 入力欄の背景は白っぽく
		NameTextBox->SetWidgetStyle(Style);
	}
	TextBoxSize->SetContent(NameTextBox);
	AddRow(TextBoxSize, FMargin(0.0f, 0.0f, 0.0f, 8.0f));

	// --- 注意の文字(ふだんは空) ---
	ErrorText = MakeText(TEXT(""), 18, FLinearColor(1.0f, 0.35f, 0.3f));
	AddRow(ErrorText, FMargin(0.0f, 0.0f, 0.0f, 24.0f));

	// --- OK ボタン ---
	USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ButtonSize->SetWidthOverride(240.0f);
	OkButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("OkButton"));
	OkButton->SetContent(MakeText(TEXT("OK"), 30, FLinearColor(0.05f, 0.05f, 0.05f)));
	ButtonSize->SetContent(OkButton);
	AddRow(ButtonSize, FMargin(0.0f));
}

void UNameEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (OkButton)
	{
		OkButton->OnClicked.AddUniqueDynamic(this, &UNameEntryWidget::HandleOkClicked);
	}

	if (NameTextBox)
	{
		NameTextBox->OnTextCommitted.AddUniqueDynamic(this, &UNameEntryWidget::HandleTextCommitted);
		NameTextBox->OnTextChanged.AddUniqueDynamic(this, &UNameEntryWidget::HandleTextChanged);

		// 前に入れた名前(PC に保存してある)を、最初から入れておく
		if (const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
		{
			NameTextBox->SetText(FText::FromString(PC->GetSavedPlayerName()));
		}
	}

	if (ErrorText)
	{
		ErrorText->SetText(FText::GetEmpty());
	}
}

void UNameEntryWidget::HandleOkClicked()
{
	TryConfirm();
}

void UNameEntryWidget::HandleTextCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	// Enter キーのときだけ決定する(ほかの所をクリックしただけでは決めない)
	if (CommitMethod == ETextCommit::OnEnter)
	{
		TryConfirm();
	}
}

void UNameEntryWidget::HandleTextChanged(const FText& Text)
{
	// 長すぎたら、うしろを切る
	const FString Current = Text.ToString();
	if (Current.Len() > AFPSRoundGameMode::MaxPlayerNameLength && NameTextBox)
	{
		NameTextBox->SetText(FText::FromString(Current.Left(AFPSRoundGameMode::MaxPlayerNameLength)));
	}

	// 打ちはじめたら、注意の文字は消す
	if (ErrorText)
	{
		ErrorText->SetText(FText::GetEmpty());
	}
}

void UNameEntryWidget::TryConfirm()
{
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	if (!PC || !NameTextBox)
	{
		return;
	}

	// 名前を決める。空(スペースだけなど)なら false が返ってくるので、注意を出してやり直し
	if (!PC->ConfirmPlayerName(NameTextBox->GetText().ToString()))
	{
		if (ErrorText)
		{
			ErrorText->SetText(FText::FromString(TEXT("名前を入れてください")));
		}
		NameTextBox->SetKeyboardFocus();
	}
	// うまくいったら、この画面は PlayerController が消す
}
