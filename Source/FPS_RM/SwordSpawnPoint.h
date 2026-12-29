// SwordSpawnPoint.h
// 剣の拾い武器が出てくる場所の「候補」の目印。
//   マップの床の上に置くと、剣が出るラウンドに、今のマップの目印の中からランダムに 1 か所が選ばれて、
//   そこに剣が地面に突き刺さった形で出る(選ぶのは GameMode。サーバーだけ)。
//   目印が 1 つもないマップでは、レールガンの目印(Railgun Spawn Point)を代わりに使う。
//   目印はエディタでだけ見える(ゲーム中は見えない)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SwordSpawnPoint.generated.h"

class UBillboardComponent;

UCLASS()
class FPS_RM_API ASwordSpawnPoint : public AActor
{
	GENERATED_BODY()

public:
	ASwordSpawnPoint();

protected:

	/** 目印の場所(この位置を GameMode が使う) */
	UPROPERTY(VisibleAnywhere, Category = "Sword")
	TObjectPtr<USceneComponent> Root;

#if WITH_EDITORONLY_DATA
	/** エディタでだけ見えるアイコン */
	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;
#endif
};
