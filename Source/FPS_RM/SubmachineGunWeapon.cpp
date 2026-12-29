// SubmachineGunWeapon.cpp

#include "SubmachineGunWeapon.h"

ASubmachineGunWeapon::ASubmachineGunWeapon()
{
	// 親クラス(アサルトライフル → AWeaponBase)の数値を、サブマシンガン用にする
	WeaponName = FText::FromString(TEXT("サブマシンガン"));   // 武器を選ぶ画面に出る名前
	WeaponDescription = FText::FromString(TEXT("近距離で最強。遠いとダメージが減る。持つと足が速い"));
	Damage = 9.5f;            // 1発9.5ダメージ(HP 200 なら22発)
	FireCooldown = 0.05f;     // 0.05秒ごとに1発 = 1秒に20発
	bAutomatic = true;        // 押しっぱなしで連射
	SpreadDegrees = 0.5f;     // 1発目のブレ(近距離用なので少し大きめ)
	MagazineSize = 25;        // 25発撃ったらリロード(85% 当てれば倒せる)
	ReloadTime = 1.45f;       // リロードは短い
	RecoilPitch = 0.12f;      // 1発ごとの反動は小さい(連射が速いので、まとめると上がっていく)
	RecoilYaw = 0.12f;

	// 距離でダメージが減る(近距離の武器)
	FalloffStartRange = 1200.0f;   // 12m まではそのまま
	FalloffEndRange = 3000.0f;     // 30m で
	FalloffMinMultiplier = 0.6f;   // 6 割(5.7 ダメージ)

	// 持っているあいだ、歩く速さが 1 割速い
	MoveSpeedMultiplier = 1.1f;

	// 撃ち続けたときのブレの広がり。
	// 戻り始めるまでの時間(0.1秒)は、連射の間隔(0.05秒)より長くしておく
	BloomPerShot = 0.15f;
	MaxBloom = 2.0f;
	BloomRecoveryDelay = 0.1f;
	BloomRecoveryPerSecond = 8.0f;

	// スコープ:銃を見せたまま、少しだけズーム
	bHasScope = true;
	ScopeFOV = 70.0f;              // ふだん 90 度 → 70 度(1.3倍くらい)
	ScopeSpreadMultiplier = 0.7f;  // のぞいてもブレはあまり小さくならない(近距離用)
	bUseScopeOverlay = false;

	//サブマシンガンの腰うちのブレを最初は2度に設定
	HipSpreadDegrees = 2.0f;

	//サブマシンガンのスコープをのぞいてる時の走る速度
	ScopeMoveSpeedMultiplier = 0.9f;
}
