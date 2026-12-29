// WeaponPickup.h
// 拾える武器(今はレールガンだけ。Blueprint の子 BP_RailgunPickup を作って使う)。
//   - Weapon Class の武器が、ふわふわ上下しながら、くるくる回っている(赤い光つき)
//   - 近くで E キー(IA_Interact → キャラクターの Interact)を押すと拾える。
//     今の武器は消えて、この武器 1 本持ちになる
//   - 持っている人が倒されると、その場にまた落ちる(武器の Drop Pickup Class)
//   - 次のラウンドになると消える(GameMode が消す)
//
// 【ネット対戦】
//   - 出す・消す・拾えるかを決める・武器を持たせるのは、全部サーバー
//   - 拾い武器そのものはレプリケーションで全員の PC に出る(bReplicates)
//   - ふわふわ・くるくるは見た目だけなので、それぞれの PC で動かす(ネットでは送らない)
//   - 「近くにいるか」はキャラクターとの距離で調べる(サーバーは拾うとき、HUD は「E で拾う」を出すとき)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WeaponPickup.generated.h"

class AWeaponBase;
class AFPSCharacterBase;
class UStaticMeshComponent;
class UPointLightComponent;

UCLASS(Blueprintable)
class FPS_RM_API AWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	AWeaponPickup();

	// ===== 拾う =====

	/** 拾うと持てる武器(BP_Railgun など) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
	TSubclassOf<AWeaponBase> WeaponClass;

	/** どこまで近づけば拾えるか(cm。キャラクターのまん中から、この拾い武器のまん中まで) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (ClampMin = "50.0"))
	float PickupRange = 200.0f;

	/** 近くにいるとき、画面に出す文。空なら「[E] (武器の名前)を拾う」 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
	FText PromptText;

	/**
	 * 倒された人が落とすとき、床のどれだけ上(cm)に出すか。
	 * レールガンは浮かんでいるので 80、剣は地面に突き刺さるので 0
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
	float DropHeightAboveFloor = 80.0f;

	/** Character がこの拾い武器を拾えるか(生きている・近い・まだ拾われていない) */
	bool CanBePickedUpBy(const AFPSCharacterBase* Character) const;

	/** Character に武器を持たせて、この拾い武器を消す(サーバーだけ)。拾えたら true */
	bool GiveTo(AFPSCharacterBase* Character);

	/** GiveTo で武器を持たせたあとに呼ばれる(サーバー)。子のクラスで書きかえて使う(剣は決闘の残りの回数をうつす) */
	virtual void OnGivenTo(AFPSCharacterBase* Character) {}

	/** 画面に出す文 */
	FText GetPromptText() const;

	/** 1 秒に何度回るか(90 なら 4 秒で 1 回転) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Motion")
	float RotationSpeed = 90.0f;

	/** 上下にゆれる大きさ(cm。まん中から上と下に、この分だけ動く) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Motion", meta = (ClampMin = "0.0"))
	float BobHeight = 10.0f;

	/** 上下に 1 往復する時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Motion", meta = (ClampMin = "0.1"))
	float BobPeriod = 2.0f;

protected:
	virtual void BeginPlay() override;

	/** 毎フレーム呼ばれる(全員の PC で)。DisplayMesh を回して、上下にゆらす */
	virtual void Tick(float DeltaSeconds) override;

	// ===== 部品 =====

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USceneComponent> Root;

	/** 武器の見た目。Blueprint でメッシュ(R7X_Sniper)を入れる。当たり判定なし */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> DisplayMesh;

	/** 武器を照らす赤い光 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UPointLightComponent> Glow;

	/**
	 * 遠くからでも場所がわかる光の柱(見た目だけ)。最初はメッシュが空なので出ない。
	 * 出したいときは、Blueprint で Static Mesh に Cylinder、マテリアルに光るマテリアル(MI_LampGlow など)を入れる
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> Beam;

	// ===== 回転と上下のゆれで使う変数 =====

	/** ゲームが始まったときの DisplayMesh の位置(上下にゆらすときの「まん中」)。BeginPlay で入れてある */
	FVector DisplayBaseLocation = FVector::ZeroVector;

	/** 出てきてからの時間(秒)。Tick で自分で増やして使う */
	float RunningTime = 0.0f;
};
