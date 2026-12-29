// FPSRoundGameMode.h
// ラウンド制の「進行役」。サーバーだけで動く(LAN 対戦ではホストの PC で動く)。
//
//   準備画面(開始待ち)… 全員が「準備OK」を押すまで待つ
//        ↓ 全員押した
//   ラウンド開始前(PreRoundTime 秒)… 全員をスタート地点に出し直す。動けない・撃てない
//        ↓
//   ラウンド中 … どちらかのチームが全滅したら終わり(2対2 なら、2人とも倒されたら負け)
//        ↓
//   ラウンド終了(RoundOverTime 秒)… 勝ったチームに +1
//        ↓
//   勝ちが決まったチームがいれば 試合終了(リザルト画面。全員が「もう一度遊ぶ」か MatchOverTime 秒)→ 準備画面へ
//   いなければ 次のラウンドへ
//
//   勝ちの決まり方(初期設定):11本先取。10対10 になったら延長戦で、2本差をつけたら勝ち。
//   14対14 になったらサドンデスで、次のラウンド(15本目)を取ったチームの勝ち。
//
// マップの切りかえ(Map Rotation):試合の始めにマップの順番をランダムに決めて、
//   Rounds Per Map(6)ラウンドごとに次のマップへ。マップの後半(6 なら 4〜6 ラウンド目)は、
//   チームの出る側(Player / Player2)を入れかえる。
//   切りかえのときは 画面を黒く → 前のマップを消す → 次のマップを全員が読みこむまで待つ → 画面を明るく → ラウンド開始
//
// プレイヤーが途中で入ってきた / 抜けたときも、準備画面に戻る。
//
// チームの人数は TeamSize(1 = 1対1、2 = 2対2)。人数が足りないチームは、ボットで埋める。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FPSRoundGameState.h"
#include "FPSRoundGameMode.generated.h"

class AFPSCharacterBase;
class ABotCharacter;
class AFPSRoundGameState;
class AWeaponBase;
class AWeaponPickup;
class AAirstrikeBomb;
class AAirstrikeArea;
class ATruckTeleportSpot;
class UWorld;
class ULevel;
class ULevelStreaming;

/** マップのリストの 1 行ぶん(どのレベルか + 画面に出す名前) */
USTRUCT(BlueprintType)
struct FRoundMapInfo
{
	GENERATED_BODY()

	/** マップのレベル(L_Map1 など)。L_Main の「レベル」ウィンドウに、サブレベルとして入っている必要がある */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	TSoftObjectPtr<UWorld> Level;

	/** 画面に出すマップの名前(例:「オリンポス」) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	FText DisplayName;

	/**
	 * このマップで予約爆撃(空爆)を使うか。
	 * ON のマップでは、GameMode の Airstrike Rounds In Map のラウンド(3・6 ラウンド目)に空爆がある。
	 * マップの中に Airstrike Area(選べる範囲の箱)を置いておく必要がある
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	bool bAirstrike = false;
};

/**
 * 空爆の予約 1 つぶん(だれが・どこに・何秒後に落とすか)。サーバーの GameMode だけが使う
 */
struct FAirstrikeRequest
{
	/** 地図の上の点(0〜1)*/
	FVector2D MapPoint = FVector2D(0.5f, 0.5f);

	/** ラウンドが始まってから(動けるようになってから)何秒後に落とすか */
	float Delay = 5.0f;

	/** 落とす人のチーム・戦績の Key・名前・コントローラー */
	int32 CallerTeamId = -1;
	int32 CallerScoreKey = 0;
	FString CallerName;
	TWeakObjectPtr<AController> CallerController;
};

UCLASS()
class FPS_RM_API AFPSRoundGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFPSRoundGameMode();

	// ===== 試合のルール =====

	/**
	 * 何本取ったら試合に勝ちか(11 = 11本先取)。
	 * Overtime Win By Two が ON なら、両チームが「この数 - 1」本(11 なら 10対10)になったら延長戦
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "1"))
	int32 RoundsToWin = 11;

	/** ON なら延長戦あり:10対10 になったら、2本差をつけたチームの勝ち */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	bool bOvertimeWinByTwo = true;

	/**
	 * 延長戦が長引いたとき、両チームがこの本数(14 なら 14対14)になったらサドンデス:次のラウンドを取ったチームの勝ち。
	 * 0 ならサドンデスなし(2本差がつくまで続く)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0"))
	int32 SuddenDeathScore = 14;

	/** ラウンド開始前のカウントダウン(秒)。この間に武器を選ぶ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.0"))
	float PreRoundTime = 15.0f;

	/**
	 * 人間のプレイヤー全員が「もう行けます!」を押したら、カウントダウンの残りをこの秒数にする。
	 * 残りがもうこの秒数以下なら、何もしない(時間がのびることはない)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.0"))
	float SkipCountdownTime = 3.0f;

	/** ラウンド終了後、次のラウンドまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.5"))
	float RoundOverTime = 3.0f;

	/**
	 * 試合終了後のリザルト画面を出しておく、いちばん長い時間(秒)。
	 * 全員が「もう一度遊ぶ」を押すか(やめた人は数えない)、この時間がたったら準備画面に戻る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.5"))
	float MatchOverTime = 60.0f;

	/** アシストになる条件:倒された人の最大 HP の、この割合以上のダメージを与えていた(0.3 = 3 割) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Stats", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AssistDamageRatio = 0.3f;

	/**
	 * 1チームの人数(1 = 1対1、2 = 2対2)。
	 * 起動するときに「?TeamSize=2」を付けると、その数に上書きされる(Host2v2.bat はこれを使う)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "1", ClampMax = "8"))
	int32 TeamSize = 1;

	/** true なら味方の攻撃でもダメージが入る(ふだんは false = 味方には当たってもダメージなし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	bool bFriendlyFire = false;

	/**
	 * true なら、入れる人数を「Team Size × 2 チーム」までにする(2対2 なら 4 人まで)。
	 * それより多く入ろうとした人は、サーバーが断る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round")
	bool bLimitPlayersToTeamSize = true;

	/** 倒されてから、生きている味方の観戦に切りかわるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.0"))
	float SpectateDelay = 2.0f;

	/**
	 * 観戦する味方を切りかえるときに、カメラがなめらかに動く時間(秒)。
	 * 決闘の舞台(35km 先)と外のステージのあいだで切りかえるときは、空を飛んで見えないように、すぐに切りかえる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round", meta = (ClampMin = "0.0"))
	float SpectateSwitchBlendTime = 0.3f;

	/**
	 * 観戦している人が「次の味方を見たい」とたのんだとき(サーバー。PlayerController の ServerSpectateNext から呼ばれる)。
	 * 生きている味方を順番に切りかえる(決闘中の味方もふくむ)。最後の次は最初にもどる
	 */
	void SpectateNextTeammate(APlayerController* PC);

	/** 入れる人数の上限(Team Size × 2 チーム) */
	UFUNCTION(BlueprintPure, Category = "Round")
	int32 GetMaxPlayerCount() const;

	// ===== チームと出現地点 =====

	/** プレイヤーが出てくる Player Start のタグ(Player Start の詳細パネルの「Player Start Tag」) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Teams")
	FName PlayerStartTag = TEXT("Player");

	/**
	 * チーム1(相手側)が出てくる Player Start のタグ。
	 * Bot Start Tag の Player Start も、チーム1 の出現地点として使う
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Teams")
	FName Team1PlayerStartTag = TEXT("Player2");

	/** 前から使っている、ボット用の Player Start のタグ(チーム1 の出現地点として使う) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Teams")
	FName BotStartTag = TEXT("Bot");

	/**
	 * この距離(cm)より近くにキャラクターがいる Player Start は「使用中」とみなして、別の場所を選ぶ。
	 * 同じチームの 2 人が同じ場所に重なって出てこないようにするため
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Teams", meta = (ClampMin = "0.0"))
	float StartOccupiedRadius = 150.0f;

	/**
	 * true なら、1つのマップの「後半」で、チームの出る側(Player / Player2)を入れかえる(攻守交代)。
	 * 例:Rounds Per Map が 6 なら、ラウンド 1〜3 はふつう、4〜6 は入れかえ
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Teams")
	bool bSwapSidesAtHalf = true;

	// ===== マップの切りかえ =====

	/**
	 * 試合で使うマップのリスト。試合の始めに、この順番をランダムに並べかえて、
	 * Rounds Per Map ラウンドごとに次のマップへ進む(全部使ったら、同じ順番でもう1周)。
	 * 空なら、マップは切りかえない(今読みこんでいるマップのまま)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Maps")
	TArray<FRoundMapInfo> MapRotation;

	/** 何ラウンドごとにマップを変えるか(後半の場所の入れかえも、この数の半分で行う) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Maps", meta = (ClampMin = "1"))
	int32 RoundsPerMap = 6;

	/**
	 * テスト用:true なら、エディタで最初から読みこんでいるマップ(Initially Loaded にチェックしたもの)だけで遊ぶ。
	 * マップは切りかえない(場所の入れかえは、ふつうどおり行う)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Maps")
	bool bTestLoadedMapOnly = false;

	/** マップを切りかえるとき、画面が黒くなる / 明るくなるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Maps", meta = (ClampMin = "0.0"))
	float MapFadeTime = 0.5f;

	/**
	 * 次のマップの読みこみを待つ、いちばん長い時間(秒)。
	 * ふつうは全員の PC が読みこみ終わったらすぐに進むが、この時間をこえたら待たずに進む
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Maps", meta = (ClampMin = "1.0"))
	float MapLoadTimeout = 15.0f;

	// ===== ボット =====

	/** 人数が足りないチームに入れるボットの種類(BP_Bot)。空ならボットなし */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Bots")
	TSubclassOf<ABotCharacter> BotClass;

	/**
	 * true なら、人数が Team Size に足りないチームをボットで埋める。
	 * 例:2対2 で 3 人 → 1 人のチームにボットが 1 体入る / 1対1 で 1 人 → 相手がボットになる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Bots")
	bool bFillWithBots = true;

	// ===== 武器を選ぶ =====

	/**
	 * ラウンド開始前に選べる武器(BP_AssaultRifle など)。上から順に画面にボタンが並ぶ。
	 * ボットは毎ラウンド、この中からランダムに選ぶ。
	 * 空なら武器は選べない(キャラクターの Weapon Class のまま)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Weapons")
	TArray<TSubclassOf<AWeaponBase>> SelectableWeapons;

	/**
	 * プレイヤーが武器を選んだときに呼ばれる(FPSPlayerController のサーバー RPC から。サーバーで動く)。
	 * WeaponIndex = Selectable Weapons の何番目か(0 から)。選べない時間や、おかしな番号なら何もしない
	 */
	void SelectWeapon(APlayerController* Player, int32 WeaponIndex);

	// ===== レールガンの拾い武器 =====
	// Railgun Start Round ラウンド目から、毎ラウンド Railgun Spawn Chance の確率で、
	// 今のマップの Railgun Spawn Point の中からランダムに 1 か所選んで、拾い武器を出す。
	// 前のラウンドの拾い武器(落ちているものもふくむ)は、ラウンドの始めに全部消える

	/** 出す拾い武器(BP_RailgunPickup)。空なら出さない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Railgun")
	TSubclassOf<AWeaponPickup> RailgunPickupClass;

	/** 何ラウンド目から出るか(テストのときは 1 にすると、すぐ確かめられる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Railgun", meta = (ClampMin = "1"))
	int32 RailgunStartRound = 11;

	/** 1 ラウンドに出る確率(0 〜 1。0.35 = 35%。テストのときは 1 にすると、毎回出る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Railgun", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RailgunSpawnChance = 0.35f;

	/** 拾い武器を、出現場所の目印からどれだけ上に浮かべるか(cm。目印を床に置いたとき、腰の高さくらい) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Railgun")
	float RailgunSpawnHeight = 80.0f;

	// ===== 剣の拾い武器 =====
	// 延長戦(または Sword Test Every Round が ON)のラウンドに、今のマップの Sword Spawn Point
	// (なければ Railgun Spawn Point)の中からランダムに 1 か所選んで、剣を地面に突き刺した形で出す。
	// いつ・どれくらい出すかは未定なので、全部数字で変えられるようにしてある

	/** 出す剣の拾い武器(初期値は C++ の ASwordPickup)。空なら出さない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Sword")
	TSubclassOf<AWeaponPickup> SwordPickupClass;

	/** true なら延長戦のときだけ出す。false なら Sword Start Round ラウンド目から出す */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword")
	bool bSwordOnlyInOvertime = true;

	/** bSwordOnlyInOvertime が false のとき、何ラウンド目から出すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword", meta = (ClampMin = "1"))
	int32 SwordStartRound = 11;

	/** 何ラウンドごとに出すか(2 なら、出る条件になってから 1・3・5 … 回目のラウンド) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword", meta = (ClampMin = "1"))
	int32 SwordRoundInterval = 2;

	/** 出るラウンドに、本当に出る確率(0 〜 1。1 = 必ず出る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SwordSpawnChance = 1.0f;

	/** true なら、レールガンが出たラウンドにも剣を出す(false なら、レールガンが出たラウンドは剣を出さない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword")
	bool bAllowSwordWithRailgun = true;

	/** テスト用:ON なら、毎ラウンド必ず剣を出す(上の条件を全部無視する) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Sword")
	bool bSwordTestEveryRound = false;

	// ===== 剣の決闘 =====
	// 剣を持った人が G キーで、照準の先の敵を決闘の舞台(サブレベル L_Duel。いつも読みこむ)に引きずりこむ。
	// 引きずりこんだ人だけ HP 全回復。どちらかが倒れたら、勝った人は引きずりこむ前の場所に戻る(HP はそのまま + 少し無敵)。
	// 決闘中の 2 人はどちらも生きているので、決闘が終わるまでラウンドは終わらない(今の「生き残りのチーム」の数え方のまま)

	/** 決闘の舞台の、引きずりこんだ人が出る目印の印(L_Duel の TargetPoint の Tags) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Duel")
	FName DuelSpotTagA = TEXT("DuelSpotA");

	/** 決闘の舞台の、引きずりこまれた人が出る目印の印 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Duel")
	FName DuelSpotTagB = TEXT("DuelSpotB");

	/** 決着がついてから、勝った人を元の場所に戻すまでの時間(秒。倒したことがわかるように、少し待つ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Duel", meta = (ClampMin = "0.0"))
	float DuelReturnDelay = 1.5f;

	/** 元の場所に戻ったあと、ダメージを受けない時間(秒。待ちぶせ対策) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Duel", meta = (ClampMin = "0.0"))
	float DuelReturnInvulnerableTime = 2.0f;

	/** キルログに出す文(「○○ 〔決闘〕 ○○」の形で出る) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Duel")
	FText DuelKillFeedName = FText::FromString(TEXT("決闘へ引きずりこんだ"));

	/**
	 * 決闘を始める(サーバー。剣の PerformDuel から呼ばれる)。Puller = 引きずりこんだ人、Target = 引きずりこまれた人。
	 * 始められたら true(もう決闘中・ラウンド中でない・舞台の目印がない なら false)
	 */
	bool StartDuel(AFPSCharacterBase* Puller, AFPSCharacterBase* Target);

	/**
	 * 決闘のアニメの長さ(秒)。G を押してから、決闘の舞台へ飛ぶまで。
	 * このあいだは 2 人とも無敵・攻撃できない。引きずりこむ人は動けない。0 にすると、アニメなしで、すぐ飛ぶ
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Duel", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float DuelIntroTime = 2.5f;

	/**
	 * 決闘のアニメを始める(サーバー。剣の PerformDuel から呼ばれる)。
	 * 始められたら true。Duel Intro Time 秒後に StartDuel で、2 人を決闘の舞台へ飛ばす
	 */
	bool BeginDuelIntro(AFPSCharacterBase* Puller, AFPSCharacterBase* Target);

	/** 今、決闘中か */
	UFUNCTION(BlueprintPure, Category = "Round|Duel")
	bool IsDuelActive() const { return bDuelActive; }

	// ===== トラックのテレポート =====
	// 飛んだ先の目印(ATruckTeleportSpot)は、マップに置く。今のマップに目印があれば、そのマップで T キーのテレポートが使える

	/**
	 * そのチームが飛ぶ、トラックのテレポートの目印(今のマップの中だけ探す)。なければ nullptr。
	 * マップの後半(場所交代)では、スタート地点と同じように、反対側の目印にする
	 */
	ATruckTeleportSpot* FindTruckTeleportSpot(int32 TeamId) const;

	/** 今のマップに、トラックのテレポートの目印が 1 つでもあるか */
	bool HasTruckTeleportSpots() const;

	// ===== 予約爆撃(空爆) =====
	// Map Rotation で bAirstrike が ON のマップの、Airstrike Rounds In Map のラウンドだけ。
	// 武器を選ぶ時間のあとに「空爆の地点を選ぶ時間」(Airstrike Select Time 秒。全員動けない)があって、
	// 選んだ地点に、ラウンドが始まってから選んだ秒数後に爆弾が落ちる

	/** そのマップの中で、何ラウンド目に空爆があるか(6 ラウンドごとなら、3 と 6 = 3・6 ラウンド目) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Airstrike")
	TArray<int32> AirstrikeRoundsInMap = { 3, 6 };

	/** 空爆の地点を選ぶ時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Airstrike", meta = (ClampMin = "1.0"))
	float AirstrikeSelectTime = 10.0f;

	/** 「何秒後に落とすか」で選べる、いちばん短い秒数(X)といちばん長い秒数(Y) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Round|Airstrike")
	FVector2D AirstrikeDelayRange = FVector2D(5.0f, 30.0f);

	/** 落とす爆弾のクラス(初期値は C++ の AAirstrikeBomb。BP を作れば差しかえられる) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Airstrike")
	TSubclassOf<AAirstrikeBomb> AirstrikeBombClass;

	/** キルログに出す、空爆の名前 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Round|Airstrike")
	FText AirstrikeKillFeedName = FText::FromString(TEXT("空爆"));

	/**
	 * プレイヤーが地図で地点を選んだときに呼ばれる(FPSPlayerController のサーバー RPC から。サーバーで動く)。
	 * MapPoints = 地図の上の点(0〜1)、Delays = 何秒後か(MapPoints と同じ順番)。
	 * 前に送った分は、全部この内容に入れかわる。空なら辞退
	 */
	void SetAirstrikeTargets(APlayerController* Player, const TArray<FVector2D>& MapPoints, const TArray<float>& Delays);

	/**
	 * プレイヤーが「もう行けます!」を押したときに呼ばれる(FPSPlayerController のサーバー RPC から。サーバーで動く)。
	 * 人間のプレイヤー全員が押したら、カウントダウンの残りを Skip Countdown Time 秒にする
	 */
	void RequestSkipCountdown(APlayerController* Player);

	/**
	 * プレイヤーが「カウントダウン停止 / 再開」を押したときに呼ばれる(FPSPlayerController のサーバー RPC から)。
	 * 1人でも止めていたらカウントダウンを一時停止、全員が解除したら再開する(止めた人しか、その人の分は解除できない)
	 */
	void SetPlayerCountdownPause(APlayerController* Player, bool bPause);

	/**
	 * リザルト画面で「もう一度遊ぶ」を押したときに呼ばれる(FPSPlayerController のサーバー RPC から)。
	 * 人間のプレイヤー全員が押したら、準備画面に戻る
	 */
	void VotePlayAgain(APlayerController* Player);

	/**
	 * キャラクターがダメージを受けたときに呼ばれる(FPSCharacterBase から。サーバー)。
	 * 与えたダメージの合計と、アシストの判定のために覚えておく。Amount = 実際に減った HP
	 */
	void RecordDamage(AFPSCharacterBase* Victim, AActor* Attacker, float Amount);

	/** キャラクターやプレイヤーの、戦績の Key(人間は PlayerId、ボットはマイナスの番号。わからなければ 0) */
	static int32 GetScoreKeyOfActor(const AActor* Actor);

	// ===== ほかのクラスから呼ばれる =====

	/** キャラクターが倒されたときに呼ばれる(FPSCharacterBase から) */
	void OnCharacterDied(AFPSCharacterBase* DeadCharacter, AActor* Killer);

	/** プレイヤーが準備OK を押したときに呼ばれる(FPSPlayerController から) */
	void SetPlayerReady(APlayerController* Player, bool bReady);

	/**
	 * Attacker が Victim にダメージを与えてよいか(HealthComponent から呼ばれる)。
	 * 味方どうしで、bFriendlyFire が false なら false を返す
	 */
	bool CanDamage(const AActor* Attacker, const AActor* Victim) const;

	/** そのキャラクターやコントローラーのチーム番号を調べる(わからなければ -1) */
	static int32 GetTeamOfActor(const AActor* Actor);

	// ===== プレイヤーの名前 =====

	/** 名前の長さの上限(文字数) */
	static constexpr int32 MaxPlayerNameLength = 12;

	/** 名前を整える:前後の空白を消す・改行やタブを消す・長すぎたら切る(空になることもある) */
	static FString SanitizePlayerName(const FString& InName);

	/**
	 * プレイヤーの名前を変える(サーバー)。PlayerController の SetName → ServerChangeName から呼ばれる。
	 * 名前を整えてから、ほかの人と同じ名前なら、うしろに「2」「3」…を付けて区別する
	 */
	virtual void ChangeName(AController* Controller, const FString& NewName, bool bNameChange) override;

protected:
	/** マップを読み込んだときに呼ばれる。起動オプション(?TeamSize=2 など)を読む */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	virtual void StartPlay() override;

	/** 誰かが入ってくる前に呼ばれる(サーバー)。満員なら ErrorMessage に理由を入れて、断る */
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/**
	 * 本当に入る瞬間に呼ばれる(サーバー)。1 人ずつ順番に呼ばれるので、ここでも満員かを調べる。
	 * (PreLogin だけだと、何人かが同時につなぎに来たときに、全員 OK になってしまうことがある)
	 */
	virtual APlayerController* Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal,
		const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/** 満員なら true を返して、OutMessage に断る理由を入れる */
	bool IsServerFull(FString& OutMessage);

	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** プレイヤーの出現地点を選ぶ(チームに合ったタグの Player Start から) */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** 毎回 ChoosePlayerStart で選び直す(前回と同じ場所に固定しない) */
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

	/** プレイヤーが出現した直後に呼ばれる(チーム番号を入れる。選んだ武器があれば持たせる) */
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

	/** 準備画面に戻る(準備OK をリセットして、全員を出し直す) */
	void ReturnToLobby();

	/** 試合のルール(何本先取か・延長・サドンデス・チーム人数)を GameState に書き写す(全員の画面の表示用) */
	void ApplyRulesToGameState();

	/** 全員が準備OK なら、試合を始める */
	void CheckAllPlayersReady();

	/** 試合を最初から始める(スコアを 0 にして、ラウンド 1 へ) */
	void StartMatch();

	/** 次のラウンドへ進む。マップを変える番なら、先にマップを切りかえてから StartRound する */
	void StartNextRound();

	/** 新しいラウンドを始める(全員を出し直して、カウントダウン) */
	void StartRound();

	/** カウントダウンが終わったとき:空爆のラウンドなら「空爆の地点を選ぶ時間」へ、ちがえばラウンド中へ */
	void OnPreRoundFinished();

	/** カウントダウンが終わって、ラウンド中にする(空爆の予約があれば、ここから数え始める) */
	void BeginRoundPlay();

	// ----- 予約爆撃(空爆) -----

	/**
	 * そのラウンドが、今のマップの中で何ラウンド目か(1 から)。
	 * 例:6 ラウンドごとにマップが変わるなら、ラウンド 1〜6 → 1〜6、ラウンド 7 → 1、ラウンド 9 → 3。
	 *
	 */
	int32 GetRoundInMap(int32 Round) const;

	/** そのラウンドに空爆があるか(今のマップが bAirstrike ON で、Airstrike Rounds In Map に入っているラウンド) */
	bool IsAirstrikeRound(int32 Round) const;

	/** 今のマップの中の、空爆の範囲の箱を探す(なければ nullptr) */
	AAirstrikeArea* FindAirstrikeArea() const;

	/** 「空爆の地点を選ぶ時間」を始める(だれが何か所決められるかを決めて、ボットだけのチームの分はランダムに決める) */
	void BeginAirstrikeSelect();

	/** 予約 1 つぶんの爆弾を、地面の真上に出して落とす */
	void SpawnAirstrikeBomb(const FAirstrikeRequest& Request);

	/** 空爆の予約と、落とす時間のタイマーを全部消す(ラウンドの始め・終わり・準備画面へもどるとき) */
	void ClearAirstrikes();

	/** ラウンドを終わらせる。WinnerTeamId = 勝ったチーム(-1 = 引き分け) */
	void EndRound(int32 WinnerTeamId);

	/** 今いるキャラクターを全部消して、プレイヤー(と bSpawnBots ならボット)を出し直す */
	void RespawnEveryone(bool bSpawnBots);

	/** 今いるキャラクター(倒れているものも含む)を全部消す */
	void DestroyAllCharacters();

	/** 拾い武器(落ちているものもふくむ)を全部消す */
	void DestroyAllPickups();

	/** このラウンドにレールガンを出すかを決めて、出すなら今のマップの目印からランダムに 1 か所選んで出す */
	void TrySpawnRailgunPickup();

	/** このラウンドに剣を出すかを決めて、出すなら目印からランダムに 1 か所選んで、地面に突き刺す */
	void TrySpawnSwordPickup();

	// ----- マップの切りかえ -----

	/** マップの切りかえを使うか(Map Rotation が空でなければ使う) */
	bool IsMapRotationEnabled() const { return MapRotation.Num() > 0; }

	/** Map Rotation の Index 番目のマップの「サブレベル」を探す(L_Main に入っていなければ nullptr) */
	ULevelStreaming* GetMapStreamingLevel(int32 MapIndex) const;

	/** 今のマップの、読みこみ済みのレベル(まだ読みこめていない / 切りかえを使っていなければ nullptr) */
	ULevel* GetCurrentMapLevel() const;

	/** 最初から読みこむ設定になっているマップが、Map Rotation の何番目か(なければ INDEX_NONE) */
	int32 FindInitiallyLoadedMapIndex() const;

	/** 試合で使うマップの順番を、ランダムに決める */
	void ShuffleMapOrder();

	/** そのラウンドで使うマップが、Map Rotation の何番目か */
	int32 GetMapIndexForRound(int32 Round) const;

	/** そのラウンドが、マップの後半(場所を入れかえる)か */
	bool IsSecondHalfRound(int32 Round) const;

	/** 今のマップの名前を GameState に書く(全員の画面に出す) */
	void UpdateMapNameOnGameState(int32 MapIndex);

	/** マップの切りかえを始める(画面を黒くする)。bThenLobby なら、終わったあとに準備画面へ */
	void BeginMapChange(int32 NewMapIndex, bool bThenLobby);

	/** 画面が黒くなったあと:キャラクターを消して、前のマップを消し、次のマップを読みこむ */
	void SwapMapLevels();

	/** 0.2 秒ごとに呼ばれる:次のマップを、サーバーと全員の PC が読みこみ終わったか調べる */
	void CheckMapChangeFinished();

	/** マップの切りかえ完了:画面を明るくして、ラウンド(か準備画面)を始める */
	void FinishMapChange();

	/** つないでいる全員の PC(ホスト以外)が、そのレベルを読みこんで表示し終わったか */
	bool AreAllClientsReadyForLevel(const ULevel* Level) const;

	/** 全員の画面を、黒くする(bToBlack = true)/ 明るくもどす(false) */
	void FadeAllCameras(bool bToBlack);

	/** プレイヤーのチーム番号(人数が少ないほうのチームに入る → 0, 1, 0, 1 …) */
	int32 GetTeamForController(const AController* Controller) const;

	/** 指定したタグの付いた Player Start を全部集める */
	void FindPlayerStartsWithTag(FName Tag, TArray<AActor*>& OutStarts) const;

	/**
	 * そのチームの出現地点を 1 つ選ぶ。ほかのキャラクターがいない場所を優先する。
	 * チーム用の Player Start が 1 つもなければ nullptr
	 */
	AActor* ChooseStartForTeam(int32 TeamId) const;

	/** その Player Start の近くに、もうキャラクターがいるか */
	bool IsStartOccupied(const AActor* Start) const;

	/** そのチームにいる人間のプレイヤーの数 */
	int32 CountPlayersInTeam(int32 TeamId) const;

	/** ボットを 1 体出して、チーム番号を入れる(選べる武器があれば、ランダムに 1 つ持たせる) */
	void SpawnBotForTeam(int32 TeamId, int32 SlotIndex = 0);

	/** 「カウントダウン停止」を押している人がいるかを見て、カウントダウンを一時停止 / 再開する */
	void UpdateCountdownPause();

	// ----- 戦績 -----

	/** 戦績を全部 0 にする(試合の始め)。今いる人間のプレイヤーの行を作る */
	void ResetScoreboard();

	/** Key の行を探す。なければ作る(名前・チームは毎回入れ直す) */
	FScoreboardEntry* FindOrAddScoreEntry(int32 Key, const FString& Name, int32 TeamId, bool bIsBot);

	/** キャラクターの行を探す / 作る */
	FScoreboardEntry* FindOrAddScoreEntryForCharacter(const AFPSCharacterBase* Character);

	/** 試合の MVP を決めて GameState に書く(点数 = キル × 100 + アシスト × 50 + ダメージ × 0.5。同点ならデスが少ない人) */
	void DecideMVP();

	/** リザルト画面:人間のプレイヤー全員が「もう一度遊ぶ」を押していたら、準備画面に戻る */
	void CheckPlayAgainVotes();

	/** Selectable Weapons の中に、その武器が入っているか */
	bool IsSelectableWeapon(TSubclassOf<AWeaponBase> WeaponClass) const;

	/**
	 * 倒されたプレイヤーのカメラを、生きている味方に切りかえる。
	 * 見ていた味方も倒されていたら、ほかの生きている味方に切りかえる。
	 * 選ぶときは、決闘の外にいる味方を先に選ぶ(いなければ決闘中の味方)。
	 * bMoveOffDuelists = true(決闘が始まったとき)なら、決闘に引きずりこまれた味方を見ている人を、外の味方に切りかえる
	 */
	void UpdateSpectators(bool bMoveOffDuelists = false);

	/**
	 * そのチームの、生きているキャラクターを 1 人探す(Exclude は除く)。いなければ nullptr。
	 * bOutsideDuelOnly = true なら、決闘中の人は飛ばす
	 */
	AFPSCharacterBase* FindAliveTeammate(int32 TeamId, const AActor* Exclude, bool bOutsideDuelOnly = false) const;

	/** 観戦するカメラを、その味方に切りかえる(決闘の舞台と外をまたぐときは、なめらかにせずにすぐ切りかえる) */
	void SetSpectateTarget(APlayerController* PC, AFPSCharacterBase* NewTarget);

	AFPSRoundGameState* GetRoundGameState() const;

private:
	FTimerHandle PhaseTimerHandle;

	/** マップの切りかえで使うタイマー(黒くなるまで待つ / 読みこみ終わったかを調べる) */
	FTimerHandle MapChangeTimerHandle;

	/** この試合のマップの順番(Map Rotation の番号を並べたもの) */
	TArray<int32> MapOrder;

	/** 今のマップが Map Rotation の何番目か(INDEX_NONE = わからない) */
	int32 CurrentMapIndex = INDEX_NONE;

	/** 切りかえ中に読みこんでいるマップの番号 */
	int32 PendingMapIndex = INDEX_NONE;

	/** マップを切りかえている最中か */
	bool bChangingMap = false;

	/** 切りかえが終わったら、ラウンドではなく準備画面に行くか */
	bool bLobbyAfterMapChange = false;

	/** 次のマップの読みこみを始めた時刻(待ちすぎていないかを調べる) */
	float MapLoadStartTime = 0.0f;

	/** レベルの読みこみ / 消すお願い(LoadStreamLevel)ごとに付ける番号。同じ番号だと2回目が無視されるので、毎回変える */
	int32 NextStreamingRequestId = 1;

	/** プレイヤーごとのチーム番号 */
	TMap<TWeakObjectPtr<AController>, int32> PlayerTeams;

	/**
	 * 今のラウンドで、それぞれのキャラクターが「だれから何ダメージ受けたか」(アシストの判定用)。
	 * [ダメージを受けたキャラクター][与えた人の Key] = ダメージの合計。ラウンドの始めに空にする
	 */
	TMap<TWeakObjectPtr<AFPSCharacterBase>, TMap<int32, float>> DamageTakenThisLife;

	/** 今のラウンドの空爆の予約 */
	TArray<FAirstrikeRequest> AirstrikeRequests;

	/** 爆弾を落とすまでのタイマー(ラウンドが終わったら止める) */
	TArray<FTimerHandle> AirstrikeTimers;

	/** 今のラウンドで使っている、空爆の範囲の箱 */
	TWeakObjectPtr<AAirstrikeArea> ActiveAirstrikeArea;

	/** 剣が出る条件になってから、何ラウンド目か(試合の始めに 0 にもどす) */
	int32 SwordEligibleRoundCount = 0;

	/** このラウンドに、レールガンを出した目印(出していなければ空)。剣を同じ場所に出さないため */
	TWeakObjectPtr<AActor> RailgunPointUsedThisRound;

	// ===== 剣の決闘 =====

	/** 決闘中か(決着がついて、勝った人が戻るまで true) */
	bool bDuelActive = false;

	/** 決闘している 2 人(A = 引きずりこんだ人、B = 引きずりこまれた人) */
	TWeakObjectPtr<AFPSCharacterBase> DuelistA;
	TWeakObjectPtr<AFPSCharacterBase> DuelistB;

	/** 2 人が、引きずりこまれる前にいた場所と向き(勝った人をここに戻す) */
	FTransform DuelReturnA;
	FTransform DuelReturnB;

	/** 勝った人を戻すタイマー */
	FTimerHandle DuelReturnTimerHandle;

	/** 決着がついたか調べる(OnCharacterDied から)。ついていたら、DuelReturnDelay 秒後に勝った人を戻す */
	void CheckDuelFinished(AFPSCharacterBase* DeadCharacter);

	/** 勝った人(Winner)を元の場所に戻して、少し無敵にする。決闘を終わりにする */
	void ReturnDuelWinner(TWeakObjectPtr<AFPSCharacterBase> Winner);

	/** 決闘を全部やめる(ラウンドの始め・準備画面に戻るとき) */
	void ResetDuel();

	// ----- 決闘のアニメ-----

	/** 2 人で決闘を始めてよいか(ラウンド中・まだ決闘していない・2 人とも生きている など)。BeginDuelIntro と StartDuel で使う */
	bool CanStartDuel(const AFPSCharacterBase* Puller, const AFPSCharacterBase* Target) const;

	/** 決闘のアニメ中か */
	bool bDuelIntroActive = false;

	/** 決闘のアニメ中の 2 人 */
	TWeakObjectPtr<AFPSCharacterBase> DuelIntroPuller;
	TWeakObjectPtr<AFPSCharacterBase> DuelIntroTarget;

	/** アニメが終わる時刻に FinishDuelIntro を呼ぶタイマー */
	FTimerHandle DuelIntroTimerHandle;

	/** アニメが終わった:2 人の役目を「なし」にもどして、決闘の舞台へ飛ばす */
	void FinishDuelIntro();

	/** アニメをとちゅうでやめる(ラウンドが終わったときなど)。2 人の役目を「なし」にもどす(舞台へは飛ばさない) */
	void CancelDuelIntro();

	/** Tag の印が付いた物(決闘の舞台の目印)を 1 つ探す。なければ nullptr */
	AActor* FindActorWithTag(FName Tag) const;

	/**
	 * 決闘の舞台の目印を探す。今のマップの中に目印があれば、それを返す。
	 * なければ、いつもの空の舞台(L_Duel)の目印を返す。どこにもなければ nullptr
	 */
	AActor* FindDuelSpot(FName Tag) const;

	/** ダメージを与えた物(キャラクター・武器・弾・コントローラー)から、キャラクターを探す。なければ nullptr */
	static const AFPSCharacterBase* FindCharacterOfActor(const AActor* Actor);
};
