// FPSPlayerController.h
// プレイヤーの「操作する人」を表すクラス。各プレイヤーの PC に 1 つずつある(試合中ずっと残る)。
//   - 準備画面(開始待ち)のときは、準備OK ボタンの Widget とマウスカーソルを自動で出す
//   - ボタンから RequestReady を呼ぶと、サーバーに「準備OK」が送られる
//   - ゲームに入ったら、いちばん最初に「名前を入れる画面」(UNameEntryWidget)を出す。決めるまでは、ほかの画面は出さない

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "FPSRoundGameState.h"
#include "FPSSound.h"
#include "CrosshairWidget.h"
#include "FPSPlayerCameraManager.h"
#include "FPSPlayerController.generated.h"

class UUserWidget;

UCLASS()
class FPS_RM_API AFPSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFPSPlayerController();

	/** 準備画面で出す Widget(準備OK ボタン)。WBP_Ready を設定する */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TSubclassOf<UUserWidget> ReadyWidgetClass;

	/** 準備OK を押したときに呼ぶ(ボタンの On Clicked から) */
	UFUNCTION(BlueprintCallable, Category = "Lobby")
	void RequestReady();

	/** 自分が準備OK を押しているか(サーバーで受け付けられたら true になる) */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	bool IsReady() const;

	// ===== 名前を入れる画面 =====

	/**
	 * ゲームに入ったとき、いちばん最初に出す「名前を入れる画面」。
	 * 初期値は C++ の UNameEntryWidget(部品は全部 C++ が作るので、Blueprint はいらない)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	TSubclassOf<UUserWidget> NameEntryWidgetClass;

	/** false にすると、名前を入れる画面を出さない(テストを早くしたいときなど) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby")
	bool bAskPlayerName = true;

	/**
	 * 名前を決める(名前を入れる画面の OK から呼ばれる)。
	 * PC に保存して、サーバーに送る(サーバーが整えて、ほかの人と同じなら番号を付ける)。
	 * 空の名前なら何もしないで false を返す
	 */
	UFUNCTION(BlueprintCallable, Category = "Lobby")
	bool ConfirmPlayerName(const FString& NewName);

	/** PC に保存してある、前に入れた名前(なければ空) */
	UFUNCTION(BlueprintPure, Category = "Lobby")
	FString GetSavedPlayerName() const { return SavedPlayerName; }

	// ===== 武器を選ぶ画面 =====

	/** ラウンド開始前(カウントダウン中)に出す、武器を選ぶ画面。WBP_WeaponSelect を設定する */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Select")
	TSubclassOf<UUserWidget> WeaponSelectWidgetClass;

	/**
	 * 武器を選ぶ(武器を選ぶ画面のボタンから呼ばれる)。サーバーに「この武器にしたい」が送られる。
	 * WeaponIndex = 選べる武器のリストの何番目か(0 から)
	 */
	UFUNCTION(BlueprintCallable, Category = "Weapon Select")
	void RequestSelectWeapon(int32 WeaponIndex);

	/** 「もう行けます!」を押したときに呼ぶ。サーバーに送られる */
	UFUNCTION(BlueprintCallable, Category = "Weapon Select")
	void RequestSkipCountdown();

	/**
	 * 「カウントダウン停止 / 再開」を押したときに呼ぶ(武器を選ぶ画面・設定画面のボタンから)。
	 * 自分が止めていなければ止める、止めていれば解除する。サーバーに送られる
	 */
	UFUNCTION(BlueprintCallable, Category = "Weapon Select")
	void ToggleCountdownPause();

	/** 自分が「カウントダウン停止」を押しているか */
	UFUNCTION(BlueprintPure, Category = "Weapon Select")
	bool IsCountdownPausedByMe() const;

	// ===== 予約爆撃(空爆)の地点を選ぶ画面 =====

	/** 「空爆の地点を選ぶ時間」に出す画面(初期値は C++ の UAirstrikeSelectWidget。Blueprint はいらない) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Airstrike")
	TSubclassOf<UUserWidget> AirstrikeSelectWidgetClass;

	/**
	 * 空爆の地点を決める(空爆の画面から呼ばれる)。サーバーに送られる。
	 * MapPoints = 地図の上の点(0〜1)、Delays = 何秒後か。空なら辞退
	 */
	UFUNCTION(BlueprintCallable, Category = "Airstrike")
	void RequestAirstrikeTargets(const TArray<FVector2D>& MapPoints, const TArray<float>& Delays);

	// ===== 剣のキー =====

	/** 剣のぶった切りのキー(剣を持っているときだけ使える) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword")
	FKey SwordCleaveKey = EKeys::F;

	/** 剣のワープのキー(剣を持っているときだけ使える) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword")
	FKey SwordWarpKey = EKeys::Q;

	/** 剣の決闘のキー(照準の先の敵を、決闘の舞台に引きずりこむ) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword")
	FKey SwordDuelKey = EKeys::G;

	/** トラックのテレポートのキー(テレポートの目印があるマップ = NEO新宿:ハイウェイだけで使える) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck Teleport")
	FKey TruckTeleportKey = EKeys::T;

	// ===== 観戦 =====
	// 倒されて味方を観戦しているときに、左クリックで見る味方を切りかえる。
	// 画面の上に「決闘中:A vs B」、下に「観戦中:名前」を出す(USpectateInfoWidget)

	/** 観戦中に、見る味方を切りかえるキー */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spectate")
	FKey SpectateNextKey = EKeys::LeftMouseButton;

	/** 観戦と決闘の表示の画面(初期値は C++ の USpectateInfoWidget。Blueprint はいらない) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spectate")
	TSubclassOf<UUserWidget> SpectateInfoWidgetClass;

	/** 「決闘中:A vs B」を、画面の上から何ピクセルはなして出すか(スコアや ROUND の文字と重なったら大きくする) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spectate", meta = (ClampMin = "0.0"))
	float DuelBannerTopOffset = 110.0f;

	/** 「観戦中:名前」を、画面の下から何ピクセルはなして出すか */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateInfoBottomOffset = 120.0f;

	/** 観戦と決闘の表示の文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spectate", meta = (ClampMin = "8", ClampMax = "60"))
	int32 SpectateInfoFontSize = 22;

	// ===== 操作の表示 =====
	// 右下(武器の名前の上)に、「[F] ぶった切り  あと 0.6 秒」のように、今使える操作を小さく出す

	/** 操作の表示の画面(初期値は C++ の UControlHintsWidget。Blueprint はいらない) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Hints")
	TSubclassOf<UUserWidget> ControlHintsWidgetClass;

	/**
	 * 操作の表示を、画面の右下のかどから、どれだけはなすか(X = 右から、Y = 下から。ピクセル)。
	 * 武器の名前(WBP_RoundHUD の WeaponNameText)と重なっていたら、Y を大きくする
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Hints")
	FVector2D ControlHintsOffset = FVector2D(40.0f, 150.0f);

	/** 操作の表示の文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Hints", meta = (ClampMin = "8", ClampMax = "40"))
	int32 ControlHintsFontSize = 15;

	/**
	 * 表示に出す、ガード(右クリック)とリロードのキー。
	 * ※ この 2 つは表示だけ。本当のキーは Enhanced Input(IA_Aim・IA_Reload と IMC)で決まっているので、
	 *    そちらを変えたときは、ここも同じキーに変える
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Hints")
	FKey GuardHintKey = EKeys::RightMouseButton;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Hints")
	FKey ReloadHintKey = EKeys::R;

	/** 操作の表示を出すか(設定画面の「操作の表示」。この PC だけの設定) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	bool IsShowControlHints() const { return bShowControlHints; }

	/** 操作の表示を出すかを変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetShowControlHints(bool bNewShow);

	// ===== 設定画面・スコアボード・リザルト画面(どれも C++ だけで作った画面) =====

	/** 設定画面(初期値は C++ の UFPSSettingsWidget) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TSubclassOf<UUserWidget> SettingsWidgetClass;

	/** Tab キーで出すスコアボード(初期値は C++ の UScoreboardWidget) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TSubclassOf<UUserWidget> ScoreboardWidgetClass;

	/** 試合後のリザルト画面(初期値は C++ の UMatchResultWidget) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	TSubclassOf<UUserWidget> MatchResultWidgetClass;

	/** 設定画面を開く(武器を選ぶ画面の「設定」ボタン、Esc キー) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void OpenSettings();

	/** 設定画面を閉じる */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void CloseSettings();

	/** 設定画面を開いているか */
	UFUNCTION(BlueprintPure, Category = "Settings")
	bool IsSettingsOpen() const { return SettingsWidget != nullptr; }

	/** リザルト画面の「もう一度遊ぶ」。サーバーに送られる */
	UFUNCTION(BlueprintCallable, Category = "Result")
	void RequestPlayAgain();

	/** リザルト画面の「やめる」。ゲームを閉じる(ホストなら、全員の試合が終わる) */
	UFUNCTION(BlueprintCallable, Category = "Result")
	void QuitGameFromResult();

	// ===== 感度(この PC だけの設定。サーバーには送らない) =====

	/** マウス感度(1.0 = もとの速さ) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetMouseSensitivity() const { return MouseSensitivity; }

	/** スコープ感度(スコープをのぞいているとき、マウス感度の何倍にするか) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetScopeSensitivityMultiplier() const { return ScopeSensitivityMultiplier; }

	/** マウス感度を変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetMouseSensitivity(float NewValue);

	/** スコープ感度を変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetScopeSensitivityMultiplier(float NewValue);

	/** 感度を PC に保存する(次に起動したときも同じ感度になる) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SaveSettings();

	/**
	 * 視点を動かすときにかける数字。
	 * ふだんはマウス感度。スコープをのぞいているときは「マウス感度 × スコープ感度 × ズームの分」。
	 * (VALORANT と同じ考え方で、スコープ感度 1.0 なら、ズームしても同じ手の動きで同じくらい狙える)
	 */
	float GetLookSensitivityScale() const;

	/** スコープの操作が「1回押すと切りかえ」か(false なら「押しているあいだ」) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	bool IsToggleAim() const { return bToggleAim; }

	/** スコープの操作を変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetToggleAim(bool bNewToggleAim);

	/** 準備画面・感度変更の画面で、マウスのボタンを押して視点を動かして試しているところか */
	UFUNCTION(BlueprintPure, Category = "Settings")
	bool IsTestingLook() const { return bTestingLook; }

	/**
	 * 武器選択画面の「感度変更」を開く / 閉じる(この PC だけ)。
	 * 「感度変更」ボタンは設定画面を開くので、ふだんは使わない。カウントダウンも止めない
	 */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetSensitivityMenuOpen(bool bOpen);

	/** 武器選択画面の「感度変更」を開いているか */
	UFUNCTION(BlueprintPure, Category = "Settings")
	bool IsSensitivityMenuOpen() const { return bSensitivityMenuOpen; }

	// ===== 照準・視野角(この PC だけの設定) =====

	/** 照準の設定(種類・色・大きさ・黒いふち)。UCrosshairWidget がこれを見て描く */
	UFUNCTION(BlueprintPure, Category = "Settings")
	FCrosshairSettings GetCrosshairSettings() const { return CrosshairSettings; }

	/** 照準の設定を変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetCrosshairSettings(const FCrosshairSettings& NewSettings);

	/** 視野角(度。ズームしていないときに、横にどれだけ広く見えるか) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetFieldOfView() const { return FieldOfView; }

	/** 視野角を変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetFieldOfView(float NewFieldOfView);

	/** 視野角のスライダーで選べる、いちばん小さい値と大きい値(度) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D FieldOfViewRange = FVector2D(80.0f, 110.0f);

	/** 照準の大きさのスライダーで選べる、いちばん小さい値と大きい値(1.0 = ふつう) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D CrosshairSizeRange = FVector2D(0.5f, 3.0f);

	// ===== 画面の明るさ(この PC だけの設定) =====
	// 1.0 = マップのまま。大きいほど「暗い所」が明るくなる(ガンマ。光っている所はあまり変わらない)。
	// FPSPlayerCameraManager が毎フレーム読んで、自分の画面だけにかける(ほかの人の画面には関係ない)

	/** 画面の明るさ(1.0 = マップのまま) */
	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetBrightness() const { return Brightness; }

	/** 画面の明るさを変える(保存はしない。保存は SaveSettings で) */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetBrightness(float NewBrightness);

	/** 明るさのスライダーで選べる、いちばん小さい値と大きい値 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D BrightnessRange = FVector2D(0.5f, 2.0f);

	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetScreenShakeScale() const { return ScreenShakeScale; }
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetScreenShakeScale(float NewScale);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D ScreenShakeRange = FVector2D(0.0f, 1.5f);
	UFUNCTION(Client, Unreliable)
	void ClientPlayScreenShake(const FFPSScreenShake& Shake);

	// ===== ヒットマーカー・撃たれた方向(サーバーから、この人の PC だけに届く) =====

	/** クライアント RPC:自分の弾が敵に当たった(bKilled = その 1 発で倒した、bHeadshot = 頭に当たった) */
	UFUNCTION(Client, Unreliable)
	void ClientNotifyHit(bool bKilled, bool bHeadshot);

	/** クライアント RPC:撃たれた。SourceLocation = 撃ってきた相手の位置 */
	UFUNCTION(Client, Unreliable)
	void ClientNotifyDamaged(FVector SourceLocation);

	// ===== 自分だけに聞こえる音。空のままなら鳴らない =====

	/** 自分の弾が敵に当たったときの音(ヒットマーカーと一緒に鳴る「カチッ」) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	FFPSSound HitSound = FFPSSound(EFPSSoundCategory::Feedback, 0.0f, 0.0f, 0.6f);

	/** 敵を倒したときの音(空なら Hit Sound を鳴らす) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	FFPSSound KillSound = FFPSSound(EFPSSoundCategory::Feedback, 0.0f, 0.0f, 0.9f);

	/** 撃たれたときの音 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	FFPSSound DamagedSound = FFPSSound(EFPSSoundCategory::Feedback, 0.0f, 0.0f, 0.7f);

	/** 最後に当てた時刻(ゲームの時間。まだなら大きなマイナス) */
	float GetLastHitTime() const { return LastHitTime; }

	/** 最後に当てた 1 発で倒したか */
	bool WasLastHitKill() const { return bLastHitKilled; }

	/** 最後に当てた 1 発が頭だったか(HUD がヒットマーカーの色を決めるのに使う) */
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

	/** 最後に撃たれた時刻(ゲームの時間。まだなら大きなマイナス) */
	float GetLastDamagedTime() const { return LastDamagedTime; }

	/** 最後に撃ってきた相手の位置 */
	FVector GetLastDamageSourceLocation() const { return LastDamageSourceLocation; }

	/** マウス感度のスライダーで選べる、いちばん小さい値と大きい値 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D MouseSensitivityRange = FVector2D(0.1f, 3.0f);

	/** スコープ感度のスライダーで選べる、いちばん小さい値と大きい値 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Settings")
	FVector2D ScopeSensitivityRange = FVector2D(0.1f, 2.0f);

protected:
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** サーバー RPC:クライアントから「準備OK」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	/** サーバー RPC:クライアントから「この武器にしたい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSelectWeapon(int32 WeaponIndex);

	/** サーバー RPC:クライアントから「もう行けます!」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSkipCountdown();

	/** サーバー RPC:「カウントダウン停止 / 解除」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSetCountdownPause(bool bPause);

	/** サーバー RPC:リザルト画面の「もう一度遊ぶ」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerVotePlayAgain();

	/** サーバー RPC:空爆の地点をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSetAirstrikeTargets(const TArray<FVector2D>& MapPoints, const TArray<float>& Delays);

	/** フェーズに合わせて、準備OK・武器を選ぶ画面・リザルト画面とマウスカーソルを出す / 消す(この PC だけ) */
	void ApplyPhaseToUI(ERoundPhase NewPhase);

	/** Esc キー・Tab キーを見て、設定画面とスコアボードを出す / 消す(PlayerTick から呼ぶ) */
	void UpdateMenuKeys();

	/** 剣のキー(F・Q)が押されたら、キャラクターにぶった切り / ワープをたのむ(PlayerTick から呼ぶ) */
	void UpdateSwordKeys();

	/** サーバー RPC:「次の味方を観戦したい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSpectateNext();

	/** 観戦中に、切りかえのキー(左クリック)が押されたかを調べる(PlayerTick から呼ぶ) */
	void UpdateSpectateKeys();

	/** 観戦と決闘の表示を出す / 消す(PlayerTick から呼ぶ) */
	void UpdateSpectateInfo();

	/** 設定に合わせて、操作の表示を出す / 消す(PlayerTick から呼ぶ) */
	void UpdateControlHints();

	/** Widget を作って画面に出す(もう出ていれば何もしない)。ZOrder が大きいほど手前 */
	void ShowWidget(TObjectPtr<UUserWidget>& Widget, TSubclassOf<UUserWidget> WidgetClass, int32 ZOrder = 10);

	/** Widget を画面から消す */
	void HideWidget(TObjectPtr<UUserWidget>& Widget);

	/** 今の状態に合わせて、マウスカーソルと操作のモードを決める */
	void ApplyInputMode();

	/** PC に保存してある感度を読みこむ */
	void LoadSettings();

private:
	/** 今出している準備OK の Widget */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ReadyWidget;

	/** 今出している武器を選ぶ画面 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> WeaponSelectWidget;

	/** 今出している名前を入れる画面 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> NameEntryWidget;

	/** 今出している設定画面 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SettingsWidget;

	/** 今出しているスコアボード */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ScoreboardWidget;

	/** 今出しているリザルト画面 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> MatchResultWidget;

	/** 今出している空爆の地点を選ぶ画面 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> AirstrikeSelectWidget;

	/** 今出している操作の表示 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ControlHintsWidget;

	/** 今出している観戦と決闘の表示 */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SpectateInfoWidget;

	/** 操作の表示を出すか(設定画面で変える) */
	bool bShowControlHints = true;

	/** この試合で、もう名前を決めたか(決めるまでは、ほかの画面を出さない) */
	bool bNameConfirmed = false;

	/** PC に保存してある名前 */
	FString SavedPlayerName;

	/** マウス感度 */
	float MouseSensitivity = 1.0f;

	/** スコープ感度(マウス感度の何倍か) */
	float ScopeSensitivityMultiplier = 1.0f;

	/** スコープの操作が「1回押すと切りかえ」か */
	bool bToggleAim = false;

	/** 照準の設定 */
	FCrosshairSettings CrosshairSettings;

	/** 視野角(度) */
	float FieldOfView = 90.0f;

	/** 画面の明るさ(1.0 = マップのまま) */
	float Brightness = 1.0f;

	float ScreenShakeScale = 0.0f;

	/** 準備画面で、右クリックを押して視点を試しているところか */
	bool bTestingLook = false;

	/** 武器選択画面の「感度変更」を開いているか */
	bool bSensitivityMenuOpen = false;

	/** ヒットマーカー・撃たれた方向の記録(HUD が読む) */
	float LastHitTime = -1000.0f;
	bool bLastHitKilled = false;
	bool bLastHitHeadshot = false;
	float LastDamagedTime = -1000.0f;
	FVector LastDamageSourceLocation = FVector::ZeroVector;

	/** 前回のフレームのフェーズ(変わったときだけ UI を更新するため) */
	bool bHasLastPhase = false;
	ERoundPhase LastPhase = ERoundPhase::WaitingToStart;
};
