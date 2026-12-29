// FPSUIHelpers.cpp

#include "FPSUIHelpers.h"
#include "FPSRoundGameState.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	// 表の列の横の長さ
	constexpr float NameColumnWidth = 340.0f;
	constexpr float NumberColumnWidth = 110.0f;
	constexpr float DamageColumnWidth = 150.0f;

	const FLinearColor AllyColor(0.35f, 0.65f, 1.0f);
	const FLinearColor EnemyColor(1.0f, 0.4f, 0.4f);
	const FLinearColor MyRowColor(1.0f, 0.85f, 0.3f);
	const FLinearColor HeaderColor(0.7f, 0.7f, 0.7f);

	/** 表の 1 行(名前・キル・デス・アシスト・ダメージ)を作る */
	UHorizontalBox* MakeRow(UWidgetTree* Tree, const FString& Name, const FString& Kills, const FString& Deaths,
		const FString& Assists, const FString& Damage, int32 FontSize, const FLinearColor& Color)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(Tree, FPSUI::MakeText(Tree, Name, FontSize, Color), NameColumnWidth));
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(Tree, FPSUI::MakeText(Tree, Kills, FontSize, Color, ETextJustify::Center), NumberColumnWidth));
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(Tree, FPSUI::MakeText(Tree, Deaths, FontSize, Color, ETextJustify::Center), NumberColumnWidth));
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(Tree, FPSUI::MakeText(Tree, Assists, FontSize, Color, ETextJustify::Center), NumberColumnWidth));
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(Tree, FPSUI::MakeText(Tree, Damage, FontSize, Color, ETextJustify::Center), DamageColumnWidth));
		return Row;
	}

	/** 縦に並べる箱に、すき間を付けて足す */
	void AddToColumn(UVerticalBox* Into, UWidget* Widget, const FMargin& Padding)
	{
		if (UVerticalBoxSlot* RowSlot = Into->AddChildToVerticalBox(Widget))
		{
			RowSlot->SetPadding(Padding);
			RowSlot->SetHorizontalAlignment(HAlign_Center);
		}
	}
}

namespace FPSUI
{
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, const FLinearColor& Color, ETextJustify::Type Justify)
	{
		UTextBlock* NewText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		NewText->SetText(FText::FromString(Text));
		NewText->SetJustification(Justify);
		NewText->SetColorAndOpacity(FSlateColor(Color));

		FSlateFontInfo Font = NewText->GetFont();
		Font.Size = Size;
		NewText->SetFont(Font);
		return NewText;
	}

	UButton* MakeButton(UWidgetTree* Tree, const FString& Label, int32 FontSize, UTextBlock*& OutLabel)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass());

		OutLabel = MakeText(Tree, Label, FontSize, FLinearColor(0.05f, 0.05f, 0.05f), ETextJustify::Center);
		Button->SetContent(OutLabel);
		return Button;
	}

	UWidget* WrapWidth(UWidgetTree* Tree, UWidget* Content, float Width)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(Width);
		Box->SetContent(Content);
		return Box;
	}

	void BuildScoreTable(UWidgetTree* Tree, UVerticalBox* Into, const AFPSRoundGameState* RoundState,
		int32 MyTeam, int32 MyKey, bool bMarkMVP)
	{
		if (!Tree || !Into || !RoundState)
		{
			return;
		}

		const int32 EnemyTeam = (MyTeam == 0) ? 1 : 0;
		const int32 Teams[2] = { MyTeam, EnemyTeam };

		for (int32 i = 0; i < 2; ++i)
		{
			const int32 TeamId = Teams[i];
			const bool bAlly = (i == 0);
			const FLinearColor TeamColor = bAlly ? AllyColor : EnemyColor;

			// --- チームの見出し(例:「味方チーム  3」) ---
			const FString Title = FString::Printf(TEXT("%s  %d"), bAlly ? TEXT("味方チーム") : TEXT("敵チーム"),
				RoundState->GetTeamScore(TeamId));
			AddToColumn(Into, MakeText(Tree, Title, 22, TeamColor), FMargin(0.0f, i == 0 ? 0.0f : 18.0f, 0.0f, 4.0f));

			// --- 列の見出し ---
			AddToColumn(Into, MakeRow(Tree, TEXT("名前"), TEXT("キル"), TEXT("デス"), TEXT("アシスト"), TEXT("ダメージ"), 15, HeaderColor),
				FMargin(0.0f, 0.0f, 0.0f, 2.0f));

			// --- 1 人 1 行(キルの多い順) ---
			TArray<FScoreboardEntry> Entries;
			RoundState->GetSortedTeamEntries(TeamId, Entries);
			for (const FScoreboardEntry& Entry : Entries)
			{
				FString Name = Entry.Name;
				if (bMarkMVP && Entry.Key == RoundState->MVPKey && RoundState->MVPKey != 0)
				{
					Name = TEXT("★MVP ") + Name;
				}
				const FLinearColor RowColor = (Entry.Key == MyKey) ? MyRowColor : FLinearColor::White;
				AddToColumn(Into, MakeRow(Tree, Name,
					FString::FromInt(Entry.Kills), FString::FromInt(Entry.Deaths), FString::FromInt(Entry.Assists),
					FString::FromInt(FMath::RoundToInt(Entry.Damage)), 20, RowColor), FMargin(0.0f, 1.0f));
			}
		}
	}

	FString MakeScoreTableSignature(const AFPSRoundGameState* RoundState, int32 MyTeam, int32 MyKey)
	{
		if (!RoundState)
		{
			return FString();
		}

		// 見ている人・チームのスコア・MVP・全員の戦績を、つなげて 1 つの文字列にする
		FString Signature = FString::Printf(TEXT("%d|%d|%d|%d|%d"), MyTeam, MyKey, RoundState->MVPKey,
			RoundState->GetTeamScore(0), RoundState->GetTeamScore(1));
		for (const FScoreboardEntry& Entry : RoundState->Scoreboard)
		{
			Signature += FString::Printf(TEXT("|%d,%s,%d,%d,%d,%d,%d"), Entry.Key, *Entry.Name, Entry.TeamId,
				Entry.Kills, Entry.Deaths, Entry.Assists, FMath::RoundToInt(Entry.Damage));
		}
		return Signature;
	}
}
