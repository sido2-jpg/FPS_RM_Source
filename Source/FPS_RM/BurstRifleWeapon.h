// BurstRifleWeapon.h
// バーストライフル。アサルトライフル AAssaultRifleWeapon の「子クラス」。
//   - 1 回押すと 3 発撃つ(バースト)。押しっぱなしでも 3 発で止まる。とちゅうではなしても最後まで撃ちきる
//   - 弾が 3 発より少なければ、残りの弾だけ撃つ
//   - 中〜遠距離の武器:40m まではそのまま、80m で 8.5 割
//   - 1 発 24 ダメージ × 3 発 = 1 回で 72。HP 200 なら 3 回(9 発)。全部当てて約 1 秒
//
// しくみ:
//   親(AWeaponBase)の「押しているあいだ撃つ」(TryFire と FireTimerHandle)は使わない。
//   バースト用に、自分のタイマー(BurstTimerHandle)と「このバーストで、あと何発撃つか」(BurstShotsLeft)を持つ。
//   親の StopFire(はなしたとき)は FireTimerHandle しか止めないので、バーストのとちゅうではなしても止まらない。
//   倒されたとき(CancelAllActions)と、銃が消えるとき(EndPlay)は、バーストを止める。
//
// 撃ち続けるとブレが広がるしくみ(ブルーム)は、親のアサルトライフルのものをそのまま使う。
// 数字は BP_BurstRifle の詳細パネルで、あとから変えられる

#pragma once

#include "CoreMinimal.h"
#include "AssaultRifleWeapon.h"
#include "BurstRifleWeapon.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API ABurstRifleWeapon : public AAssaultRifleWeapon
{
	GENERATED_BODY()

public:

	ABurstRifleWeapon();

	// ===== バースト =====

	/** 1 回押したときに撃つ数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Burst Rifle|Burst", meta = (ClampMin = "1"))
	int32 BurstCount = 3;

	/** バーストの中の、発と発のあいだの時間(秒)。次のバーストまでの時間は Fire Cooldown(最後の 1 発から数える) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Burst Rifle|Burst", meta = (ClampMin = "0.01"))
	float BurstShotInterval = 0.07f;

	/** 今バーストを撃っているとちゅうか */
	UFUNCTION(BlueprintPure, Category = "Burst Rifle|Burst")
	bool IsBursting() const { return BurstShotsLeft > 0; }

	// ===== 親クラスの関数を、バースト用に作り直す =====

	virtual void StartFire() override;

	virtual void CancelAllActions() override;

protected:

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** バーストの 1 発を撃つ(サーバー)。まだ撃つ数が残っていれば、BurstShotInterval 秒後にもう一度呼ばれる */
	void FireBurstShot();

	/** 今から始めるバーストで、何発撃つか(弾が足りなければ残りの弾の数) */
	int32 GetBurstShotCount() const;

	/** 前のバーストの最後の 1 発から、まだ Fire Cooldown 秒たっていないか */
	bool IsWaitingForNextBurst() const;

	/** バーストをやめる(タイマーを止めて、あと撃つ数を 0 にする) */
	void StopBurst();

	/** このバーストで、あと何発撃つか(サーバー) */
	int32 BurstShotsLeft = 0;

	/** バーストの次の 1 発を撃つためのタイマー */
	FTimerHandle BurstTimerHandle;
};
