// HighPowerRifleWeapon.h
// 高威力ライフル(アサルトライフルの 2 本目)。アサルトライフル AAssaultRifleWeapon の「子クラス」。
//   - 1発が重い(34 ダメージ。HP 200 なら6発、全部当てて1.0秒)。そのかわり連射はおそい(1秒に5発)
//   - 反動とブレの広がりがとても大きい → 押しっぱなしだと2発目からほとんど当たらない。
//     1発ずつ区切って撃つ(指切り)と、ブレがすぐに戻るので当たる。うまい人ほど強い銃
//   - スコープ:銃を見せたまま、アサルトライフルより少し大きくズーム(2.25倍くらい)
//
// 撃ち続けるとブレが広がるしくみ(ブルーム)は、親のアサルトライフルのものをそのまま使う。
// このクラスに書いてあるのは「数値の初期値」だけ。数字は BP_HighPowerRifle の詳細パネルで、あとから変えられる

#pragma once

#include "CoreMinimal.h"
#include "AssaultRifleWeapon.h"
#include "HighPowerRifleWeapon.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API AHighPowerRifleWeapon : public AAssaultRifleWeapon
{
	GENERATED_BODY()

public:
	AHighPowerRifleWeapon();
};
