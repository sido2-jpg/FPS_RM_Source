// FPSRoundGameState.h
// 「今の試合の状態」を持つクラス。
//   - 今のフェーズ(開始前 / ラウンド中 / ラウンド終了 / 試合終了)
//   - 今のラウンド番号、チームごとのスコア、残り時間
// GameState は全員(LAN 対戦なら全プレイヤーの PC)に自動で送られる(レプリケーション)ので、
// どのプレイヤーの画面にも同じスコアや残り時間を表示できる。
// 値を書きかえるのは、サーバーの GameMode(FPSRoundGameMode)だけ。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "FPSRoundGameState.generated.h"

class APlayerController;
class APlayerState;
class AWeaponBase;

/** ラウンドのフェーズ(段階) */
UENUM(BlueprintType)
enum class ERoundPhase : uint8
{
	WaitingToStart	UMETA(DisplayName = "開始待ち"),
	PreRound		UMETA(DisplayName = "ラウンド開始前"),
	InProgress		UMETA(DisplayName = "ラウンド中"),
	RoundOver		UMETA(DisplayName = "ラウンド終了"),
	MatchOver		UMETA(DisplayName = "試合終了"),
	ChangingMap		UMETA(DisplayName = "マップ切りかえ中"),   // 前のマップを消して、次のマップを読みこんでいるところ
	AirstrikeSelect	UMETA(DisplayName = "空爆の地点を選ぶ")   // 武器を選ぶ時間のあと、ラウンド中の前。全員動けない・撃てない
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRoundPhaseChangedSignature, ERoundPhase, NewPhase);

/** キルログ 1 行ぶん(誰が・何の武器で・誰を倒したか) */
USTRUCT(BlueprintType)
struct FKillFeedEntry
{
	GENERATED_BODY()

	/** 倒した人の名前(わからなければ空) */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	FString KillerName;

	/** 倒された人の名前 */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	FString VictimName;

	/** 倒した武器の名前 */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	FText WeaponName;

	/** 倒した人のチーム(わからなければ -1) */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	int32 KillerTeam = -1;

	/** 倒された人のチーム */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	int32 VictimTeam = -1;

	/** 頭に当てて倒したか(true ならキルログに頭の印を出す) */
	UPROPERTY(BlueprintReadOnly, Category = "Kill Feed")
	bool bHeadshot = false;
};

/** キルログが届いたときに呼ばれる(C++ の HUD が受け取る) */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnKillFeedNative, const FKillFeedEntry&);

/**
 * スコアボード 1 行ぶん(1 人ぶんの戦績)。ボットの分もある。
 * 数えるのはサーバーの GameMode。GameState に入れて、全員の PC に送る
 */
USTRUCT(BlueprintType)
struct FScoreboardEntry
{
	GENERATED_BODY()

	/** だれの行かの番号。人間のプレイヤーなら PlayerId(プラス)、ボットならマイナスの番号 */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	int32 Key = 0;

	/** 名前 */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	FString Name;

	/** チーム番号 */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	int32 TeamId = 0;

	/** ボットか */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	bool bIsBot = false;

	/** 倒した数 */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	int32 Kills = 0;

	/** 倒された数 */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	int32 Deaths = 0;

	/** アシスト(倒した人以外で、倒された人の最大 HP の 3 割以上のダメージを与えていた) */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	int32 Assists = 0;

	/** 与えたダメージの合計(実際に減らした HP) */
	UPROPERTY(BlueprintReadOnly, Category = "Scoreboard")
	float Damage = 0.0f;

	/** MVP を決める点数 = キル × 100 + アシスト × 50 + ダメージ × 0.5 */
	float GetMVPScore() const { return Kills * 100.0f + Assists * 50.0f + Damage * 0.5f; }
};

UCLASS()
class FPS_RM_API AFPSRoundGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AFPSRoundGameState();

	// ===== 今の状態(全員に送られる) =====

	/** 今のフェーズ */
	UPROPERTY(ReplicatedUsing = OnRep_Phase, BlueprintReadOnly, Category = "Round")
	ERoundPhase Phase = ERoundPhase::WaitingToStart;

	/** 今のラウンド番号(1 から) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 CurrentRound = 0;

	/** チームごとのスコア(取ったラウンド数)。[0] = チーム0、[1] = チーム1 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	TArray<int32> TeamScores;

	/** 何本取ったら試合に勝ちか(延長戦がなければ、この本数で勝ち) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 RoundsToWin = 11;

	/** 延長戦あり(両チームが RoundsToWin - 1 本になったら、2本差で勝ち) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	bool bOvertimeWinByTwo = true;

	/** 両チームがこの本数になったらサドンデス(次のラウンドを取ったら勝ち)。0 ならなし */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 SuddenDeathScore = 14;

	/** 1チームの人数(1 = 1対1、2 = 2対2)。準備画面の表示に使う */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 TeamSize = 1;

	/**
	 * ラウンド開始前に選べる武器のリスト(GameMode の Selectable Weapons を書き写したもの)。
	 * GameMode はサーバーにしかないので、全員の画面でボタンを作れるように、ここにも持っておく
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Weapons")
	TArray<TSubclassOf<AWeaponBase>> SelectableWeapons;

	/**
	 * 「もう行けます!」を押した人の数(Pressed)と、人間のプレイヤーの数(Total)。
	 * ボットは数に入らない(ボットには PlayerState がないので、PlayerArray に入っていない)
	 */
	UFUNCTION(BlueprintPure, Category = "Round")
	void GetSkipCountdownCount(int32& Pressed, int32& Total) const;

	/** 今、武器を選べるか(ラウンド開始前のカウントダウン中で、選べる武器がある) */
	UFUNCTION(BlueprintPure, Category = "Round|Weapons")
	bool CanSelectWeapon() const { return Phase == ERoundPhase::PreRound && SelectableWeapons.Num() > 0; }

	/** 直前のラウンドで勝ったチーム(-1 = 引き分け) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 LastRoundWinner = -1;

	/** 試合に勝ったチーム(-1 = まだ決まっていない) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	int32 MatchWinner = -1;

	/** 今のフェーズが終わるサーバー時刻(0 = 時間制限なし) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	float PhaseEndServerTime = 0.0f;

	/** カウントダウンが一時停止中か(誰かが「カウントダウン停止」を押している) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	bool bCountdownPaused = false;

	/** カウントダウンを止めている人の名前(「、」区切り。画面に出す) */
	UFUNCTION(BlueprintPure, Category = "Round")
	FString GetCountdownPauserNames() const;

	// ===== 戦績(スコアボード・リザルト画面) =====

	/** 全員の戦績(ボットもふくむ)。試合の始めに 0 にもどる */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Scoreboard")
	TArray<FScoreboardEntry> Scoreboard;

	/** 試合の MVP の Key(0 = まだ決まっていない) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Scoreboard")
	int32 MVPKey = 0;

	/** そのチームの戦績を、キルの多い順(同じなら名前順)に並べて返す */
	void GetSortedTeamEntries(int32 TeamId, TArray<FScoreboardEntry>& OutEntries) const;

	/** Key の行を探す(なければ nullptr) */
	const FScoreboardEntry* FindScoreboardEntry(int32 Key) const;

	/** そのプレイヤーの戦績の Key(PlayerId) */
	static int32 GetScoreKeyOfPlayerState(const APlayerState* PlayerState);

	/** リザルト画面で「もう一度遊ぶ」を押した人の数(Voted)と、人間のプレイヤーの数(Total) */
	void GetPlayAgainCount(int32& Voted, int32& Total) const;

	/** 一時停止したときの残り時間(秒)。一時停止中は、画面にこの秒数を出したままにする */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round")
	float PausedTimeRemaining = 0.0f;

	/**
	 * 今のマップの名前(例:「オリンポス」)。マップ切りかえ中は、これから読みこむマップの名前。
	 * マップの切りかえを使っていなければ空
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Map")
	FText MapDisplayName;

	/** 今のラウンドで、チームの出る側を入れかえているか(マップの後半なら true) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Map")
	bool bSidesSwapped = false;

	/** 今のマップで、トラックのテレポート(T キー)が使えるか(マップにテレポートの目印があれば true) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Map")
	bool bTruckTeleportMap = false;

	// ===== 決闘中の 2 人 =====
	// 決闘の外にいる人の画面に「決闘中:A vs B」を出すために使う。
	// 決闘の舞台は 35km はなれているので、外にいる人の PC には、決闘中の 2 人のキャラクターのデータが届かないことがある
	// (遠くの物は送らないしくみ)。GameState は全員に必ず届くので、名前とチームはここに入れておく。
	// 書きこむのはサーバーの GameMode だけ(StartDuel で入れて、ResetDuel で空にする)

	/** 決闘で引きずりこんだ人の名前(空 = 今は決闘中ではない) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Duel")
	FString DuelNameA;

	/** 決闘で引きずりこまれた人の名前 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Duel")
	FString DuelNameB;

	/** 引きずりこんだ人のチーム(-1 = なし) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Duel")
	int32 DuelTeamA = -1;

	/** 引きずりこまれた人のチーム(-1 = なし) */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Duel")
	int32 DuelTeamB = -1;

	/** 今、決闘中か(名前が入っていれば決闘中) */
	UFUNCTION(BlueprintPure, Category = "Round|Duel")
	bool IsDuelInProgress() const { return !DuelNameA.IsEmpty(); }

	/**
	 * チームの見た目(スキン)の入れかえ(0 か 1)。試合の始めに GameMode がランダムに決める。
	 * キャラクターは「(チーム番号 + これ) を スキンの数 で割ったあまり」番目のスキンを使う
	 * → 試合ごとに、どちらのチームがどちらのスキンになるかが変わる
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Teams")
	int32 TeamSkinOffset = 0;

	/**
	 * 空爆の「何秒後に落とすか」で選べる、いちばん短い秒数(X)といちばん長い秒数(Y)。
	 * GameMode の Airstrike Delay Range を書き写したもの(地図の画面のスライダーに使う)
	 */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Round|Airstrike")
	FVector2D AirstrikeDelayRange = FVector2D(5.0f, 30.0f);

	/** フェーズが変わったときに呼ばれる(HUD の更新や効果音などに使う) */
	UPROPERTY(BlueprintAssignable, Category = "Round")
	FOnRoundPhaseChangedSignature OnPhaseChanged;

	// ===== Blueprint から使う関数 =====

	/** 今のフェーズの残り時間(秒) */
	UFUNCTION(BlueprintPure, Category = "Round")
	float GetPhaseTimeRemaining() const;

	/** チームのスコア */
	UFUNCTION(BlueprintPure, Category = "Round")
	int32 GetTeamScore(int32 TeamId) const;

	/**
	 * 今のスコアで、試合の勝ちが決まったチーム(-1 = まだ決まっていない)。
	 * 11本先取 / 10対10 からは2本差 / 14対14 からはサドンデス、のルールで調べる
	 */
	UFUNCTION(BlueprintPure, Category = "Round")
	int32 GetDecidedMatchWinner() const;

	/** 今は延長戦か(10対10 以上で、まだサドンデスではない) */
	UFUNCTION(BlueprintPure, Category = "Round")
	bool IsOvertime() const;

	/** 今はサドンデスか(14対14 以上。次のラウンドを取ったチームの勝ち) */
	UFUNCTION(BlueprintPure, Category = "Round")
	bool IsSuddenDeath() const;

	/** 撃ってよいか(ラウンド中だけ true) */
	UFUNCTION(BlueprintPure, Category = "Round")
	bool CanFire() const { return Phase == ERoundPhase::InProgress; }

	/** そのプレイヤーのチーム番号(PlayerState → 操作しているキャラクターの順に調べる。わからなければ 0) */
	UFUNCTION(BlueprintPure, Category = "Round")
	int32 GetViewerTeamId(const APlayerController* Viewer) const;

	/**
	 * HUD の真ん中に出す文字(例:「ラウンド 2 開始まで 3」「ラウンド勝利!」「勝利!」)。
	 * Viewer にはそのプレイヤーの PlayerController を渡す(勝ち負けの表示を、見ている人のチームに合わせるため)
	 */
	UFUNCTION(BlueprintPure, Category = "Round")
	FText GetStatusText(const APlayerController* Viewer) const;

	/** HUD の上に出すスコアの文字(例:「ROUND 2   自分 1 - 0 相手」) */
	UFUNCTION(BlueprintPure, Category = "Round")
	FText GetScoreText(const APlayerController* Viewer) const;

	// ===== サーバー(GameMode)だけが呼ぶ =====

	/** フェーズを変える。Duration 秒で終わる(0 なら時間制限なし) */
	void SetPhase(ERoundPhase NewPhase, float Duration);

	/** スコアを全部 0 に戻す */
	void ResetScores();

	/** チームのスコアを 1 増やす */
	void AddTeamScore(int32 TeamId);

	// ===== キルログ =====

	/** 全員の PC に、キルログを 1 行送る(サーバーの GameMode が呼ぶ) */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastKillFeed(const FKillFeedEntry& Entry);

	/** キルログが届いたとき(全員の PC で呼ばれる)。HUD がこれを受け取って画面に出す */
	FOnKillFeedNative OnKillFeed;

	/** キルログが届いたときに呼ばれる(Blueprint で音を鳴らすなどに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Kill Feed")
	void OnKillFeedReceived(const FKillFeedEntry& Entry);

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** クライアントで Phase が変わったときに呼ばれる */
	UFUNCTION()
	void OnRep_Phase();
};
