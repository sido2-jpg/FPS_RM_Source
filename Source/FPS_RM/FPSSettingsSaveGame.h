// FPSSettingsSaveGame.h
// プレイヤーの設定(マウス感度など)を、PC に保存するためのクラス。
// SaveGame = 「ゲームのデータをファイルに書いておく」ための UE のしくみ。
// 保存先はプロジェクトの Saved/SaveGames/ の中(Git には入らない)なので、PC ごとに別の設定になる。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "CrosshairWidget.h"
#include "FPSSettingsSaveGame.generated.h"

UCLASS()
class FPS_RM_API UFPSSettingsSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** 保存するファイルの名前 */
	static const FString SlotName;

	/** マウス感度(1.0 = もとの速さ) */
	UPROPERTY()
	float MouseSensitivity = 1.0f;

	/** スコープ感度(スコープをのぞいているとき、マウス感度の何倍にするか) */
	UPROPERTY()
	float ScopeSensitivityMultiplier = 1.0f;

	/** スコープの操作。false = 押しているあいだのぞく、true = 1回押すと切りかえ */
	UPROPERTY()
	bool bToggleAim = false;

	/** 前に入れたプレイヤーの名前(次に起動したとき、名前を入れる画面に最初から入れておく) */
	UPROPERTY()
	FString PlayerName;

	// ===== 音量(0〜1) =====

	/** 全体の音量(マスターボリューム) */
	UPROPERTY()
	float MasterVolume = 1.0f;

	/** 種類ごとの音量(EFPSSoundCategory の順番:銃声・足音・効果音・BGM) */
	UPROPERTY()
	TArray<float> CategoryVolumes;

	/** 自分の足音・着地の音の大きさ(0〜1。ほかの人の足音を 1 としたとき) */
	UPROPERTY()
	float OwnFootstepVolume = 0.5f;

	// ===== 照準・画面 =====
	// ※ 画質・フレームレートの上限・フルスクリーンは、UE の GameUserSettings(GameUserSettings.ini)に保存する

	/** 照準の設定 */
	UPROPERTY()
	FCrosshairSettings Crosshair;

	/** 視野角(度) */
	UPROPERTY()
	float FieldOfView = 90.0f;

	/** 画面の明るさ(1.0 = マップのまま。前のファイルにはないので、読みこむと 1.0 になる) */
	UPROPERTY()
	float Brightness = 1.0f;

	/** 操作の表示(右下の「[F] ぶった切り」など)を出すか(前のファイルにはないので、読みこむと true = 出す になる) */
	UPROPERTY()
	bool bShowControlHints = true;

	UPROPERTY()
	float ScreenShakeScale = 0.0f;
};
