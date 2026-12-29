// FPSUIHelpers.h
// C++ だけで画面を作るときの、共通の小さな関数。
// 設定画面・スコアボード・リザルト画面で使う(文字・ボタン・戦績の表を作る)

#pragma once

#include "CoreMinimal.h"
#include "Framework/Text/TextLayout.h"

class UWidgetTree;
class UWidget;
class UTextBlock;
class UButton;
class UPanelWidget;
class UVerticalBox;
class AFPSRoundGameState;

namespace FPSUI
{
	/** 文字を 1 つ作る */
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, const FLinearColor& Color,
		ETextJustify::Type Justify = ETextJustify::Left);

	/**
	 * 文字の入ったボタンを作る。OutLabel に中の文字が入る(あとで文字を変えるとき用)。
	 * (ボタンを押したあとでも、ボタンが使わないキー(Tab・Esc など)はゲームに届く)
	 */
	UButton* MakeButton(UWidgetTree* Tree, const FString& Label, int32 FontSize, UTextBlock*& OutLabel);

	/** 横の長さを決めた箱に、中身を入れて返す */
	UWidget* WrapWidth(UWidgetTree* Tree, UWidget* Content, float Width);

	/**
	 * 戦績の表を作って Into に足す(上に自分のチーム、下に相手のチーム。キルの多い順)。
	 * MyTeam = 見ている人のチーム、MyKey = 見ている人の戦績の Key(自分の行を黄色にする)。
	 * bMarkMVP = true なら、MVP の行に「MVP」と付ける
	 */
	void BuildScoreTable(UWidgetTree* Tree, UVerticalBox* Into, const AFPSRoundGameState* RoundState,
		int32 MyTeam, int32 MyKey, bool bMarkMVP);

	/**
	 * 表に出す中身を 1 つの文字列にまとめる(前回と同じなら、表を作り直さなくてよい)。
	 * 表を毎回作り直すと、作り直した直後の一瞬だけ文字が消えて、点滅して見えるため
	 */
	FString MakeScoreTableSignature(const AFPSRoundGameState* RoundState, int32 MyTeam, int32 MyKey);
}
