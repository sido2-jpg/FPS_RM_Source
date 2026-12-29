// FPSPlayerState.h
// プレイヤー1人ぶんの「状態」。PlayerState は全員の PC に送られる(レプリケーション)ので、
// 「誰が準備OKを押したか」をみんなで共有できる。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "FPSPlayerState.generated.h"

class AWeaponBase;

UCLASS()
class FPS_RM_API AFPSPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	/** 準備OK を押したか(サーバーが書きかえて、全員に送られる) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Lobby")
	bool bIsReady = false;

	/**
	 * このプレイヤーのチーム番号(サーバーの GameMode が決めて、全員に送られる)。
	 * キャラクターが倒れて消えたあとでも、どのチームか分かるように、ここにも持っておく
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Team")
	int32 TeamId = 0;

	/**
	 * 武器を選ぶ画面で選んだ武器(サーバーが書きかえて、全員に送られる)。
	 * PlayerState は試合中ずっと残るので、次のラウンドでも同じ武器になる。空なら、まだ選んでいない
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Weapon")
	TSubclassOf<AWeaponBase> SelectedWeaponClass;

	/**
	 * ラウンド開始前に「もう行けます!」を押したか(サーバーが書きかえて、全員に送られる)。
	 * 毎ラウンドの始めに false に戻る
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	bool bWantsToSkipCountdown = false;

	/**
	 * ラウンド開始前に「カウントダウン停止」を押しているか(サーバーが書きかえて、全員に送られる)。
	 * 1人でも押していると、カウントダウンが止まる。止めた人がもう一度押すと解除(全員が解除したら再開)。
	 * 毎ラウンドの始めに false に戻る(前の「感度変更を開くと止まる」しくみの代わり)
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	bool bWantsCountdownPause = false;

	/**
	 * 試合後のリザルト画面で「もう一度遊ぶ」を押したか(サーバーが書きかえて、全員に送られる)。
	 * 全員が押すか、時間がたったら準備画面へ。準備画面にもどると false に戻る
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	bool bVotedPlayAgain = false;

	/**
	 * 空爆で、このプレイヤーが決められる地点の数(サーバーが決めて、全員に送られる)。
	 * ふつうは 1。人間 1 人 + ボットのチームなら、ボットの分も決めるので 2。空爆のラウンドでなければ 0
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Airstrike")
	int32 AirstrikeSlots = 0;

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
