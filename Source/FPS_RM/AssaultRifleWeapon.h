// AssaultRifleWeapon.h
// アサルトライフル。武器の親クラス AWeaponBase の「子クラス」。
//   - 押しっぱなしで連射(1秒に10発、1発15ダメージ、30発でリロード2秒。HP 200 を全部当てて1.3秒で倒せる)
//   - 撃ち続けると、狙いのブレがだんだん広がる(ブルーム)。撃つのをやめると元に戻る
//
// 撃つ・当たり判定・ダメージ・弾数・リロード・反動・エフェクトは、全部親クラスがやってくれる。
// このクラスに書いてあるのは「数値の初期値」と「ブレが広がるしくみ」だけ。

#pragma once

#include "CoreMinimal.h"
#include "WeaponBase.h"
#include "AssaultRifleWeapon.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API AAssaultRifleWeapon : public AWeaponBase
{
	GENERATED_BODY()

public:
	AAssaultRifleWeapon();

	// ===== 撃ち続けるとブレが広がる(ブルーム) =====

	/** 1発撃つごとに、ブレが何度広がるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assault Rifle|Bloom", meta = (ClampMin = "0.0"))
	float BloomPerShot = 0.3f;

	/** ブレが広がる上限(度)。Spread Degrees にこの分が足される */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assault Rifle|Bloom", meta = (ClampMin = "0.0"))
	float MaxBloom = 3.0f;

	/** 撃つのをやめてから、ブレが戻り始めるまでの時間(秒)。連射の間隔より長くする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assault Rifle|Bloom", meta = (ClampMin = "0.0"))
	float BloomRecoveryDelay = 0.15f;

	/** ブレが戻る速さ(1秒に何度戻るか) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Assault Rifle|Bloom", meta = (ClampMin = "0.0"))
	float BloomRecoveryPerSecond = 6.0f;

	/** 今の狙いのブレ = 元のブレ(Spread Degrees)+ 撃ち続けて広がった分 */
	virtual float GetCurrentSpread() const override;

	/** 撃ち続けて広がった分のブレ(度) */
	UFUNCTION(BlueprintPure, Category = "Assault Rifle|Bloom")
	float GetCurrentBloom() const;

protected:
	/** 1発撃つごとに、ブレを広げる(サーバー) */
	virtual void OnShotFired() override;

private:
	/** 最後に撃った時点での、広がったブレ */
	float BloomAtLastShot = 0.0f;

	/** 最後にブレを広げた時刻 */
	float LastBloomTime = -1000.0f;
};
