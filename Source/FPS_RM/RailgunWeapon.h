// RailgunWeapon.h
// レールガン。武器の親クラス AWeaponBase の「子クラス」。
//   1. StartFire(= StartCharge)でチャージ開始
//   2. ChargeTime 秒たつと自動で発射(親クラスの FireShot で、当たり判定・ダメージ・エフェクト)
//
// 親クラスと違うのは「チャージ」の部分だけ。
// ダメージ・射程・エフェクトなどの数値は、親クラス(AWeaponBase)にある。
//
// 【ネット対戦】
//   - チャージ・発射・当たり判定・ダメージは、サーバー(ホスト)だけで行う
//   - チャージのエフェクトは「マルチキャスト RPC」で全員の PC に出させる

#pragma once

#include "CoreMinimal.h"
#include "WeaponBase.h"
#include "RailgunWeapon.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;

UCLASS(Blueprintable)
class FPS_RM_API ARailgunWeapon : public AWeaponBase
{
	GENERATED_BODY()

public:
	ARailgunWeapon();

	// ===== 調整用の数値 =====

	/** クリックしてから発射されるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun", meta = (ClampMin = "0.0"))
	float ChargeTime = 1.5f;

	/** チャージ中に銃口に出るエフェクト。発射かキャンセルで消える */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun|Effects")
	TObjectPtr<UNiagaraSystem> ChargeEffect;

	/** チャージエフェクトの大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun|Effects", meta = (ClampMin = "0.01"))
	float ChargeEffectScale = 1.0f;

	/**
	 * チャージ中の音。銃口にくっついて鳴り、発射かキャンセルで止まる。
	 * 1.5 秒くらいの「キュイーン」がおすすめ(くり返す音でもよい)。初期設定は 60m まで聞こえる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun|Sound")
	FFPSSound ChargeSound = FFPSSound(EFPSSoundCategory::Weapon, 5.0f, 60.0f);

	// ===== 親クラスの関数を作り直す(override) =====

	/** レールガンの「撃つ」= チャージを始める */
	virtual void StartFire() override;

	/**
	 * 引き金をはなした。チャージ中なら、チャージをやめる(撃たない。エフェクトも止まる)。
	 * つまり、レールガンは「チャージが終わるまで押しつづける」と撃てる
	 */
	virtual void StopFire() override;

	/** チャージも含めて、全部やめる */
	virtual void CancelAllActions() override;

	// ===== Blueprint から呼べる関数 =====

	/** チャージを始める。ChargeTime 秒後に自動で発射される(サーバーでだけ動く) */
	UFUNCTION(BlueprintCallable, Category = "Railgun")
	void StartCharge();

	/** チャージを途中でやめる(サーバーでだけ動く) */
	UFUNCTION(BlueprintCallable, Category = "Railgun")
	void CancelCharge();

	/** チャージ中か */
	UFUNCTION(BlueprintPure, Category = "Railgun")
	bool IsCharging() const;

	/** 今チャージを始められるか(チャージ中や、撃った直後の待ち時間中は false) */
	UFUNCTION(BlueprintPure, Category = "Railgun")
	bool CanStartCharge() const;

	/** チャージの進み具合(0.0 〜 1.0)。チャージのゲージ表示に使う */
	UFUNCTION(BlueprintPure, Category = "Railgun")
	float GetChargeProgress() const;

	// ===== Blueprint で中身を作るイベント(音やエフェクト用) =====

	/** チャージを始めたとき */
	UFUNCTION(BlueprintImplementableEvent, Category = "Railgun")
	void OnChargeStarted();

	/** チャージを途中でやめたとき */
	UFUNCTION(BlueprintImplementableEvent, Category = "Railgun")
	void OnChargeCanceled();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 発射の見た目に「チャージのエフェクトを消す」を足す */
	virtual void HandleFiredVisuals(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal) override;

	/** チャージが終わったとき(タイマーから呼ばれる)。親クラスの FireShot で撃つ */
	void FinishCharge();

	/** チャージエフェクトを止める(ゆっくり消える) */
	void StopChargeEffect();

	// ===== マルチキャスト RPC(サーバーが呼ぶと、全員の PC で実行される)=====

	/** チャージ開始の見た目 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastChargeStarted();

	/** チャージキャンセルの見た目 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastChargeCanceled();

private:
	/** 見た目の上で、今チャージ中か(全員の PC で使う。ゲージ表示など) */
	bool bVisualCharging = false;

	/** 見た目の上で、チャージを始めた時刻 */
	float VisualChargeStartTime = 0.0f;

	/** 今出ているチャージエフェクト */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveChargeEffect;

	/** 今鳴っているチャージの音 */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveChargeSound;

	/** チャージ用のタイマー */
	FTimerHandle ChargeTimerHandle;
};
