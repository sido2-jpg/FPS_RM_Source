// FPSPlayerController.cpp

#include "FPSPlayerController.h"
#include "FPSPlayerState.h"
#include "FPSRoundGameMode.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "FPSPlayerCameraManager.h"
#include "FPSSettingsSaveGame.h"
#include "FPSCharacterBase.h"
#include "WeaponBase.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "NameEntryWidget.h"
#include "FPSSettingsWidget.h"
#include "ScoreboardWidget.h"
#include "MatchResultWidget.h"
#include "AirstrikeSelectWidget.h"
#include "FPSSound.h"
#include "Kismet/KismetSystemLibrary.h"
#include "ControlHintsWidget.h"
#include "SpectateInfoWidget.h"

AFPSPlayerController::AFPSPlayerController()
{
	// カメラは、観戦(味方のうしろから見る)ができる FPSPlayerCameraManager を使う。
	// ※ Blueprint 側で別のカメラマネージャーを選んでいると、そちらが使われる
	PlayerCameraManagerClass = AFPSPlayerCameraManager::StaticClass();

	// 名前を入れる画面は、C++ だけで部品を作る UNameEntryWidget を使う(Blueprint で別のものを選んでもよい)
	NameEntryWidgetClass = UNameEntryWidget::StaticClass();

	// 設定画面・スコアボード・リザルト画面も、C++ だけで部品を作る画面を使う
	SettingsWidgetClass = UFPSSettingsWidget::StaticClass();
	ScoreboardWidgetClass = UScoreboardWidget::StaticClass();
	MatchResultWidgetClass = UMatchResultWidget::StaticClass();

	// 空爆の地点を選ぶ画面も、C++ だけで部品を作る画面を使う
	AirstrikeSelectWidgetClass = UAirstrikeSelectWidget::StaticClass();

	// 操作の表示も、C++ だけで部品を作る画面を使う
	ControlHintsWidgetClass = UControlHintsWidget::StaticClass();

	// 観戦と決闘の表示も、C++ だけで部品を作る画面を使う
	SpectateInfoWidgetClass = USpectateInfoWidget::StaticClass();
}

void AFPSPlayerController::RequestAirstrikeTargets(const TArray<FVector2D>& MapPoints, const TArray<float>& Delays)
{
	ServerSetAirstrikeTargets(MapPoints, Delays);
}

void AFPSPlayerController::ServerSetAirstrikeTargets_Implementation(const TArray<FVector2D>& MapPoints, const TArray<float>& Delays)
{
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->SetAirstrikeTargets(this, MapPoints, Delays);
	}
}

void AFPSPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// 感度は「この PC で操作している人」だけが使う
	if (IsLocalController())
	{
		LoadSettings();
	}
}

// ========== 感度 ==========

void AFPSPlayerController::SetShowControlHints(bool bNewShow)
{
	bShowControlHints = bNewShow;
}

void AFPSPlayerController::SetMouseSensitivity(float NewValue)
{
	MouseSensitivity = FMath::Clamp(NewValue, MouseSensitivityRange.X, MouseSensitivityRange.Y);
}

void AFPSPlayerController::SetScopeSensitivityMultiplier(float NewValue)
{
	ScopeSensitivityMultiplier = FMath::Clamp(NewValue, ScopeSensitivityRange.X, ScopeSensitivityRange.Y);
}

void AFPSPlayerController::SetToggleAim(bool bNewToggleAim)
{
	bToggleAim = bNewToggleAim;
}

void AFPSPlayerController::SetCrosshairSettings(const FCrosshairSettings& NewSettings)
{
	// おかしな値が入らないように、決めた範囲に入れる
	CrosshairSettings = NewSettings;
	CrosshairSettings.Size = FMath::Clamp(CrosshairSettings.Size, CrosshairSizeRange.X, CrosshairSizeRange.Y);
	CrosshairSettings.ColorIndex = FMath::Clamp(CrosshairSettings.ColorIndex, 0, UCrosshairWidget::GetColorCount() - 1);
	if (CrosshairSettings.Type >= ECrosshairType::Count)
	{
		CrosshairSettings.Type = ECrosshairType::GapCross;
	}
}

void AFPSPlayerController::SetFieldOfView(float NewFieldOfView)
{
	// 視野角は FPSPlayerCameraManager が毎フレーム読んで、カメラに入れる
	FieldOfView = FMath::Clamp(NewFieldOfView, FieldOfViewRange.X, FieldOfViewRange.Y);
}

void AFPSPlayerController::SetBrightness(float NewBrightness)
{
	// 明るさは FPSPlayerCameraManager が毎フレーム読んで、自分の画面にかける
	Brightness = FMath::Clamp(NewBrightness, BrightnessRange.X, BrightnessRange.Y);
}

void AFPSPlayerController::SetScreenShakeScale(float NewScale) {
	ScreenShakeScale = FMath::Clamp(NewScale, ScreenShakeRange.X, ScreenShakeRange.Y);
}
void AFPSPlayerController::ClientPlayScreenShake_Implementation(const FFPSScreenShake& Shake) {
	AFPSPlayerCameraManager* Camera = Cast<AFPSPlayerCameraManager>(PlayerCameraManager);
	if (!Camera) {
		return;
	}
	Camera->AddScreenShake(Shake);
}

float AFPSPlayerController::GetLookSensitivityScale() const
{
	float Scale = MouseSensitivity;

	// スコープをのぞいているなら、スコープ感度と、ズームの分をかける。
	// ズームすると同じ角度でも画面の上では大きく動いて見えるので、「ズーム後の視野 ÷ ふだんの視野」をかけて、
	// スコープ感度 1.0 のときに、ふだんと同じ感覚で狙えるようにする
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetPawn());
	if (MyCharacter && MyCharacter->IsAiming() && MyCharacter->CurrentWeapon && MyCharacter->CurrentWeapon->bHasScope && PlayerCameraManager)
	{
		const AFPSPlayerCameraManager* FPSCamera = Cast<AFPSPlayerCameraManager>(PlayerCameraManager);
		const float NormalFOV = FMath::Max(FPSCamera ? FPSCamera->GetBaseFOV() : PlayerCameraManager->DefaultFOV, 1.0f);
		const float ZoomRatio = MyCharacter->CurrentWeapon->ScopeFOV / NormalFOV;
		Scale *= ScopeSensitivityMultiplier * ZoomRatio;
	}
	return Scale;
}

void AFPSPlayerController::LoadSettings()
{
	// 保存したファイルがあれば読みこむ(はじめての PC なら、最初の値 1.0 のまま)
	if (UGameplayStatics::DoesSaveGameExist(UFPSSettingsSaveGame::SlotName, 0))
	{
		if (const UFPSSettingsSaveGame* Saved = Cast<UFPSSettingsSaveGame>(
			UGameplayStatics::LoadGameFromSlot(UFPSSettingsSaveGame::SlotName, 0)))
		{
			SetMouseSensitivity(Saved->MouseSensitivity);
			SetScopeSensitivityMultiplier(Saved->ScopeSensitivityMultiplier);
			SetToggleAim(Saved->bToggleAim);
			SavedPlayerName = Saved->PlayerName;

			// 音量(この PC だけ)。音を鳴らす FPSSound に入れる
			FPSSound::SetMasterVolume(Saved->MasterVolume);
			for (int32 i = 0; i < Saved->CategoryVolumes.Num() && i < static_cast<int32>(EFPSSoundCategory::Count); ++i)
			{
				FPSSound::SetCategoryVolume(static_cast<EFPSSoundCategory>(i), Saved->CategoryVolumes[i]);
			}
			FPSSound::SetOwnFootstepVolume(Saved->OwnFootstepVolume);

			// 照準・視野角
			SetCrosshairSettings(Saved->Crosshair);
			SetFieldOfView(Saved->FieldOfView);

			// 画面の明るさ
			SetBrightness(Saved->Brightness);

			// 操作の表示
			SetShowControlHints(Saved->bShowControlHints);

			SetScreenShakeScale(Saved->ScreenShakeScale);
		}
	}
}

void AFPSPlayerController::SaveSettings()
{
	if (!IsLocalController())
	{
		return;
	}

	UFPSSettingsSaveGame* Save = Cast<UFPSSettingsSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UFPSSettingsSaveGame::StaticClass()));
	if (Save)
	{
		Save->MouseSensitivity = MouseSensitivity;
		Save->ScopeSensitivityMultiplier = ScopeSensitivityMultiplier;
		Save->bToggleAim = bToggleAim;
		Save->PlayerName = SavedPlayerName;   // 名前も一緒に保存する(ここで入れないと、感度を保存したときに名前が消える)

		// 音量
		Save->MasterVolume = FPSSound::GetMasterVolume();
		for (int32 i = 0; i < static_cast<int32>(EFPSSoundCategory::Count); ++i)
		{
			Save->CategoryVolumes.Add(FPSSound::GetCategoryVolume(static_cast<EFPSSoundCategory>(i)));
		}
		Save->OwnFootstepVolume = FPSSound::GetOwnFootstepVolume();

		// 照準・視野角
		Save->Crosshair = CrosshairSettings;
		Save->FieldOfView = FieldOfView;
		Save->Brightness = Brightness;
		Save->bShowControlHints = bShowControlHints;

		Save->ScreenShakeScale = ScreenShakeScale;
		UGameplayStatics::SaveGameToSlot(Save, UFPSSettingsSaveGame::SlotName, 0);
	}
}

// ========== 名前 ==========

bool AFPSPlayerController::ConfirmPlayerName(const FString& NewName)
{
	// 整えて(前後の空白・長すぎ)、空なら決めない
	const FString CleanName = AFPSRoundGameMode::SanitizePlayerName(NewName);
	if (CleanName.IsEmpty())
	{
		return false;
	}

	// PC に保存する(次に起動したとき、最初から入っている)
	SavedPlayerName = CleanName;
	SaveSettings();

	// サーバーに送る(SetName → ServerChangeName → サーバーの GameMode::ChangeName)。
	// サーバーが、ほかの人と同じ名前なら「2」などを付けてから、全員の PC に送る
	SetName(CleanName);

	// 名前の画面を消して、今のフェーズの画面(準備画面など)を出す
	bNameConfirmed = true;
	HideWidget(NameEntryWidget);
	if (const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>())
	{
		ApplyPhaseToUI(RoundState->Phase);
	}
	else
	{
		ApplyInputMode();
	}
	return true;
}

void AFPSPlayerController::RequestReady()
{
	// サーバーに「準備OK」を送る(ホストの PC なら、そのままサーバーとして実行される)
	ServerSetReady(true);
}

void AFPSPlayerController::ServerSetReady_Implementation(bool bReady)
{
	// ここはサーバーで動く。GameMode に「このプレイヤーが準備OK」と伝える
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->SetPlayerReady(this, bReady);
	}
}

void AFPSPlayerController::RequestSelectWeapon(int32 WeaponIndex)
{
	// サーバーに「この武器にしたい」を送る。本当に持ちかえるかは、サーバー(GameMode)が決める
	ServerSelectWeapon(WeaponIndex);
}

void AFPSPlayerController::ServerSelectWeapon_Implementation(int32 WeaponIndex)
{
	// ここはサーバーで動く
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->SelectWeapon(this, WeaponIndex);
	}
}

void AFPSPlayerController::RequestSkipCountdown()
{
	ServerSkipCountdown();
}

void AFPSPlayerController::ServerSkipCountdown_Implementation()
{
	// ここはサーバーで動く
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->RequestSkipCountdown(this);
	}
}

void AFPSPlayerController::SetSensitivityMenuOpen(bool bOpen)
{
	if (bSensitivityMenuOpen == bOpen)
	{
		return;
	}
	bSensitivityMenuOpen = bOpen;

	// 閉じたら、視点のテストも終わり
	if (!bOpen && bTestingLook)
	{
		bTestingLook = false;
		ApplyInputMode();
	}

	// 感度を変えているあいだも、カウントダウンは止めない(止めたいときは「カウントダウン停止」ボタン)
}

// ========== カウントダウン停止 ==========

void AFPSPlayerController::ToggleCountdownPause()
{
	ServerSetCountdownPause(!IsCountdownPausedByMe());
}

bool AFPSPlayerController::IsCountdownPausedByMe() const
{
	const AFPSPlayerState* FPSState = GetPlayerState<AFPSPlayerState>();
	return FPSState && FPSState->bWantsCountdownPause;
}

void AFPSPlayerController::ServerSetCountdownPause_Implementation(bool bPause)
{
	// ここはサーバーで動く。止める / 再開するかはサーバー(GameMode)が決める
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->SetPlayerCountdownPause(this, bPause);
	}
}

// ========== リザルト画面 ==========

void AFPSPlayerController::RequestPlayAgain()
{
	ServerVotePlayAgain();
}

void AFPSPlayerController::ServerVotePlayAgain_Implementation()
{
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->VotePlayAgain(this);
	}
}

void AFPSPlayerController::QuitGameFromResult()
{
	// ゲームを閉じる(参加している人なら、サーバーからぬける。ホストなら、全員の試合が終わる)。
	// エディタのテスト中なら、プレイが止まる
	SaveSettings();
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

// ========== 設定画面・スコアボード ==========

void AFPSPlayerController::OpenSettings()
{
	// 名前を入れる画面が出ているあいだは開かない
	if (NameEntryWidget || SettingsWidget || !SettingsWidgetClass)
	{
		return;
	}
	HideWidget(ScoreboardWidget);
	bTestingLook = false;
	ShowWidget(SettingsWidget, SettingsWidgetClass, 20);   // 20 = 武器を選ぶ画面などより手前
	ApplyInputMode();
}

void AFPSPlayerController::CloseSettings()
{
	if (!SettingsWidget)
	{
		return;
	}
	HideWidget(SettingsWidget);   // 閉じるときに、設定画面が PC に保存する
	ApplyInputMode();
}

void AFPSPlayerController::UpdateMenuKeys()
{
	// --- Esc(エディタのテスト中は F10 も):設定画面を開く ---
	// (エディタでは Esc を押すとプレイが止まってしまうので、テスト用に F10 も使えるようにしている。パッケージ版は Esc だけ)
	// 設定画面を開いているあいだは、キーは設定画面が受け取って、閉じる
	const bool bMenuKeyPressed = WasInputKeyJustPressed(EKeys::Escape) || (GIsEditor && WasInputKeyJustPressed(EKeys::F10));
	if (bMenuKeyPressed && !SettingsWidget)
	{
		OpenSettings();
	}

	// --- Tab:押しているあいだスコアボード(ラウンド開始前・ラウンド中・観戦中・ラウンド終了・マップ切りかえ中) ---
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	const bool bScoreboardPhase = RoundState
		&& (RoundState->Phase == ERoundPhase::PreRound || RoundState->Phase == ERoundPhase::InProgress
			|| RoundState->Phase == ERoundPhase::RoundOver || RoundState->Phase == ERoundPhase::ChangingMap);
	const bool bWantScoreboard = bScoreboardPhase && !SettingsWidget && !NameEntryWidget && IsInputKeyDown(EKeys::Tab);
	if (bWantScoreboard && !ScoreboardWidget)
	{
		ShowWidget(ScoreboardWidget, ScoreboardWidgetClass, 15);   // 15 = 武器を選ぶ画面より手前、設定画面よりうしろ
	}
	else if (!bWantScoreboard && ScoreboardWidget)
	{
		HideWidget(ScoreboardWidget);
	}
}

// ========== ヒットマーカー・撃たれた方向 ==========

void AFPSPlayerController::ClientNotifyHit_Implementation(bool bKilled, bool bHeadshot)
{
	// ここは「撃った人の PC」で動く。HUD が時刻を見て、照準のまわりに × を出す
	LastHitTime = GetWorld()->GetTimeSeconds();
	bLastHitKilled = bKilled;
	bLastHitHeadshot = bHeadshot;

	// 当てた音 / 倒した音(自分だけに聞こえる。倒した音がなければ、当てた音)
	FPSSound::Play2D(this, (bKilled && KillSound.HasSound()) ? KillSound : HitSound);
}

void AFPSPlayerController::ClientNotifyDamaged_Implementation(FVector SourceLocation)
{
	// ここは「撃たれた人の PC」で動く。HUD が時刻と位置を見て、赤い矢印を出す
	LastDamagedTime = GetWorld()->GetTimeSeconds();
	LastDamageSourceLocation = SourceLocation;

	// 撃たれた音(自分だけに聞こえる)
	FPSSound::Play2D(this, DamagedSound);
}

bool AFPSPlayerController::IsReady() const
{
	const AFPSPlayerState* FPSState = GetPlayerState<AFPSPlayerState>();
	return FPSState && FPSState->bIsReady;
}

void AFPSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	// PlayerTick は「自分の PC で操作しているコントローラー」だけで呼ばれる。
	// フェーズが変わったら、準備OK の画面を出したり消したりする
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	if (!RoundState)
	{
		return;   // クライアントでは、GameState が届くまで少し時間がかかる
	}

	if (!bHasLastPhase || RoundState->Phase != LastPhase)
	{
		bHasLastPhase = true;
		LastPhase = RoundState->Phase;
		ApplyPhaseToUI(LastPhase);
	}

	// 準備画面では、ゲームの画面をマウスのボタン(左・右・まん中)で押しているあいだだけ、
	// カーソルを消して視点を動かせる(感度を試すため)。
	// ※ スライダーやボタンを押したときは、画面の部品がクリックを受け取るので、ここでは「押している」にならない
	const bool bAnyMouseButtonDown = IsInputKeyDown(EKeys::LeftMouseButton)
		|| IsInputKeyDown(EKeys::RightMouseButton)
		|| IsInputKeyDown(EKeys::MiddleMouseButton);
	// 視点を試せるのは「準備画面」か「武器選択画面の感度変更」を開いているときだけ(設定画面を開いているときはだめ)
	const bool bCanTestLook = !SettingsWidget && (ReadyWidget || (WeaponSelectWidget && bSensitivityMenuOpen));
	const bool bWantsTestLook = bCanTestLook && bAnyMouseButtonDown;
	if (bWantsTestLook != bTestingLook)
	{
		bTestingLook = bWantsTestLook;
		ApplyInputMode();
	}

	// Esc で設定画面、Tab でスコアボード
	UpdateMenuKeys();

	// F で剣のぶった切り、Q で剣のワープ
	UpdateSwordKeys();

	// 操作の表示を出す / 消す
	UpdateControlHints();

	// 観戦中の左クリックと、観戦・決闘の表示
	UpdateSpectateKeys();
	UpdateSpectateInfo();
}

void AFPSPlayerController::UpdateSpectateKeys()
{
	if (SettingsWidget || NameEntryWidget || MatchResultWidget || AirstrikeSelectWidget)
	{
		return;
	}
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetPawn());
	if (!MyCharacter || !MyCharacter->IsDead())
	{
		return;
	}
	const AFPSPlayerCameraManager* Camera = Cast<AFPSPlayerCameraManager>(PlayerCameraManager);
	if (!Camera || !Camera->IsSpectatingOther())
	{
		return;
	}

	if (WasInputKeyJustPressed(SpectateNextKey))
	{
		ServerSpectateNext();
	}
	// 次の味方を見るキー(左クリック)が押されたら、サーバーに「次の味方を見たい」をたのむ

}

void AFPSPlayerController::ServerSpectateNext_Implementation()
{
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->SpectateNextTeammate(this);
	}
}

void AFPSPlayerController::UpdateSpectateInfo()
{
	// 名前を決めるまでは出さない。何を出すか(決闘中か・観戦中か)は、画面(USpectateInfoWidget)が自分で決める
	const bool bWantInfo = SpectateInfoWidgetClass && (!bAskPlayerName || bNameConfirmed);
	if (bWantInfo && !SpectateInfoWidget)
	{
		ShowWidget(SpectateInfoWidget, SpectateInfoWidgetClass, 4);
	}
	else if (!bWantInfo && SpectateInfoWidget)
	{
		HideWidget(SpectateInfoWidget);
	}
}

void AFPSPlayerController::UpdateControlHints()
{
	// 名前を決めるまでは出さない(名前を入れる画面だけにする)。
	// どの行を出すか・ラウンド中かどうかは、操作の表示の画面(UControlHintsWidget)が自分で決める
	const bool bWantHints = bShowControlHints && ControlHintsWidgetClass && (!bAskPlayerName || bNameConfirmed);
	if (bWantHints && !ControlHintsWidget)
	{
		ShowWidget(ControlHintsWidget, ControlHintsWidgetClass, 5);
	}
	else if (!bWantHints && ControlHintsWidget)
	{
		HideWidget(ControlHintsWidget);
	}
}

void AFPSPlayerController::UpdateSwordKeys()
{
	if (SettingsWidget || NameEntryWidget || MatchResultWidget || AirstrikeSelectWidget)
	{
		return;
	}
	AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(GetPawn());
	if (!MyCharacter)
	{
		return;
	}
	if (WasInputKeyJustPressed(SwordCleaveKey))
	{
		MyCharacter->SwordCleave();
	}
	if (WasInputKeyJustPressed(SwordWarpKey))
	{
		MyCharacter->SwordWarp();
	}
	if (WasInputKeyJustPressed(SwordDuelKey))
	{
		MyCharacter->SwordDuel();
	}
	if (WasInputKeyJustPressed(TruckTeleportKey))
	{
		MyCharacter->TruckTeleport();
	}
}

void AFPSPlayerController::ApplyPhaseToUI(ERoundPhase NewPhase)
{
	// まだ名前を決めていなければ、名前を入れる画面だけを出す(準備画面や武器を選ぶ画面は、決めてから)
	if (bAskPlayerName && !bNameConfirmed && NameEntryWidgetClass)
	{
		HideWidget(ReadyWidget);
		HideWidget(WeaponSelectWidget);
		HideWidget(MatchResultWidget);
		HideWidget(ScoreboardWidget);
		HideWidget(SettingsWidget);
		HideWidget(AirstrikeSelectWidget);
		bTestingLook = false;
		ShowWidget(NameEntryWidget, NameEntryWidgetClass);
		ApplyInputMode();
		return;
	}

	// 準備画面のときだけ、準備OK のボタンを出す
	if (NewPhase == ERoundPhase::WaitingToStart)
	{
		ShowWidget(ReadyWidget, ReadyWidgetClass);
	}
	else
	{
		HideWidget(ReadyWidget);
	}

	// ラウンド開始前(カウントダウン中)のときだけ、武器を選ぶ画面を出す
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	const bool bCanSelectWeapon = (NewPhase == ERoundPhase::PreRound) && WeaponSelectWidgetClass
		&& RoundState && RoundState->SelectableWeapons.Num() > 0;
	if (bCanSelectWeapon)
	{
		ShowWidget(WeaponSelectWidget, WeaponSelectWidgetClass);
	}
	else
	{
		HideWidget(WeaponSelectWidget);
	}

	// 「空爆の地点を選ぶ時間」のときだけ、空爆の画面を出す
	if (NewPhase == ERoundPhase::AirstrikeSelect)
	{
		HideWidget(ScoreboardWidget);
		ShowWidget(AirstrikeSelectWidget, AirstrikeSelectWidgetClass, 14);
	}
	else
	{
		HideWidget(AirstrikeSelectWidget);
	}

	// 試合が終わったら、リザルト画面を出す(準備画面にもどったら消す)
	if (NewPhase == ERoundPhase::MatchOver)
	{
		HideWidget(ScoreboardWidget);
		ShowWidget(MatchResultWidget, MatchResultWidgetClass, 12);
	}
	else
	{
		HideWidget(MatchResultWidget);
	}

	// 武器選択画面が消えたら、感度変更も閉じたことにする
	if (!WeaponSelectWidget)
	{
		bSensitivityMenuOpen = false;
	}

	// 準備画面も感度変更も出ていなければ、視点のテストも終わり
	if (!ReadyWidget && !bSensitivityMenuOpen)
	{
		bTestingLook = false;
	}

	ApplyInputMode();
}

void AFPSPlayerController::ApplyInputMode()
{
	// --- 名前を入れる画面:画面だけを操作する(キーを打ってもキャラクターは動かない)。入力欄にすぐ打てるようにする ---
	if (NameEntryWidget)
	{
		SetShowMouseCursor(true);
		FInputModeUIOnly InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		const UNameEntryWidget* NameWidget = Cast<UNameEntryWidget>(NameEntryWidget);
		if (UWidget* FocusTarget = NameWidget ? NameWidget->GetFocusTarget() : nullptr)
		{
			InputMode.SetWidgetToFocus(FocusTarget->TakeWidget());
		}
		SetInputMode(InputMode);
		return;
	}

	// --- 設定画面:画面だけを操作する(キーボードの入力は設定画面が受け取る。Esc で閉じる) ---
	if (SettingsWidget)
	{
		SetShowMouseCursor(true);
		FInputModeUIOnly InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetWidgetToFocus(SettingsWidget->TakeWidget());
		SetInputMode(InputMode);
		return;
	}

	// --- リザルト画面:画面だけを操作する(ボタンを押すだけ) ---
	if (MatchResultWidget)
	{
		SetShowMouseCursor(true);
		FInputModeUIOnly InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
		return;
	}

	// --- 空爆の地点を選ぶ画面:画面だけを操作する(地図をクリックする) ---
	if (AirstrikeSelectWidget)
	{
		SetShowMouseCursor(true);
		FInputModeUIOnly InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetWidgetToFocus(AirstrikeSelectWidget->TakeWidget());
		SetInputMode(InputMode);
		return;
	}

	// 画面(準備OK・武器を選ぶ)が出ていて、視点のテスト中でなければ、マウスカーソルを出してクリックできるようにする
	if ((ReadyWidget || WeaponSelectWidget) && !bTestingLook)
	{
		SetShowMouseCursor(true);
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);
	}
	else
	{
		// --- 試合中・視点のテスト中:いつもの操作(カーソルなし) ---
		SetShowMouseCursor(false);
		SetInputMode(FInputModeGameOnly());
	}
}

void AFPSPlayerController::ShowWidget(TObjectPtr<UUserWidget>& Widget, TSubclassOf<UUserWidget> WidgetClass, int32 ZOrder)
{
	if (Widget || !WidgetClass)
	{
		return;
	}

	Widget = CreateWidget<UUserWidget>(this, WidgetClass);
	if (Widget)
	{
		Widget->AddToViewport(ZOrder);   // 大きいほど手前(10 = ほかの HUD より手前)
	}
}

void AFPSPlayerController::HideWidget(TObjectPtr<UUserWidget>& Widget)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
}

void AFPSPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideWidget(ReadyWidget);
	HideWidget(WeaponSelectWidget);
	HideWidget(NameEntryWidget);
	HideWidget(SettingsWidget);
	HideWidget(ScoreboardWidget);
	HideWidget(MatchResultWidget);
	HideWidget(AirstrikeSelectWidget);
	HideWidget(ControlHintsWidget);
	HideWidget(SpectateInfoWidget);
	Super::EndPlay(EndPlayReason);
}
