// NameEntryWidget.h
// ゲームに入ったときに、いちばん最初に出す「名前を入れる画面」(ホストも参加した人も)。
//   - まっ黒の画面のまん中に「あなたの名前を入力してください」・名前の入力欄・OK ボタン
//   - OK(または Enter)で決定 → サーバーに名前が送られて、キルログや味方の頭の上の名前になる
//   - 前に入れた名前は PC に保存してあるので、次からは最初から入っている(OK を押すだけ)
//
// 【Blueprint はいらない】
//   画面の部品は全部 C++ が作る(FPSPlayerController の Name Entry Widget Class の初期値がこのクラス)。
//   見た目を自分で作りたくなったら、このクラスを親にしたウィジェットを作って、
//   「NameTextBox」(Editable Text Box)・「OkButton」(Button)・「ErrorText」(Text)という名前の部品を置き、
//   FPSPlayerController の Name Entry Widget Class にそのウィジェットを入れればよい

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "NameEntryWidget.generated.h"

class UEditableTextBox;
class UButton;
class UTextBlock;

UCLASS()
class FPS_RM_API UNameEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 画面を開いたときに、キーボードで文字を打てるようにする部品(名前の入力欄) */
	UWidget* GetFocusTarget() const;

	/** 背景の色(まっ黒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Name Entry")
	FLinearColor BackgroundColor = FLinearColor::Black;

protected:
	/** 部品がまだなければ(Blueprint で作っていなければ)、C++ で画面の部品を作る */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 画面が出たとき:ボタンや入力欄に「押されたら / 打たれたら」の処理をつなぐ */
	virtual void NativeConstruct() override;

	/** 名前の入力欄 */
	UPROPERTY(BlueprintReadOnly, Category = "Name Entry", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> NameTextBox;

	/** OK ボタン */
	UPROPERTY(BlueprintReadOnly, Category = "Name Entry", meta = (BindWidgetOptional))
	TObjectPtr<UButton> OkButton;

	/** 「名前を入れてください」などの注意を出す文字 */
	UPROPERTY(BlueprintReadOnly, Category = "Name Entry", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ErrorText;

private:
	/** 画面の部品を C++ で作る(背景・説明・入力欄・注意の文字・OK ボタン) */
	void BuildDefaultLayout();

	/** 文字を 1 つ作る */
	UTextBlock* MakeText(const FString& Text, int32 Size, const FLinearColor& Color);

	/** OK ボタンが押されたとき */
	UFUNCTION()
	void HandleOkClicked();

	/** 入力欄で Enter が押されたとき(など) */
	UFUNCTION()
	void HandleTextCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	/** 入力欄の文字が変わったとき(長すぎたら切る) */
	UFUNCTION()
	void HandleTextChanged(const FText& Text);

	/** 名前を決める(空ならやり直し) */
	void TryConfirm();
};
