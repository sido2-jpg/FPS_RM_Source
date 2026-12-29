// SubmachineGunWeapon.h
// サブマシンガン。アサルトライフル AAssaultRifleWeapon の「子クラス」。
//   - 1発は軽い(9.5 ダメージ)が、連射がとても速い(1秒に20発)。HP 200 なら22発、全部当てて約1.05秒
//   - 弾は25発。1回分の弾の 85% を当てれば倒せる(25 × 0.85 × 9.5 = 202)。リロードは短い(1.45秒)
//   - 近距離の武器:12m より遠いとダメージが減り始め、30m より遠くは 6 割
//   - 持っているあいだ、歩く速さが 1 割速い
//   - スコープ:少しだけズーム
//
// 撃ち続けるとブレが広がるしくみ(ブルーム)は、親のアサルトライフルのものをそのまま使う。
// このクラスに書いてあるのは「数値の初期値」だけ。数字は BP_SubmachineGun の詳細パネルで、あとから変えられる

#pragma once

#include "CoreMinimal.h"
#include "AssaultRifleWeapon.h"
#include "SubmachineGunWeapon.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API ASubmachineGunWeapon : public AAssaultRifleWeapon
{
	GENERATED_BODY()

public:
	ASubmachineGunWeapon();
};
