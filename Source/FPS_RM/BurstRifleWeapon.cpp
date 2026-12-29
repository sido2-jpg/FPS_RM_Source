// BurstRifleWeapon.cpp

#include "BurstRifleWeapon.h"
#include "Engine/World.h"
#include "TimerManager.h"

ABurstRifleWeapon::ABurstRifleWeapon()
{
	// 親クラス(アサルトライフル → AWeaponBase)の数値を、バーストライフル用にする
	WeaponName = FText::FromString(TEXT("バーストライフル"));   // 武器を選ぶ画面に出る名前
	WeaponDescription = FText::FromString(TEXT("1 回押すと 3 連射。中〜遠距離で強い"));
	Damage = 24.0f;          // 1 発 24 ダメージ(3 発で 72。HP 200 なら 9 発)
	FireCooldown = 0.3f;     // バーストの最後の 1 発から、次のバーストまで 0.3 秒
	bAutomatic = false;      // 親の「押しっぱなしで連射」は使わない(バーストは BurstCount で決める)
	SpreadDegrees = 0.3f;    // のぞいているときの 1 発目のブレ(アサルトライフルと同じ)
	MagazineSize = 24;       // 24 発(8 回)撃ったらリロード
	ReloadTime = 2.3f;       // リロードは 2.3 秒
	RecoilPitch = 0.4f;      // 1 発ごとの反動(上)。アサルトライフル(0.3)より少し大きい
	RecoilYaw = 0.18f;       // 左右のぶれ(アサルトライフルは 0.15)

	// 距離でダメージが減る(中〜遠距離の武器なので、あまり減らない)
	FalloffStartRange = 4000.0f;     // 40m まではそのまま
	FalloffEndRange = 8000.0f;       // 80m で
	FalloffMinMultiplier = 0.85f;    // 8.5 割

	// 撃ち続けたときのブレの広がり(戻り始めるまでの時間 0.15 秒は、発と発のあいだ 0.07 秒より長くしておく)
	BloomPerShot = 0.3f;
	MaxBloom = 2.5f;
	BloomRecoveryDelay = 0.15f;
	BloomRecoveryPerSecond = 8.0f;

	// スコープ:銃を見せたまま、少しズーム
	bHasScope = true;
	ScopeFOV = 45.0f;                // ふだん 90 度 → 45 度(2 倍)
	ScopeSpreadMultiplier = 0.5f;    // のぞくとブレが半分
	bUseScopeOverlay = false;
	ScopeMoveSpeedMultiplier = 0.75f; // のぞいているときの歩く速さ

	HipSpreadDegrees = 3.0f;         // 腰うちのブレ(アサルトライフル 2.5 と高威力ライフル 3.5 のあいだ)
}

void ABurstRifleWeapon::StartFire()
{
	if (!HasAuthority() || IsBursting() || bIsReloading)
	{
		return;
	}
	if (!HasAmmo())
	{
		StartReload();
		return;
	}
	if (!IsOwnerAllowedToFire() || IsWaitingForNextBurst())
	{
		return;
	}

	BurstShotsLeft = GetBurstShotCount();
	FireBurstShot();
}

void ABurstRifleWeapon::FireBurstShot()
{
	if (!HasAuthority() || bIsReloading || !HasAmmo() || !IsOwnerAllowedToFire())
	{
		StopBurst();
		return;
	}

	FireShot();
	BurstShotsLeft--;

	if (BurstShotsLeft > 0)
	{
		GetWorldTimerManager().SetTimer(BurstTimerHandle, this, &ABurstRifleWeapon::FireBurstShot,
			FMath::Max(BurstShotInterval, 0.01f), false);
	}
}

void ABurstRifleWeapon::StopBurst()
{
	GetWorldTimerManager().ClearTimer(BurstTimerHandle);
	BurstShotsLeft = 0;
}

int32 ABurstRifleWeapon::GetBurstShotCount() const
{
	if (HasInfiniteAmmo())
	{
		return BurstCount;
	}

	// BurstCount と、今の弾の数(CurrentAmmo)の、小さいほうを返す(弾が足りなければ残りだけ撃つ)
	return FMath::Min(BurstCount, CurrentAmmo);
}

bool ABurstRifleWeapon::IsWaitingForNextBurst() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const float Now = World->GetTimeSeconds();

	// 最後に撃った時刻(LastFireTime)から、まだ FireCooldown 秒たっていなければ true を返す
	return Now - LastFireTime < FireCooldown;
}

void ABurstRifleWeapon::CancelAllActions()
{
	Super::CancelAllActions();
	if (HasAuthority())
	{
		StopBurst();
	}
}

void ABurstRifleWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(BurstTimerHandle);
	Super::EndPlay(EndPlayReason);
}
