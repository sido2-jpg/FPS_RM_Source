// ReadyScreenWidget.h
// 準備画面(WBP_Ready)の親クラス。
// 感度のスライダーの動きは、親クラス(USensitivitySettingsWidget)にある。
// WBP_Ready に、下の名前の部品(と、親クラスの感度の部品)を置いておくと、自動でつながる。
// 置かなかった部品は、ただ使われないだけ(エラーにはならない)。
//
//   ReadyContent    … 黒い全画面の背景(Border など)。中に感度の部品や準備OK ボタンを全部入れる。
//                     ゲームの画面をマウスのボタンで押しているあいだ(視点を試しているあいだ)は消える
//   LobbyStatusText … 「1対1  マウスの感度が調整できたら、準備OK を押してください (0/1)」の文字(Text)
//
// マウスのボタンを押しているあいだ、視点を動かして感度を試せる(FPSPlayerController が担当)。

#pragma once

#include "CoreMinimal.h"
#include "SensitivitySettingsWidget.h"
#include "ReadyScreenWidget.generated.h"

UCLASS(Abstract)
class FPS_RM_API UReadyScreenWidget : public USensitivitySettingsWidget
{
	GENERATED_BODY()

protected:
	/**
	 * 出したとき:照準の設定(種類・色・大きさ)と「設定」ボタンを、C++ で準備画面に足す。
	 * ReadyContent の中の Vertical Box の、準備OK ボタン(ReadyButton)の上に入れる
	 */
	virtual void NativeConstruct() override;

	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** 「設定」ボタンが押されたとき:設定画面を開く */
	UFUNCTION()
	void HandleOpenSettingsClicked();

	/** C++ で足した部品を、もう足したか(2 回足さないように) */
	bool bAddedExtraWidgets = false;

	/**
	 * 黒い全画面の背景。視点を試しているあいだは消える。
	 * 背景そのものはクリックを受け取らない(うしろのゲームの画面に届く)ように、C++ で設定する
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ReadyContent;

	/** 「1対1  準備OK を押してください (0/1)」の文字 */
	UPROPERTY(BlueprintReadOnly, Category = "Settings", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LobbyStatusText;
};
