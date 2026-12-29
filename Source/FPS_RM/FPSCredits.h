// FPSCredits.h
// クレジット画面に出す「素材と作者のリスト」。
//   - 素材のデータ:GetAllEntries(FPSCredits.cpp の表。素材を足したら Credits.md といっしょに、ここにも 1 行足す)
//   - 画面に出す文を作る:MakeCreditLines
//   - 画面に出すのは設定画面(UFPSSettingsWidget)の「クレジット」ボタン

#pragma once

#include "CoreMinimal.h"

struct FFPSCreditEntry
{
	FString Title;
	FString Author;
	FString License;
	FString Url;
	FString Note;
	bool bMustCredit = false;
};

namespace FPSCredits
{
	/** 使っている素材ぜんぶのデータ */
	TArray<FFPSCreditEntry> GetAllEntries();

	/**
	 * 画面に出す文のリストを作る。名前を必ず出す素材(CC BY)が先、そのほかがあと。
	 * 「■」で始まる文は見出し、半角の空白で始まる文は小さい文字で表示される
	 */
	TArray<FString> MakeCreditLines(const TArray<FFPSCreditEntry>& Entries);
}
