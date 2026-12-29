// RailgunWeapon.cpp

#include "RailgunWeapon.h"
#include "Components/StaticMeshComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "FPS_RMEffectUtils.h"

ARailgunWeapon::ARailgunWeapon()
{
	// 親クラス(AWeaponBase)の数値のうち、レールガン用に変えるもの。
	// ※ 部品(Root / WeaponMesh / Muzzle)は親クラスが作る
	WeaponName = FText::FromString(TEXT("レールガン"));   // 武器を選ぶ画面に出る名前
	WeaponDescription = FText::FromString(TEXT("体に当たれば一撃。押しつづけてチャージして撃つ"));
	Damage = 250.0f;       // 体に当たれば一撃(HP 200 より大きくしておく)
	FireCooldown = 0.5f;    // 撃ったあと、次のチャージを始められるまでの時間
	bAutomatic = false;     // 連射しない
	MagazineSize = 0;       // 弾は無限
	ThirdPersonScale = 2.0f; // 相手から見たときは 2 倍の大きさ(「強い武器」だと目で分かるように)

	// スコープ:画面を黒い丸のスコープにして、大きくズーム
	bHasScope = true;
	ScopeFOV = 20.0f;              // ふだん 90 度 → 20 度(4.5倍くらい)
	bUseScopeOverlay = true;

	//レールガンの腰うちのブレを最初は5度に設定
	HipSpreadDegrees = 5.0f;

	//レールガンのスコープをのぞいてる時の走る速度
	ScopeMoveSpeedMultiplier = 0.6f;
}

void ARailgunWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 銃が消えるときに、動いているタイマーを止めておく(消えたあとに撃たないように)
	GetWorldTimerManager().ClearTimer(ChargeTimerHandle);
	StopChargeEffect();
	Super::EndPlay(EndPlayReason);
}

// ======================================================================
// チャージ(サーバー)
// ======================================================================

void ARailgunWeapon::StartFire()
{
	// 親クラスの「押しているあいだ撃つ」は使わず、チャージを始める
	StartCharge();
}

void ARailgunWeapon::StopFire()
{
	Super::StopFire();

	// チャージの途中で引き金をはなしたら、チャージをやめる(撃たない)。
	// CancelCharge は、全員の PC に「チャージのエフェクトを止めて」と伝える
	CancelCharge();
}

void ARailgunWeapon::CancelAllActions()
{
	CancelCharge();
	Super::CancelAllActions();   // Super:: = 親クラスの同じ関数も実行する
}

void ARailgunWeapon::StartCharge()
{
	// 撃つかどうかを決めるのはサーバーだけ
	if (!HasAuthority() || !CanStartCharge() || !IsOwnerAllowedToFire())
	{
		return;
	}

	// 弾に限りがあるとき(将来の拾い武器など)、弾がなければリロード
	if (!HasAmmo())
	{
		StartReload();
		return;
	}

	// チャージ時間が 0 なら、すぐ撃つ
	if (ChargeTime <= 0.0f)
	{
		FireShot();
		return;
	}

	// ChargeTime 秒後に FinishCharge を 1 回だけ呼ぶタイマーをセットする
	GetWorldTimerManager().SetTimer(ChargeTimerHandle, this, &ARailgunWeapon::FinishCharge, ChargeTime, false);

	// 全員の PC に「チャージの見た目を出して」と伝える
	MulticastChargeStarted();
}

void ARailgunWeapon::FinishCharge()
{
	// 親クラスの「1発撃つ」(当たり判定・ダメージ・エフェクト)
	FireShot();
}

void ARailgunWeapon::CancelCharge()
{
	if (!HasAuthority() || !GetWorldTimerManager().IsTimerActive(ChargeTimerHandle))
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(ChargeTimerHandle);
	MulticastChargeCanceled();
}

bool ARailgunWeapon::IsCharging() const
{
	// サーバーはタイマーで、クライアントは見た目の状態で判断する
	if (HasAuthority())
	{
		return GetWorldTimerManager().IsTimerActive(ChargeTimerHandle);
	}
	return bVisualCharging;
}

bool ARailgunWeapon::CanStartCharge() const
{
	const float TimeSinceLastFire = GetWorld()->GetTimeSeconds() - LastFireTime;
	return !IsCharging() && !IsReloading() && TimeSinceLastFire >= FireCooldown;
}

float ARailgunWeapon::GetChargeProgress() const
{
	// 全員の PC で動くように、「見た目の上でチャージを始めた時刻」から計算する
	if (!bVisualCharging || ChargeTime <= 0.0f)
	{
		return 0.0f;
	}
	const float Elapsed = GetWorld()->GetTimeSeconds() - VisualChargeStartTime;
	return FMath::Clamp(Elapsed / ChargeTime, 0.0f, 1.0f);
}

// ======================================================================
// 見た目(マルチキャスト:全員の PC で実行される)
// ======================================================================

void ARailgunWeapon::MulticastChargeStarted_Implementation()
{
	bVisualCharging = true;
	VisualChargeStartTime = GetWorld()->GetTimeSeconds();

	// チャージエフェクトを銃口に「くっつけて」出す(銃が動いてもついてくる)
	StopChargeEffect();
	if (ChargeEffect)
	{
		ActiveChargeEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(
			ChargeEffect, Muzzle, NAME_None,
			FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.0f),
			EAttachLocation::SnapToTarget,
			true,                   // 終わったら自動で消える
			ENCPoolMethod::None,
			true,                   // すぐに再生する
			false);                 // 画面外でも出す(カリングしない)
		FPS_RMEffectUtils::ApplyScale(ActiveChargeEffect, ChargeEffectScale);
	}

	// チャージの音(銃口にくっつけて鳴らす)
	ActiveChargeSound = FPSSound::PlayAttached(ChargeSound, Muzzle);

	OnChargeStarted();
}

void ARailgunWeapon::MulticastChargeCanceled_Implementation()
{
	bVisualCharging = false;
	StopChargeEffect();
	OnChargeCanceled();
}

void ARailgunWeapon::HandleFiredVisuals(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal)
{
	// 撃ったので、チャージの見た目を終わらせる
	bVisualCharging = false;
	StopChargeEffect();

	// あとは親クラスと同じ(マズルフラッシュ・見た目の弾・着弾・反動・On Fired)
	Super::HandleFiredVisuals(EndLocation, bHit, ImpactPoint, ImpactNormal);
}

void ARailgunWeapon::StopChargeEffect()
{
	// チャージの音も止める(発射・キャンセル・銃が消えたとき)
	FPSSound::Stop(ActiveChargeSound);
	ActiveChargeSound = nullptr;

	if (ActiveChargeEffect)
	{
		// Deactivate は「新しい粒を出すのをやめる」。今ある粒は自然に消えていく
		ActiveChargeEffect->Deactivate();
		ActiveChargeEffect = nullptr;
	}
}
