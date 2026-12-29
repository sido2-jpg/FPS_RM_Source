// BotAIController.h
// ボットの「頭脳」。ThinkInterval 秒ごとに、次のように考える:
//   1. 一番近くて、見えている敵(倒されていない FPSCharacterBase)を探す
//   2. 見えたら、その方を向く。遠ければ近づく
//   3. 見つけてから ReactionTime 秒たったら、撃つ(レールガンはチャージ開始、連射の武器は撃ち続ける)
//   4. 見えなくなったら、撃つのをやめてリロードし、最後に見た場所へ向かう
//   5. 見えないときも、手がかりを集める:
//        - 撃たれたら、撃ってきた相手の場所へ向かう(Bot|Search の React To Damage)
//        - 近くで敵が撃ったら、その場所へ向かう(Hearing Range)
//        - 近くで敵の足音がしたら、その近くへ向かう(Footstep Hearing Range)
//        - 手がかりがなければ、敵のいる場所の近く(少しずらした所)へ探しに行く(Hunt When Idle)

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BotAIController.generated.h"

class AFPSCharacterBase;

UCLASS(Blueprintable)
class FPS_RM_API ABotAIController : public AAIController
{
	GENERATED_BODY()

public:
	ABotAIController();

	// ===== ボットの強さの調整 =====

	/** どこまで遠くが見えるか(cm)。5000 = 50m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "100.0"))
	float SightRange = 5000.0f;

	/** 敵を見つけてから、撃ち始めるまでの時間(秒)。長いほど弱い */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0"))
	float ReactionTime = 0.6f;

	/** いちばん正確になったときの、狙いのブレ(度)。大きいほど外れやすい。武器の Spread Degrees に入る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float AimErrorDegrees = 2.0f;

	/** 撃ち始めたときの、狙いのブレ(度)。ここから AimErrorDegrees まで、だんだん小さくなる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float AimErrorStartDegrees = 6.0f;

	/** 撃ち始めてから、いちばん正確になるまでの時間(秒)。長いほど弱い。0 なら最初から正確 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0"))
	float AimSettleTime = 2.0f;

	/** 続けて撃つ時間(秒)。このあと BurstRestTime 秒休んで、また撃つ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.1"))
	float BurstFireTime = 0.8f;

	/** 撃つのを休む時間(秒)。長いほど弱い。0 なら休まない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0"))
	float BurstRestTime = 0.4f;

	/** 敵にどこまで近づくか(cm)。これより遠いと近づいてくる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.0"))
	float EngageDistance = 1500.0f;

	/** 何秒ごとに考えるか。小さいほど反応が細かい(そのぶん少し重くなる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot", meta = (ClampMin = "0.05"))
	float ThinkInterval = 0.2f;

	// ===== 見えない敵をさがす =====

	/** true なら、撃たれたときに、撃ってきた相手の場所へ向かう */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search")
	bool bReactToDamage = true;

	/** 敵の銃声が聞こえる距離(cm)。4000 = 40m。この中で敵が撃つと、その場所へ向かう。0 なら聞こえない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.0"))
	float HearingRange = 4000.0f;

	/**
	 * 敵の足音が聞こえる距離(cm)。2500 = 25m(足音の音が聞こえる距離と同じ)。0 なら聞こえない。
	 * この中で敵が地面の上を走ったり歩いたりすると、その近くへ向かう
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.0"))
	float FootstepHearingRange = 2500.0f;

	/** 足音だけでは場所がぴったりわからないので、向かう場所をどれくらいずらすか(cm)。300 = 3m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.0"))
	float FootstepLocationError = 300.0f;

	/** 足音で向かう場所のずれを、何秒ごとに選び直すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.2"))
	float FootstepGuessInterval = 2.0f;

	/** true なら、手がかりが何もないとき、敵のいる場所の近くへ探しに行く(少しずらすので、まっすぐは来ない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search")
	bool bHuntWhenIdle = true;

	/** 探しに行く目的地を、何秒ごとに選び直すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.5"))
	float HuntInterval = 4.0f;

	/** 探しに行く目的地を、敵の本当の場所からどれくらいずらすか(cm)。800 = 8m。大きいほど「探し回る」感じになる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Search", meta = (ClampMin = "0.0"))
	float HuntOffsetRadius = 800.0f;

	/** 今ねらっている敵 */
	UFUNCTION(BlueprintPure, Category = "Bot")
	AFPSCharacterBase* GetCurrentTarget() const { return CurrentTarget.Get(); }

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** ThinkInterval 秒ごとに呼ばれる */
	void Think();

	/** 撃ち始めてからの秒数を受け取って、今の狙いのブレ(度)を返す */
	float GetCurrentAimError(float FiringSeconds) const;

	/** 撃ち始めてからの秒数を受け取って、今は撃つのを休む時間かを返す */
	bool IsBurstResting(float FiringSeconds) const;

	/** 一番近くて見えている敵を探す。いなければ nullptr */
	AFPSCharacterBase* FindVisibleTarget() const;

	/** 見えていなくても、一番近い(倒されていない)敵を探す。探しに行くのに使う。いなければ nullptr */
	AFPSCharacterBase* FindNearestEnemy() const;

	/** 見えていない敵の手がかり(撃たれた・銃声)があれば、LastKnownLocation に入れる */
	void GatherClues(AFPSCharacterBase* Bot, float Now);

	/** 敵のいる場所の近く(少しずらした所)へ探しに行く */
	void Hunt(AFPSCharacterBase* Bot, float Now);

	/** その敵が、自分のチームの敵か(倒されていない) */
	bool IsEnemy(const AFPSCharacterBase* Bot, const AFPSCharacterBase* Other) const;

private:
	FTimerHandle ThinkTimerHandle;

	/** 今ねらっている敵 */
	TWeakObjectPtr<AFPSCharacterBase> CurrentTarget;

	/** 今の敵を見つけた時刻 */
	float TargetSpottedTime = 0.0f;

	/** 最後に敵を見た場所(撃たれた・銃声が聞こえた場所もここに入る) */
	FVector LastKnownLocation = FVector::ZeroVector;
	bool bHasLastKnownLocation = false;

	/** もう気づいた「撃たれた時刻」(同じダメージに何度も反応しないため) */
	float HandledDamageTime = -1000.0f;

	/** 次に探しに行く目的地を選び直す時刻 */
	float NextHuntTime = 0.0f;

	/** 足音で向かう場所のずれと、次に選び直す時刻 */
	FVector FootstepGuessOffset = FVector::ZeroVector;
	float NextFootstepGuessTime = 0.0f;
};
