// ControlHintsWidget.cpp

#include "ControlHintsWidget.h"
#include "FPSUIHelpers.h"
#include "FPSPlayerController.h"
#include "FPSRoundGameState.h"
#include "FPSCharacterBase.h"
#include "WeaponBase.h"
#include "SwordWeapon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"

namespace
{
	constexpr float RefreshInterval = 0.1f;

	const FLinearColor KeyColor(1.0f, 0.85f, 0.35f);
	const FLinearColor NameColor(1.0f, 1.0f, 1.0f);
	const FLinearColor StateColor(0.75f, 0.95f, 0.75f);
	const FLinearColor UnavailableColor(0.5f, 0.5f, 0.5f);
	const FLinearColor PanelColor(0.0f, 0.0f, 0.0f, 0.35f);
}

// ========== キーの文字 ==========

FString UControlHintsWidget::GetKeyLabel(const FKey& Key)
{
	if (Key == EKeys::LeftMouseButton)
	{
		return TEXT("左クリック");
	}
	if (Key == EKeys::RightMouseButton)
	{
		return TEXT("右クリック");
	}
	if (Key == EKeys::MiddleMouseButton)
	{
		return TEXT("ホイールクリック");
	}
	if (!Key.IsValid())
	{
		return TEXT("?");
	}
	return Key.GetDisplayName(false).ToString();
}

// ========== 行を足す ==========

void UControlHintsWidget::AddRow(TArray<FControlHintRow>& Rows, const FKey& Key, const FString& Name,
	const FString& State, bool bAvailable)
{
	FControlHintRow Row;
	Row.Key = GetKeyLabel(Key);
	Row.Name = Name;
	Row.State = State;
	Row.bAvailable = bAvailable;
	Rows.Add(Row);
}

void UControlHintsWidget::AddCooldownRow(TArray<FControlHintRow>& Rows, const FKey& Key, const FString& Name, float CooldownRemaining)
{
	if (CooldownRemaining > 0.0f)
	{
		AddRow(Rows, Key, Name, FString::Printf(TEXT("あと %.1f 秒"), CooldownRemaining), false);
	}
	else
	{
		AddRow(Rows, Key, Name);
	}
}

// ========== 出す行を集める ==========

void UControlHintsWidget::GatherRows(TArray<FControlHintRow>& OutRows) const
{
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	if (!PC || !RoundState)
	{
		return;
	}

	// ラウンド開始前とラウンド中だけ出す(準備画面・空爆の地点を選ぶ時間・リザルト画面などでは出さない)
	if (RoundState->Phase != ERoundPhase::PreRound && RoundState->Phase != ERoundPhase::InProgress)
	{
		return;
	}

	// ----- 今持っている武器の操作(生きているときだけ) -----
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(PC->GetPawn());
	const AWeaponBase* Weapon = (MyCharacter && !MyCharacter->IsDead()) ? MyCharacter->CurrentWeapon.Get() : nullptr;

	if (const ASwordWeapon* Sword = Cast<ASwordWeapon>(Weapon))
	{
		AddRow(OutRows, PC->GuardHintKey, TEXT("ガード"));
		AddCooldownRow(OutRows, PC->SwordCleaveKey, TEXT("ぶった切り"), Sword->GetCleaveCooldownRemaining());
		AddCooldownRow(OutRows, PC->SwordWarpKey, TEXT("ワープ"), Sword->GetWarpCooldownRemaining());

		// 決闘:決闘中なら灰色 +「決闘中」、そうでなければ「のこり ○ 回」(0 回なら灰色)
		if (MyCharacter->IsInDuel())
		{
			AddRow(OutRows, PC->SwordDuelKey, TEXT("決闘"), TEXT("決闘中"), false);
		}
		else
		{
			const int32 UsesLeft = Sword->GetDuelUsesLeft();
			AddRow(OutRows, PC->SwordDuelKey, TEXT("決闘"), FString::Printf(TEXT("のこり %d 回"), UsesLeft), UsesLeft > 0);
		}
	}
	else if (Weapon && !Weapon->HasInfiniteAmmo())
	{
		if (Weapon->IsReloading())
		{
			AddRow(OutRows, PC->ReloadHintKey, TEXT("リロード"), TEXT("リロード中"), false);
		}
		else
		{
			AddRow(OutRows, PC->ReloadHintKey, TEXT("リロード"));
		}
	}

	// ----- 今のマップで使える操作 -----
	// ハイウェイのトラックのテレポート:[T] のこり ○ 回(0 回なら灰色)、ためている間は灰色 +「ため中」
	if (RoundState->bTruckTeleportMap && MyCharacter && !MyCharacter->IsDead()) {
		if (MyCharacter->IsTruckTeleportCharging()) {
			AddRow(OutRows, PC->TruckTeleportKey, TEXT("テレポート"), TEXT("ため中...."), false);
		}
		else {
			const int32 UsesLeft = MyCharacter->GetTruckTeleportUsesLeft();
			AddRow(OutRows, PC->TruckTeleportKey, TEXT("テレポート"), FString::Printf(TEXT("のこり %d 回"), UsesLeft), UsesLeft > 0);
		}
	}
	// ----- いつも出す操作 -----
	AddRow(OutRows, EKeys::Tab, TEXT("スコアボード"));

	// エディタのテスト中は、Esc を押すとプレイが止まるので F10 も使える(FPSPlayerController の UpdateMenuKeys と同じ)
	FControlHintRow SettingsRow;
	SettingsRow.Key = GIsEditor ? FString(TEXT("Esc / F10")) : GetKeyLabel(EKeys::Escape);
	SettingsRow.Name = TEXT("設定");
	OutRows.Add(SettingsRow);
}

// ========== 部品を作る ==========

TSharedRef<SWidget> UControlHintsWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (!WidgetTree->RootWidget)
	{
		// 画面いっぱいの見えない箱。中身を右下に寄せる(右下からのはなれ具合は RefreshRows で入れる)
		Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
		Root->SetBrushColor(FLinearColor::Transparent);
		Root->SetHorizontalAlignment(HAlign_Right);
		Root->SetVerticalAlignment(VAlign_Bottom);
		WidgetTree->RootWidget = Root;

		Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
		Panel->SetBrushColor(PanelColor);
		Panel->SetPadding(FMargin(10.0f, 6.0f));
		Root->SetContent(Panel);

		Grid = WidgetTree->ConstructWidget<UGridPanel>(UGridPanel::StaticClass(), TEXT("Grid"));
		Panel->SetContent(Grid);
	}
	return Super::RebuildWidget();
}

void UControlHintsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	SetVisibility(ESlateVisibility::HitTestInvisible);
	LastLayoutSignature.Reset();
	RefreshRows();
}

void UControlHintsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	RefreshCountdown -= InDeltaTime;
	if (RefreshCountdown <= 0.0f)
	{
		RefreshRows();
	}
}

// ========== 中身を新しくする ==========

void UControlHintsWidget::RefreshRows()
{
	RefreshCountdown = RefreshInterval;
	if (!Root || !Panel || !Grid)
	{
		return;
	}

	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const FVector2D Offset = PC ? PC->ControlHintsOffset : FVector2D(40.0f, 150.0f);
	const int32 FontSize = PC ? PC->ControlHintsFontSize : 15;
	Root->SetPadding(FMargin(0.0f, 0.0f, Offset.X, Offset.Y));

	TArray<FControlHintRow> Rows;
	GatherRows(Rows);

	if (Rows.Num() == 0)
	{
		Panel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	Panel->SetVisibility(ESlateVisibility::HitTestInvisible);

	// 行の形(キー・名前・文字の大きさ)が前回と同じなら、部品は作り直さずに、文字と色だけ変える
	// (秒数は 0.1 秒ごとに変わるので、毎回作り直すと点滅して見えるため)
	FString Signature = FString::FromInt(FontSize);
	for (const FControlHintRow& Row : Rows)
	{
		Signature += TEXT("|") + Row.Key + TEXT(":") + Row.Name;
	}
	if (Signature != LastLayoutSignature)
	{
		LastLayoutSignature = Signature;
		RebuildRowWidgets(Rows, FontSize);
	}

	// 文字と色を入れる
	for (int32 i = 0; i < Rows.Num() && i < KeyTexts.Num(); ++i)
	{
		const FControlHintRow& Row = Rows[i];
		KeyTexts[i]->SetText(FText::FromString(TEXT("[") + Row.Key + TEXT("]")));
		NameTexts[i]->SetText(FText::FromString(Row.Name));
		StateTexts[i]->SetText(FText::FromString(Row.State));

		KeyTexts[i]->SetColorAndOpacity(FSlateColor(Row.bAvailable ? KeyColor : UnavailableColor));
		NameTexts[i]->SetColorAndOpacity(FSlateColor(Row.bAvailable ? NameColor : UnavailableColor));
		StateTexts[i]->SetColorAndOpacity(FSlateColor(Row.bAvailable ? StateColor : UnavailableColor));
	}
}

void UControlHintsWidget::RebuildRowWidgets(const TArray<FControlHintRow>& Rows, int32 FontSize)
{
	Grid->ClearChildren();
	KeyTexts.Reset();
	NameTexts.Reset();
	StateTexts.Reset();

	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		UTextBlock* Texts[3] = {
			FPSUI::MakeText(WidgetTree, FString(), FontSize, KeyColor),
			FPSUI::MakeText(WidgetTree, FString(), FontSize, NameColor),
			FPSUI::MakeText(WidgetTree, FString(), FontSize, StateColor) };

		for (int32 Column = 0; Column < 3; ++Column)
		{
			UTextBlock* Text = Texts[Column];
			Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
			Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
			if (UGridSlot* GridCell = Grid->AddChildToGrid(Text, i, Column))
			{
				// 右に 10 ピクセルのすき間(最後の列は 0)、下に 2 ピクセルのすき間
				GridCell->SetPadding(FMargin(0.0f, 0.0f, Column < 2 ? 10.0f : 0.0f, 2.0f));
				GridCell->SetVerticalAlignment(VAlign_Center);
			}
		}
		KeyTexts.Add(Texts[0]);
		NameTexts.Add(Texts[1]);
		StateTexts.Add(Texts[2]);
	}
}
