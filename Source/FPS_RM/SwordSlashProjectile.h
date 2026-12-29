// SwordSlashProjectile.h
// 剣の斬撃。剣の左クリックで、サーバーが出す。
//   - まっすぐ Speed で飛んで、MaxDistance 飛んだら消える
//   - 敵のキャラクターに当たったら Damage を与えて消える。壁など(動かない物)に当たったら消える
//   - 見た目は、横に平べったい光る板(エンジンの立方体 + M_LampGlow)。あとで差しかえられる
//   - ダメージを与えた物 = 剣の持ち主(ふつうの銃と同じ。キルログは「剣」、キルの数え方もそのまま)
//
// 【ネット対戦】サーバーが出して、動きは全員の PC に送られる(bReplicates / ReplicateMovement)。
//              当たり判定とダメージはサーバーだけ
//
// 三日月の斬撃のエフェクト
//   - 見た目は Niagara のエフェクト(Fab の Niagara Slash)。**見る人から見て** 味方の斬撃 = 味方の色・敵の斬撃 = 敵の色
//     (どちらを出すかは各 PC が決める = ChooseSlashEffect)。エフェクトがなければ、光る板を出す
//   - 出た瞬間にパッと出るエフェクト(Launch)・消えた瞬間のエフェクト(Vanish)も出せる
//   - 壁で消えるのは「まん中」(半径 WallCollisionRadius の小さい球)が当たったときだけ。端が柱をかすっても消えない
//   - キャラクターに当たる範囲は、別の大きい球(HitArea。半径 Radius)。ただし、斬撃のまん中と相手のあいだに
//     壁があれば当てない(HasWallBetween。壁ごしに端で斬られるのを防ぐ)
//   - 見えない壁(ブロッキングボリューム)は通りぬける
//   - 壁に当たって消えたときだけ、当たった所にエフェクトを出す(WallHit。サーバーが MulticastWallHit で全員に知らせる)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SwordSlashProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;

/**
 * 調整用のコマンド(FPSwordSlashFX〜)で決めた、斬撃のエフェクトの数字。
 * bActive が true のあいだは、これから出る斬撃は BP の数字ではなく、この数字を使う(この PC だけ。PIE の画面はぜんぶ同じ)
 */
struct FSwordSlashEffectDebug
{
	bool bActive = false;
	FVector Offset = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FreezeTime = 0.0f;
	TArray<FName> FrozenEmitterNames;
};

UCLASS(Blueprintable)
class FPS_RM_API ASwordSlashProjectile : public AActor
{
	GENERATED_BODY()

public:
	ASwordSlashProjectile();

	/** 当たった敵に与えるダメージ(剣が出すときに入れる) */
	float Damage = 60.0f;

	/** 飛ぶ速さ(cm/秒。剣が出すときに入れる。全員の PC に送られる) */
	UPROPERTY(Replicated)
	float Speed = 3000.0f;

	/** これだけ飛んだら消える(cm。剣が出すときに入れる。全員の PC に送られる) */
	UPROPERTY(Replicated)
	float MaxDistance = 2500.0f;

	/** キャラクターに当たる範囲の半径(cm。剣が出すときに入れる。壁には使わない) */
	float Radius = 60.0f;

	/** 壁に当たって消える判定の半径(cm。斬撃のまん中だけ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash", meta = (ClampMin = "1.0"))
	float WallCollisionRadius = 10.0f;

	// ===== エフェクト =====
	// 味方 / 敵 は「見る人から見て」。空っぽのものは出さない

	/** 飛んでいるあいだの見た目(味方の斬撃)。斬撃にくっついていっしょに動く */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> AllyFlyEffect;

	/** 飛んでいるあいだの見た目(敵の斬撃) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> EnemyFlyEffect;

	/** 出た瞬間に、その場でパッと出すエフェクト(味方)。その場に残る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> AllyLaunchEffect;

	/** 出た瞬間に、その場でパッと出すエフェクト(敵) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> EnemyLaunchEffect;

	/** 消えた瞬間(壁・キャラクターに当たった・届く距離まで飛んだ)に、その場で出すエフェクト(味方) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> AllyVanishEffect;

	/** 消えた瞬間に、その場で出すエフェクト(敵) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> EnemyVanishEffect;

	/** 壁に当たって消えたときだけ、当たった所に出すエフェクト(味方)。届く距離で消えたときは出さない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> AllyWallHitEffect;

	/** 壁に当たって消えたときだけ、当たった所に出すエフェクト(敵) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TObjectPtr<UNiagaraSystem> EnemyWallHitEffect;

	/**
	 * 壁に当たったときのエフェクトを回す向き。
	 * 回さない(0 0 0)と、エフェクトの X(前)が「壁から外へ出る向き」になる。そこから、さらにこの角度だけ回す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	FRotator WallHitEffectRotation = FRotator::ZeroRotator;

	/** 壁に当たったときのエフェクトの大きさ(1 = そのまま。飛ぶエフェクトの EffectScale とは別) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect", meta = (ClampMin = "0.01"))
	float WallHitEffectScale = 1.0f;

	/**
	 * 壁に当たったときのエフェクトを、何秒で消すか。
	 * NS_Hit_01 はずっとくり返すエフェクトなので、消さないと残りつづける。
	 * この秒になったら、出ている火花ごとパッと消す(DeactivateImmediate)。0 = 消さない(エフェクトの長さのまま)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect", meta = (ClampMin = "0.0"))
	float WallHitEffectDuration = 0.3f;

	/** エフェクトをずらす量(斬撃から見た場所。X = 前・Y = 右・Z = 上) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	FVector EffectOffset = FVector::ZeroVector;

	/** エフェクトを回す向き(斬撃から見た向き。三日月が飛ぶ向きに合うように回す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	FRotator EffectRotation = FRotator::ZeroRotator;

	/** エフェクトの大きさ(1 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect", meta = (ClampMin = "0.01"))
	float EffectScale = 1.0f;

	/**
	 * 飛ぶエフェクトに「飛んでいる秒数」を入れるユーザーパラメーターの名前(User. は付けない)。
	 * Niagara のエフェクトにこの名前の float の User パラメーターがあれば、届く距離 ÷ 速さ を入れる
	 * (パーティクルの寿命につなげておくと、飛んでいるあいだずっと見える)。なければ何もしない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	FName EffectLifetimeParameterName = TEXT("SlashLifetime");

	/**
	 * 飛ぶエフェクトを、出てから何秒で止めるか。
	 * 止めたあとは、その瞬間の絵のまま斬撃といっしょに飛んで、斬撃が消えたらパッと消える。
	 * 0 = 止めない(エフェクトはふつうに流れて、自分の長さで消える)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect", meta = (ClampMin = "0.0"))
	float EffectFreezeTime = 0.1f;

	/**
	 * 止めるのは、このリストのエミッター(エフェクトの中の部品)だけ。
	 * ほかのエミッター(飛び散る火の粉・残像など)は止めずに、ふつうに流れて自分で消える。
	 * 空っぽ = エフェクトぜんぶを止める。名前は Niagara エディタのエミッターの箱の名前
	 * (Niagara Slash の中身:NE_HeightLighting・NE_Mid_Flow・NE_out_・NE_flare・NE_light・NE_Spake01〜03)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash|Effect")
	TArray<FName> FrozenEmitterNames = { TEXT("NE_HeightLighting"), TEXT("NE_Mid_Flow"), TEXT("NE_out_") };

	/** 調整用のコマンドで決めた数字(この PC で 1 つだけ) */
	static FSwordSlashEffectDebug& GetEffectDebug();

	/** 調整用のコマンドを初めて使うとき:FromClass(BP_SwordSlash など)の数字から始める。調整用の数字を返す */
	static FSwordSlashEffectDebug& StartEffectDebug(TSubclassOf<ASwordSlashProjectile> FromClass);

	/** 斬撃の見た目の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash")
	FLinearColor SlashColor = FLinearColor(0.4f, 0.9f, 1.0f, 1.0f);

	/** 斬撃の見た目の明るさ(マテリアル M_LampGlow の Brightness) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash", meta = (ClampMin = "0.0"))
	float SlashBrightness = 20.0f;

	/** 斬撃の見た目のマテリアル(初期値は M_LampGlow) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slash")
	TObjectPtr<UMaterialInterface> SlashMaterial;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Destroyed() override;

	/**
	 * 【各 PC】この PC で見ている人から見て、この斬撃が味方のものなら AllyEffect、敵のものなら EnemyEffect を返す。
	 * 見ている人・持ち主・ゲームの状態のどれかがわからなければ EnemyEffect(危ない色にしておく)。
	 */
	UNiagaraSystem* ChooseSlashEffect(UNiagaraSystem* AllyEffect, UNiagaraSystem* EnemyEffect) const;

	/**
	 * 【サーバー】斬撃のまん中と Target(キャラクター)のまん中を線で結んで、あいだに壁(動かない物)があれば true。
	 * 見えない壁・自分・持ち主・Target は無視する。
	 */
	bool HasWallBetween(const AActor* Target) const;

	/** 【各 PC】今の場所に、エフェクトを 1 回だけ出す(その場に残る。発射・消えるのエフェクト用) */
	void SpawnEffectHere(UNiagaraSystem* Effect) const;

	/**
	 * 【全員の PC】サーバーで斬撃が壁に当たったときに、消す直前に呼ぶ。
	 * 壁に当たったかどうかはサーバーしか知らないので、サーバーから全員に「ここで壁に当たった」と知らせる。
	 * ImpactPoint = 壁に当たった場所・ImpactNormal = 壁から外へ出る向き(長さ 1)。
	 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastWallHit(FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal);

	/** 何かと重なったとき(サーバー):敵のキャラクターならダメージを与えて消える */
	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** 壁に当たる判定(小さい球。斬撃のまん中。これで壁にぶつかるかを調べながら進む) */
	UPROPERTY(VisibleAnywhere, Category = "Slash")
	TObjectPtr<USphereComponent> Collision;

	/** キャラクターに当たる範囲(大きい球。半径 Radius) */
	UPROPERTY(VisibleAnywhere, Category = "Slash")
	TObjectPtr<USphereComponent> HitArea;

	/** 飛んでいるあいだのエフェクト(各 PC で出す。サーバー専用の PC では出さない) */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> FlyEffectComponent;

	/** 飛ぶエフェクトの、止めないほうのエミッターを流す部品(同じエフェクトをもう 1 つ出す。止めるエミッターは出さない) */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> FlyMovingEffectComponent;

	/** 【サーバー】マップにある見えない壁(ブロッキングボリューム)のリスト。通りぬける・壁ごしの判定でも無視する */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> InvisibleWalls;

	/** 見た目(横に平べったい光る板) */
	UPROPERTY(VisibleAnywhere, Category = "Slash")
	TObjectPtr<UStaticMeshComponent> VisualMesh;

private:

	/** 今までに飛んだ距離(cm) */
	float TraveledDistance = 0.0f;

	/** もうダメージを与えたか(1 回だけ当たる) */
	bool bHasHit = false;

	/** 飛ぶエフェクトが出てからの秒(各 PC。EffectFreezeTime になったら止める) */
	float FlyEffectAge = 0.0f;

	/** 飛ぶエフェクトをもう止めたか */
	bool bFlyEffectFrozen = false;
};
