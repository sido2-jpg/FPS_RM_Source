// TruckTeleportSpot.h
// トラックのテレポート(T キー)の「飛んだ先」の目印。
//
// NEO新宿:ハイウェイ(L_Map4)の、中に入れる箱型トラックの荷台の床に置く
// (Tools/Python/l_map4_truck_teleport.py が置く。手で置いてもよい)。
//   - 置く場所 = 飛んだ人の「足もと」の位置(荷台の床の上)
//   - 矢印の向き = 飛んだあとに向く方向(荷台の出口のほうに向ける)
//   - Side Team = どちらのスタート地点の側のトラックか(0 = Player の側、1 = Player2 の側)
//   - 今のマップにこの目印が 1 つでもあれば、そのマップでテレポートが使える
//   - ゲーム中は見えない(エディタでだけ、紫の矢印が見える)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TruckTeleportSpot.generated.h"

class UArrowComponent;

UCLASS()
class FPS_RM_API ATruckTeleportSpot : public AActor
{
	GENERATED_BODY()

public:
	ATruckTeleportSpot();

	/**
	 * どちらのスタート地点の側のトラックか(0 = Player の側、1 = Player2 の側)。
	 * マップの後半(場所交代)では、GameMode が自動で入れかえて考える
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Truck Teleport", meta = (ClampMin = "0", ClampMax = "1"))
	int32 SideTeam = 0;

protected:
	/** 向きを見せる矢印(エディタでだけ見える) */
	UPROPERTY(VisibleAnywhere, Category = "Truck Teleport")
	TObjectPtr<UArrowComponent> Arrow;
};
