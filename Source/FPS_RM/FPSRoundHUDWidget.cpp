// FPSRoundHUDWidget.cpp

#include "FPSRoundHUDWidget.h"
#include "FPSRoundGameState.h"
#include "FPSPlayerController.h"
#include "FPSPlayerCameraManager.h"
#include "FPSCharacterBase.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Camera/PlayerCameraManager.h"
#include "HealthComponent.h"
#include "WeaponBase.h"
#include "WeaponPickup.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/PanelWidget.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "EngineUtils.h"
#include "Engine/World.h"

void UFPSRoundHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 毎フレーム、今の状態を画面に書きこむ(数が少ないので、毎フレームでも軽い)
	UpdateTopBar();
	UpdateHealth();
	UpdateWeapon();
	UpdateHitMarker();
	UpdateDamageIndicator();
	UpdateKillFeed();
	UpdatePickupPrompt();

	// 黒い丸のスコープの画面は、カメラ(FPSPlayerCameraManager)が「出して」と言っているときだけ出す
	if (ScopeOverlay)
	{
		const APlayerController* PC = GetOwningPlayer();
		const AFPSPlayerCameraManager* FPSCamera = PC ? Cast<AFPSPlayerCameraManager>(PC->PlayerCameraManager) : nullptr;
		const bool bShow = FPSCamera && FPSCamera->IsScopeOverlayActive();
		ScopeOverlay->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UFPSRoundHUDWidget::NativeDestruct()
{
	// キルログのつなぎを外す
	if (AFPSRoundGameState* RoundState = BoundGameState.Get())
	{
		RoundState->OnKillFeed.Remove(KillFeedHandle);
	}
	BoundGameState.Reset();
	Super::NativeDestruct();
}

// ======================================================================
// まん中の少し下:拾い武器の「[E] 〜を拾う」
// ======================================================================

void UFPSRoundHUDWidget::UpdatePickupPrompt()
{
	if (!PickupPromptText)
	{
		return;
	}

	// 自分のキャラクターの近くに、拾える武器があるか(観戦中はキャラクターがいないので出ない)
	const AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(GetOwningPlayerPawn());
	const AWeaponPickup* Pickup = Character ? Character->FindNearbyPickup() : nullptr;
	if (Pickup)
	{
		PickupPromptText->SetText(Pickup->GetPromptText());
		PickupPromptText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		PickupPromptText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

// ======================================================================
// まん中:ヒットマーカー
// ======================================================================

void UFPSRoundHUDWidget::UpdateHitMarker()
{
	if (!HitMarker)
	{
		return;
	}

	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	const float Elapsed = PC ? GetWorld()->GetTimeSeconds() - PC->GetLastHitTime() : 1000.0f;
	if (Elapsed < 0.0f || Elapsed > HitMarkerDuration)
	{
		HitMarker->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	// 当てた直後ははっきり、だんだん消える
	const bool bKill = PC->WasLastHitKill();
	HitMarker->SetVisibility(ESlateVisibility::HitTestInvisible);
	HitMarker->SetRenderOpacity(1.0f - Elapsed / HitMarkerDuration);
	HitMarker->SetRenderScale(FVector2D(bKill ? KillMarkerScale : 1.0f));

	const bool bHeadshot = PC->WasLastHitHeadshot();

	// 色を変える(Text でも Image でも)
	FLinearColor Color = HitMarkerColor;
	if (bKill) {
		Color = KillMarkerColor;
	}
	else if (bHeadshot) {
		Color = HeadshotMarkerColor;
	}
	if (UTextBlock* MarkerText = Cast<UTextBlock>(HitMarker))
	{
		MarkerText->SetColorAndOpacity(FSlateColor(Color));
	}
	else if (UImage* MarkerImage = Cast<UImage>(HitMarker))
	{
		MarkerImage->SetColorAndOpacity(Color);
	}
}

// ======================================================================
// まん中:撃たれた方向
// ======================================================================

void UFPSRoundHUDWidget::UpdateDamageIndicator()
{
	if (!DamageIndicator)
	{
		return;
	}

	APlayerController* OwningPC = GetOwningPlayer();
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(OwningPC);
	const float Elapsed = PC ? GetWorld()->GetTimeSeconds() - PC->GetLastDamagedTime() : 1000.0f;
	if (!PC || Elapsed < 0.0f || Elapsed > DamageIndicatorDuration || !OwningPC->PlayerCameraManager)
	{
		DamageIndicator->SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	// 「今向いている方向」と「撃ってきた相手の方向」の角度の差を出す。
	// 0 度 = 正面(矢印は上)、90 度 = 右、180 度 = うしろ、-90 度 = 左
	const FVector CameraLocation = OwningPC->PlayerCameraManager->GetCameraLocation();
	const float CameraYaw = OwningPC->PlayerCameraManager->GetCameraRotation().Yaw;
	const FVector ToSource = PC->GetLastDamageSourceLocation() - CameraLocation;
	const float SourceYaw = ToSource.Rotation().Yaw;
	const float Angle = FRotator::NormalizeAxis(SourceYaw - CameraYaw);

	// 箱をまん中を中心に回す → 箱の上にのせた矢印が、撃たれた方向を指す。時間がたつとだんだん消える
	DamageIndicator->SetVisibility(ESlateVisibility::HitTestInvisible);
	DamageIndicator->SetRenderTransformAngle(Angle);
	DamageIndicator->SetRenderOpacity(1.0f - Elapsed / DamageIndicatorDuration);
}

// ======================================================================
// 右上:キルログ
// ======================================================================

void UFPSRoundHUDWidget::UpdateKillFeed()
{
	// GameState が届いたら、キルログにつなぐ(1 回だけ)
	AFPSRoundGameState* RoundState = GetWorld() ? GetWorld()->GetGameState<AFPSRoundGameState>() : nullptr;
	if (RoundState && BoundGameState.Get() != RoundState)
	{
		if (AFPSRoundGameState* OldState = BoundGameState.Get())
		{
			OldState->OnKillFeed.Remove(KillFeedHandle);
		}
		KillFeedHandle = RoundState->OnKillFeed.AddUObject(this, &UFPSRoundHUDWidget::HandleKillFeed);
		BoundGameState = RoundState;
	}

	// 古くなった行を消す
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	for (int32 i = KillFeedLines.Num() - 1; i >= 0; --i)
	{
		if (Now - KillFeedLines[i].AddedTime > KillFeedDuration)
		{
			if (UWidget* Line = KillFeedLines[i].Widget.Get())
			{
				Line->RemoveFromParent();
			}
			KillFeedLines.RemoveAt(i);
		}
	}
}

void UFPSRoundHUDWidget::HandleKillFeed(const FKillFeedEntry& Entry)
{
	if (!KillFeedList || !WidgetTree)
	{
		return;
	}

	// 自分から見て、味方 = 青、敵 = 赤
	const AFPSRoundGameState* RoundState = BoundGameState.Get();
	const int32 MyTeam = RoundState ? RoundState->GetViewerTeamId(GetOwningPlayer()) : 0;
	auto TeamColor = [&](int32 Team) { return (Team == MyTeam) ? AllyColor : EnemyColor; };

	// 1 行 = 横の箱 [ 倒した人 ][ [武器] ][ 倒された人 ]
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	auto AddText = [&](const FString& Text, const FLinearColor& Color)
	{
		UTextBlock* TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		TextBlock->SetText(FText::FromString(Text));
		TextBlock->SetColorAndOpacity(FSlateColor(Color));
		FSlateFontInfo Font = TextBlock->GetFont();
		Font.Size = KillFeedFontSize;
		TextBlock->SetFont(Font);
		TextBlock->SetShadowOffset(FVector2D(1.0f, 1.0f));   // 明るい背景でも読めるように影を付ける
		TextBlock->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
		if (UHorizontalBoxSlot* TextSlot = Line->AddChildToHorizontalBox(TextBlock))
		{
			TextSlot->SetPadding(FMargin(4.0f, 0.0f));
		}
	};

	if (!Entry.KillerName.IsEmpty())
	{
		AddText(Entry.KillerName, TeamColor(Entry.KillerTeam));
	}
	const FString Weapon = Entry.WeaponName.IsEmpty() ? FString(TEXT("[ × ]")) : FString::Printf(TEXT("[%s]"), *Entry.WeaponName.ToString());
	AddText(Weapon, FLinearColor::White);
	if (Entry.bHeadshot && !KillFeedHeadshotText.IsEmpty())
	{
		AddText(KillFeedHeadshotText, HeadshotMarkerColor);
	}
	AddText(Entry.VictimName, TeamColor(Entry.VictimTeam));

	// 箱に入れる(新しい行は下に増える)。Vertical Box なら右にそろえる
	if (UVerticalBoxSlot* LineSlot = Cast<UVerticalBoxSlot>(KillFeedList->AddChild(Line)))
	{
		LineSlot->SetHorizontalAlignment(HAlign_Right);
		LineSlot->SetPadding(FMargin(0.0f, 2.0f));
	}

	FKillFeedLine NewLine;
	NewLine.Widget = Line;
	NewLine.AddedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	KillFeedLines.Add(NewLine);

	// 多すぎたら、いちばん古い行を消す
	while (KillFeedLines.Num() > KillFeedMaxLines)
	{
		if (UWidget* Oldest = KillFeedLines[0].Widget.Get())
		{
			Oldest->RemoveFromParent();
		}
		KillFeedLines.RemoveAt(0);
	}
}

// ======================================================================
// 画面の上:ラウンド・スコア・生き残り
// ======================================================================

void UFPSRoundHUDWidget::UpdateTopBar()
{
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	if (!RoundState)
	{
		return;   // クライアントでは、GameState が届くまで少し時間がかかる
	}

	// まん中の文字は、準備画面と武器を選ぶ画面のあいだは消す(どちらの画面にも同じ文字を出しているので)
	if (StatusText)
	{
		const bool bLobby = (RoundState->Phase == ERoundPhase::WaitingToStart);

		// 武器を選ぶ画面が出ているか(FPSPlayerController が画面を出す条件と同じ)
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
		const bool bWeaponSelect = (RoundState->Phase == ERoundPhase::PreRound)
			&& PC && PC->WeaponSelectWidgetClass && RoundState->SelectableWeapons.Num() > 0;

		// 空爆の地点を選ぶ時間も、空爆の画面に残り時間を出しているので消す
		const bool bAirstrikeSelect = (RoundState->Phase == ERoundPhase::AirstrikeSelect);

		StatusText->SetVisibility((bLobby || bWeaponSelect || bAirstrikeSelect) ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}

	// 自分のチームと、相手のチーム(チームは 0 と 1 の 2 つ)
	const int32 MyTeam = RoundState->GetViewerTeamId(GetOwningPlayer());
	const int32 EnemyTeam = (MyTeam == 0) ? 1 : 0;

	// --- ラウンド番号 ---
	if (RoundText)
	{
		FString Round = FString::Printf(TEXT("ROUND %d"), FMath::Max(RoundState->CurrentRound, 1));
		if (RoundState->IsSuddenDeath())
		{
			Round += TEXT("  サドンデス");
		}
		else if (RoundState->IsOvertime())
		{
			Round += TEXT("  延長戦");
		}
		RoundText->SetText(FText::FromString(Round));
	}

	// --- スコア ---
	if (AllyScoreText)
	{
		AllyScoreText->SetText(FText::AsNumber(RoundState->GetTeamScore(MyTeam)));
	}
	if (EnemyScoreText)
	{
		EnemyScoreText->SetText(FText::AsNumber(RoundState->GetTeamScore(EnemyTeam)));
	}

	// --- 生き残り(■) ---
	// 1チームの人数が変わったら(1対1 ↔ 2対2)、■を作り直す
	const int32 TeamSize = FMath::Max(RoundState->TeamSize, 1);
	if (TeamSize != BuiltTeamSize)
	{
		BuiltTeamSize = TeamSize;
		BuildTeamSlots(AllyTeamList, TeamSize, true, AllySlots);
		BuildTeamSlots(EnemyTeamList, TeamSize, false, EnemySlots);
	}

	// 今いるキャラクターから、チームごとに「生きている人の HP の割合」を集める。
	// (倒れたボットは消えるので、「いない人 = 倒れた人」として数える)
	TArray<float> AllyAlive;
	TArray<float> EnemyAlive;
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		const AFPSCharacterBase* Character = *It;
		if (!Character || Character->IsDead())
		{
			continue;
		}
		const float Percent = Character->HealthComponent ? Character->HealthComponent->GetHealthPercent() : 1.0f;
		if (Character->TeamId == MyTeam)
		{
			AllyAlive.Add(Percent);
		}
		else if (Character->TeamId == EnemyTeam)
		{
			EnemyAlive.Add(Percent);
		}
	}

	ApplyTeamSlots(AllySlots, AllyAlive, AllyColor);
	ApplyTeamSlots(EnemySlots, EnemyAlive, EnemyColor);
}

void UFPSRoundHUDWidget::BuildTeamSlots(UPanelWidget* List, int32 Count, bool bWithHealthBar, TArray<FTeamSlotWidgets>& OutSlots)
{
	OutSlots.Reset();
	if (!List || !WidgetTree)
	{
		return;
	}
	List->ClearChildren();

	for (int32 i = 0; i < Count; ++i)
	{
		FTeamSlotWidgets NewSlot;

		// ■1つぶん = 縦の箱 [ ■(Border) / HP バー ]
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

		// ■:Size Box で大きさを決めて、中に色の付いた Border を入れる
		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		IconBox->SetWidthOverride(PlayerIconSize.X);
		IconBox->SetHeightOverride(PlayerIconSize.Y);
		UBorder* Icon = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		IconBox->AddChild(Icon);
		Column->AddChild(IconBox);
		NewSlot.Icon = Icon;

		// 味方だけ、■の下に小さい HP バー
		if (bWithHealthBar)
		{
			USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			BarBox->SetWidthOverride(PlayerIconSize.X);
			BarBox->SetHeightOverride(AllyHealthBarHeight);
			UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
			Bar->SetFillColorAndOpacity(AllyColor);
			BarBox->AddChild(Bar);
			if (UVerticalBoxSlot* BarSlot = Cast<UVerticalBoxSlot>(Column->AddChild(BarBox)))
			{
				BarSlot->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 0.0f));
			}
			NewSlot.HealthBar = Bar;
		}

		// 箱に入れる。Horizontal Box なら、■と■の間を少しあける
		if (UHorizontalBoxSlot* ListSlot = Cast<UHorizontalBoxSlot>(List->AddChild(Column)))
		{
			ListSlot->SetPadding(FMargin(4.0f, 0.0f));
			ListSlot->SetVerticalAlignment(VAlign_Top);
		}

		OutSlots.Add(NewSlot);
	}
}

void UFPSRoundHUDWidget::ApplyTeamSlots(TArray<FTeamSlotWidgets>& Slots, TArray<float> AliveHealthPercents, const FLinearColor& AliveColor)
{
	// HP が多い人から順に並べる(生きている人が左、倒れた人が右になる)
	AliveHealthPercents.Sort([](float A, float B) { return A > B; });

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const bool bAlive = AliveHealthPercents.IsValidIndex(i);
		if (UBorder* Icon = Slots[i].Icon.Get())
		{
			Icon->SetBrushColor(bAlive ? AliveColor : DeadColor);
		}
		if (UProgressBar* Bar = Slots[i].HealthBar.Get())
		{
			Bar->SetPercent(bAlive ? AliveHealthPercents[i] : 0.0f);
		}
	}
}

// ======================================================================
// 左下:自分の HP
// ======================================================================

void UFPSRoundHUDWidget::UpdateHealth()
{
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetOwningPlayerPawn());
	const UHealthComponent* Health = MyCharacter ? MyCharacter->HealthComponent.Get() : nullptr;

	// キャラクターがいない(観戦中など)ときは 0 にする
	const float Percent = Health ? Health->GetHealthPercent() : 0.0f;
	const float Current = Health ? Health->GetCurrentHealth() : 0.0f;

	if (HealthBar)
	{
		HealthBar->SetPercent(Percent);
		HealthBar->SetFillColorAndOpacity(Percent <= LowHealthPercent ? EnemyColor : AllyColor);
	}
	if (HealthText)
	{
		// HP は小数を切り上げて表示する(0.5 残っているのに「0」と出ないように)
		HealthText->SetText(FText::AsNumber(FMath::CeilToInt(Current)));
	}
}

// ======================================================================
// 右下:武器の名前と弾の数
// ======================================================================

void UFPSRoundHUDWidget::UpdateWeapon()
{
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetOwningPlayerPawn());
	const AWeaponBase* Weapon = (MyCharacter && !MyCharacter->IsDead()) ? MyCharacter->CurrentWeapon.Get() : nullptr;

	if (WeaponNameText)
	{
		WeaponNameText->SetText(Weapon ? Weapon->GetDisplayName() : FText::GetEmpty());
	}

	if (AmmoText)
	{
		if (!Weapon)
		{
			AmmoText->SetText(FText::GetEmpty());
		}
		else if (Weapon->IsReloading())
		{
			AmmoText->SetText(FText::FromString(TEXT("リロード中")));
		}
		else if (Weapon->HasInfiniteAmmo())
		{
			AmmoText->SetText(FText::FromString(TEXT("∞")));
		}
		else
		{
			AmmoText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Weapon->GetCurrentAmmo(), Weapon->MagazineSize)));
		}
	}
}
