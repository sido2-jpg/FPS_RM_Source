// RailgunSpawnPoint.h
// レールガンの拾い武器が出てくる場所の「候補」の目印。
//
// マップに何か所か置いておくと、Railgun Start Round(11)ラウンド目から、毎ラウンド
// Railgun Spawn Chance(35%)の確率で、今のマップの目印の中からランダムに 1 か所が選ばれて、
// そこにレールガンが出てくる(選ぶのは GameMode。サーバーだけ)。
//
// 使い方(エディタ):
//   「アクタを配置」の検索欄に Railgun Spawn Point と打って、マップ(L_Map1 など)の床の上に置く。
//   レールガンは、この目印から GameMode の Railgun Spawn Height(80cm)だけ上に浮かぶ。
//   目印はエディタでだけ見える(ゲーム中は見えない)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RailgunSpawnPoint.generated.h"

class UBillboardComponent;

UCLASS()
class FPS_RM_API ARailgunSpawnPoint : public AActor
{
	GENERATED_BODY()

public:
	ARailgunSpawnPoint();

protected:
	/** 目印の場所(この位置を GameMode が使う) */
	UPROPERTY(VisibleAnywhere, Category = "Railgun")
	TObjectPtr<USceneComponent> Root;

#if WITH_EDITORONLY_DATA
	/** エディタでだけ見えるアイコン(選んだり動かしたりしやすいように) */
	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;
#endif
};
