// TeamMarkerWidget.h
// 味方の頭の上に出すマーク(ウィジェット)の親クラス。
// Blueprint のウィジェット(WBP_AllyMarker)の親をこのクラスにして、
// 「NameText」という名前の Text を置いておくと、味方の名前(ボットなら BOT)が自動で入る。

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TeamMarkerWidget.generated.h"

class UTextBlock;

UCLASS(Abstract)
class FPS_RM_API UTeamMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** マークの文字(名前)を変える。キャラクター(FPSCharacterBase)から呼ばれる */
	UFUNCTION(BlueprintCallable, Category = "Team Marker")
	void SetMarkerText(const FText& InText);

	/** 文字が変わったときに呼ばれる(Blueprint で、文字以外の見た目も変えたいときに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Team Marker")
	void OnMarkerTextChanged(const FText& NewText);

protected:
	/**
	 * 名前を表示する Text。ウィジェットのデザイナーで、Text の名前を「NameText」にすると自動でつながる。
	 * (BindWidgetOptional = なくてもエラーにはならない)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Team Marker", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;
};
