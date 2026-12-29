// TeleporterPad.h
// ワープ台。上に乗ると、つないだもう 1 つのワープ台へ一瞬で移動する(行き来できる)。
//
// 使い方(エディタ):
//   1. マップにワープ台を 2 つ置く(A と B)
//   2. A の詳細で Linked Pad に B を、B の Linked Pad に A を選ぶ(片方だけ設定しても、もう片方は自動でつながる)
//   3. 矢印(Exit Point)を動かして、「着いたときに立つ場所と向き」を決める。
//      矢印はワープ台の外(床の上)に置く。台の上に置くと、着いた瞬間にまた飛んでしまう
//
// ルール:
//   - 乗るだけで飛ぶ(キー操作なし)
//   - だれかが使うと、つながっている 2 つのワープ台が Cooldown Time 秒(初期設定 3 秒)使えなくなる
//     (光が消える。使えるようになると、また光る)
//   - 飛ばすかどうか・どこに飛ばすかは、サーバーが決める(ネット対戦でも全員同じになる)
//   - 倒されているキャラクターは飛ばない
//   - ボットは、ワープ台を「道」としては使わない(たまたま乗ったときは飛ぶ)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TeleporterPad.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UArrowComponent;
class UPrimitiveComponent;

UCLASS()
class FPS_RM_API ATeleporterPad : public AActor
{
	GENERATED_BODY()

public:
	ATeleporterPad();

	/** つながっているワープ台(ここに飛ぶ)。片方だけ設定すれば、ゲームが始まるときに、もう片方も自動でつながる */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Teleporter")
	TObjectPtr<ATeleporterPad> LinkedPad;

	/** 使ったあと、つながっている 2 つのワープ台が使えない時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter", meta = (ClampMin = "0.0"))
	float CooldownTime = 3.0f;

	/** 使えるときの光の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleporter")
	FLinearColor ReadyColor = FLinearColor(0.1f, 0.9f, 1.0f);

	/** 使えるか(待ち時間中なら false) */
	UFUNCTION(BlueprintPure, Category = "Teleporter")
	bool IsReady() const { return !bOnCooldown; }

	/** 着いたときに立つ場所(このワープ台の矢印の位置と向き) */
	UFUNCTION(BlueprintPure, Category = "Teleporter")
	FTransform GetExitTransform() const;

	/** ワープしたときに呼ばれる(全員の PC。音やエフェクトを Blueprint で足すのに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleporter")
	void OnTeleported(AActor* TeleportedActor);

	/** 使える / 使えないが変わったときに呼ばれる(全員の PC。見た目を Blueprint で足すのに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleporter")
	void OnReadyChanged(bool bReady);

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ===== 部品 =====

	/** 乗ったかを調べる見えない箱 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter")
	TObjectPtr<UBoxComponent> Trigger;

	/** 台の見た目(うすい円柱。当たり判定なし) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter")
	TObjectPtr<UStaticMeshComponent> PadMesh;

	/** 台の光(使えるときだけ光る) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter")
	TObjectPtr<UPointLightComponent> PadLight;

	/** 着いたときに立つ場所と向き。エディタで動かす(台の外に置く) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Teleporter")
	TObjectPtr<UArrowComponent> ExitPoint;

	/** 待ち時間中か(サーバーが決めて、全員に送られる) */
	UPROPERTY(ReplicatedUsing = OnRep_OnCooldown)
	bool bOnCooldown = false;

	UFUNCTION()
	void OnRep_OnCooldown();

	/** 何かが箱に入ったとき */
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** このキャラクターを、つながっているワープ台へ飛ばす(サーバーだけ)。飛ばしたら true */
	bool TryTeleport(AActor* OtherActor);

	/** 待ち時間を始める(サーバーだけ) */
	void StartCooldown();

	/** 待ち時間が終わった(サーバーだけ)。台の上にまだだれかいたら、その人を飛ばす */
	void EndCooldown();

	/** 全員の PC に「ワープした」と知らせる */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastTeleported(AActor* TeleportedActor);

	/** 光の見た目を、使えるかどうかに合わせる */
	void RefreshVisuals();

private:
	FTimerHandle CooldownTimerHandle;
};
