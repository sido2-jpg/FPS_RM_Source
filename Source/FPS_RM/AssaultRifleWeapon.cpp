// AssaultRifleWeapon.cpp

#include "AssaultRifleWeapon.h"
#include "Engine/World.h"

AAssaultRifleWeapon::AAssaultRifleWeapon()
{
	// 親クラス(AWeaponBase)の数値を、アサルトライフル用にする。
	// ここで決めた値は Blueprint(BP_AssaultRifle)の詳細パネルで、あとから変えられる
	// HP 200 に合わせて調整
	WeaponName = FText::FromString(TEXT("アサルトライフル"));   // 武器を選ぶ画面に出る名前
	WeaponDescription = FText::FromString(TEXT("万能。反動が小さく当てやすい。どの距離でも戦える"));
	Damage = 15.0f;          // 1発15ダメージ(HP 200 なら14発。全部当てて1.3秒)
	FalloffStartRange = 3000.0f;     // 30m まではそのまま
	FalloffEndRange = 6000.0f;       // 60m で
	FalloffMinMultiplier = 0.8f;     // 8 割
	FireCooldown = 0.1f;     // 0.1秒ごとに1発 = 1秒に10発
	bAutomatic = true;       // 押しっぱなしで連射
	SpreadDegrees = 0.3f;    // 1発目からほんの少しだけブレる
	MagazineSize = 30;       // 30発撃ったらリロード(30発のうち半分くらい当てれば倒せる)
	ReloadTime = 2.0f;       // リロードは2秒
	RecoilPitch = 0.3f;      // 1発ごとに視点が少し上にはねる
	RecoilYaw = 0.15f;       // 少し左右にもぶれる

	// 撃ち続けたときのブレの広がり(当てやすい銃なので小さめ)
	BloomPerShot = 0.25f;
	MaxBloom = 2.5f;

	// スコープ:銃を見せたまま、少しだけズーム
	bHasScope = true;
	ScopeFOV = 55.0f;              // ふだん 90 度 → 55 度(1.6倍くらい)
	ScopeSpreadMultiplier = 0.5f;  // のぞくとブレが半分
	bUseScopeOverlay = false;
	//アサルトライフルの腰うちのブレを最初は2.5度に設定
	HipSpreadDegrees = 2.5f;
	//アサルトライフルのスコープをのぞいてる時の走る速度
	ScopeMoveSpeedMultiplier = 0.8f;
}

float AAssaultRifleWeapon::GetCurrentBloom() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}

	// 最後に撃ってから BloomRecoveryDelay 秒たつまでは、広がったまま
	const float TimeSinceShot = World->GetTimeSeconds() - LastBloomTime;
	const float RecoveryTime = TimeSinceShot - BloomRecoveryDelay;
	if (RecoveryTime <= 0.0f)
	{
		return BloomAtLastShot;
	}

	// そのあとは、1秒に BloomRecoveryPerSecond 度ずつ戻る(0 より小さくはならない)
	return FMath::Max(0.0f, BloomAtLastShot - BloomRecoveryPerSecond * RecoveryTime);
}

float AAssaultRifleWeapon::GetCurrentSpread() const
{
	// Super:: = 親クラスの同じ関数(元のブレ = 腰うちなら Hip Spread Degrees、のぞいているなら Spread Degrees)に、広がった分を足す
	return Super::GetCurrentSpread() + GetCurrentBloom();
}

void AAssaultRifleWeapon::OnShotFired()
{
	// 今のブレ(少し戻っているかもしれない)に、1発分を足す。上限は MaxBloom
	BloomAtLastShot = FMath::Min(GetCurrentBloom() + BloomPerShot, MaxBloom);
	LastBloomTime = GetWorld()->GetTimeSeconds();
}
