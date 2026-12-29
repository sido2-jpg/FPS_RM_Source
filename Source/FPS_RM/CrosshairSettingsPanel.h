// CrosshairSettingsPanel.h
// 照準の種類・色・大きさ・黒いふちを選ぶ部品。
// 設定画面(UFPSSettingsWidget)と、準備画面(UReadyScreenWidget)の両方で、同じものを使う。
//
//   ┌────────┐ 種類   [十字] [すき間のある十字] [ドット]
//   │  見本  │ 色     ■ ■ ■ ■ ■ ■
//   │   ┼    │ 大きさ ━━━●━━━━  1.00
//   └────────┘ ふち   [あり]
//
// 【Blueprint はいらない】部品は全部 C++ が作る。
// ボタンを押すとすぐに照準が変わって、PC に保存される(スライダーは手をはなしたときに保存)。

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "CrosshairWidget.h"
#include "CrosshairSettingsPanel.generated.h"

class UVerticalBox;
class UTextBlock;
class USlider;
class UBorder;

/**
 * 番号付きのボタン(押されたら、番号を付けて知らせる)。
 * 「3 つの種類のボタン」「6 つの色のボタン」を、1 つの関数で受け取るために使う
 */
UCLASS()
class FPS_RM_API UFPSChoiceButton : public UButton
{
	GENERATED_BODY()

public:
	/** 番号と、押されたときにする事を決める */
	void Setup(int32 InIndex, TFunction<void(int32)> InOnChosen);

	int32 GetIndex() const { return Index; }

private:
	UFUNCTION()
	void HandleClicked();

	int32 Index = 0;
	TFunction<void(int32)> OnChosen;
};

UCLASS()
class FPS_RM_API UCrosshairSettingsPanel : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** 部品を C++ で作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 出したとき:今の設定を入れて、ボタンやスライダーをつなぐ */
	virtual void NativeConstruct() override;

	/** ほかの画面で設定が変わったら、こちらの表示も合わせる */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** 行を 1 つ足す(左に名前、右に中身) */
	void AddLabeledRow(UVerticalBox* Into, const FString& Label, UWidget* Content);

	/** 今の設定 */
	FCrosshairSettings GetCurrentSettings() const;

	/** 設定を変えて、PC に入れる(bSave = true なら保存も) */
	void ApplySettings(const FCrosshairSettings& NewSettings, bool bSave);

	/** ボタンの色(選ばれているものを明るく)と、大きさの数字を、今の設定に合わせる */
	void RefreshWidgets();

	void HandleTypeChosen(int32 Index);
	void HandleColorChosen(int32 Index);

	UFUNCTION()
	void HandleSizeChanged(float Value);

	UFUNCTION()
	void HandleSizeReleased();

	UFUNCTION()
	void HandleOutlineClicked();

	// ----- 部品 -----

	UPROPERTY(Transient) TArray<TObjectPtr<UFPSChoiceButton>> TypeButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UFPSChoiceButton>> ColorButtons;
	/** 色のボタンのまわりのわく(選ばれている色だけ白くする) */
	UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> ColorFrames;
	UPROPERTY(Transient) TObjectPtr<USlider> SizeSlider;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SizeValueText;
	UPROPERTY(Transient) TObjectPtr<UButton> OutlineButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OutlineLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ColorNameText;

	/** 前に表示した設定(変わったときだけ表示を直すため) */
	FCrosshairSettings ShownSettings;
	bool bHasShownSettings = false;
};
