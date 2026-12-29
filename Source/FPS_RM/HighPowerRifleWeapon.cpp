// HighPowerRifleWeapon.cpp

#include "HighPowerRifleWeapon.h"

AHighPowerRifleWeapon::AHighPowerRifleWeapon()
{
	// 親クラス(アサルトライフル → AWeaponBase)の数値を、高威力ライフル用にする
	WeaponName = FText::FromString(TEXT("高威力ライフル"));   // 武器を選ぶ画面に出る名前
	WeaponDescription = FText::FromString(TEXT("1発が重い。反動が大きいので、指切りで撃つと強い"));
	Damage = 34.0f;          // 1発34ダメージ(HP 200 なら6発)
	FalloffStartRange = 4000.0f;     // 40m まではそのまま
	FalloffEndRange = 7000.0f;       // 70m で
	FalloffMinMultiplier = 0.85f;    // 8.5 割(遠くでもあまり減らない)
	FireCooldown = 0.2f;     // 0.2秒ごとに1発 = 1秒に5発(アサルトライフルの半分)
	bAutomatic = true;       // 押しっぱなしでも撃てる(ただし反動が大きい)
	SpreadDegrees = 0.4f;    // 1発目のブレ(アサルトライフルより少し大きい)
	MagazineSize = 20;       // 20発撃ったらリロード
	ReloadTime = 2.6f;       // リロードは2.6秒(重い銃なので長め)
	RecoilPitch = 1.4f;      // 1発ごとに視点が大きく上にはねる(アサルトライフルの約5倍)
	RecoilYaw = 0.6f;        // 左右にも大きくぶれる(毎回ランダムなので、マウスで直しにくい)

	// 撃ち続けたときのブレの広がり(大きい)。
	// 戻り始めるまでの時間(0.25秒)は、連射の間隔(0.2秒)より長くしておく
	// (短いと、押しっぱなしでも1発ごとにブレが戻ってしまう)
	BloomPerShot = 0.9f;             // 1発ごとに 0.9 度広がる
	MaxBloom = 4.0f;                 // 上限 4 度
	BloomRecoveryDelay = 0.25f;      // 撃つのをやめて 0.25 秒たつと戻り始める
	BloomRecoveryPerSecond = 8.0f;   // 1秒に 8 度戻る(指切りすると、すぐ当たるようになる)

	// スコープ:銃を見せたまま、アサルトライフルより少し大きくズーム
	bHasScope = true;
	ScopeFOV = 40.0f;              // ふだん 90 度 → 40 度(2.25倍くらい)
	ScopeSpreadMultiplier = 0.5f;  // のぞくとブレが半分
	bUseScopeOverlay = false;      // 黒い丸のスコープにはしない

	//ハイパワーライフルの腰うちのブレを最初は3.5度に設定
	HipSpreadDegrees = 3.5f;
	//高威力のアサルトライフルのスコープをのぞいてる時の走る速度
	ScopeMoveSpeedMultiplier = 0.75f;
}
