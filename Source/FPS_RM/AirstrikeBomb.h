// AirstrikeBomb.h
// 予約爆撃(空爆)の爆弾。
//   - サーバーの GameMode が、決めた地点の空(Fall Height だけ上)に出す
//   - Fall Time 秒かけて、決めた地面までまっすぐ落ちる。途中は何にも当たらない(剣などに当たって不発にならない)
//   - 地面に着いたら 1 回だけ爆発する。爆心地からの距離で、Damage Tiers(段階のリスト)からダメージを決める
//   - 壁や屋根のかげにいる人には当たらない(爆心地から線を引いて調べる)
//   - 落とした人(Caller)の味方と自分には当たらない。倒したら落とした人のキルになる(GameMode が数える)
// 見た目は、エンジンに最初から入っている形(円柱・円すい・球)で作ったオリジナル。あとで差しかえられる。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSSound.h"
#include "AirstrikeBomb.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UNiagaraSystem;
class UCameraShakeBase;
class AController;
class UMaterialInterface;

/** 爆発のダメージの段階 1 つぶん(爆心地から Radius cm 以内なら Damage) */
USTRUCT(BlueprintType)
struct FAirstrikeDamageTier
{
	GENERATED_BODY()

	/** 爆心地からの距離(cm)。この距離以内なら、下の Damage を受ける */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.0"))
	float Radius = 300.0f;

	/** そのダメージ(HP 200 のキャラクターなら、200 以上で即死) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.0"))
	float Damage = 100.0f;
};

UCLASS()
class FPS_RM_API AAirstrikeBomb : public AActor
{
	GENERATED_BODY()

public:
	AAirstrikeBomb();

	// ===== 調整する数字(BP の詳細パネルで変えられる) =====

	/** 空に出てから、地面に着くまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.05"))
	float FallTime = 1.0f;

	/** 地面のどれだけ上(cm)に出すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.0"))
	float FallHeight = 6000.0f;

	/**
	 * ダメージの段階のリスト(上から順に見て、最初に「距離が Radius 以内」になった段階のダメージ)。
	 * 初期値:3m 以内 = 即死(10000)、6m 以内 = 100、9m 以内 = 50。行を足せば何段でもできる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike")
	TArray<FAirstrikeDamageTier> DamageTiers;

	/** かげにいるかを調べるとき、爆心地のどれだけ上(cm)から線を引くか(地面に線が当たらないように) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike", meta = (ClampMin = "0.0"))
	float CoverCheckHeight = 50.0f;

	// ===== 見た目(あとで差しかえられる) =====

	/** 爆発の光る球が、いちばん大きくなったときの半径(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual", meta = (ClampMin = "0.0"))
	float BlastVisualRadius = 600.0f;

	/** 爆発の見た目(光る球・光)が消えるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual", meta = (ClampMin = "0.05"))
	float BlastVisualTime = 0.6f;

	/** 爆発の光る球の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual")
	FLinearColor BlastColor = FLinearColor(1.0f, 0.45f, 0.1f, 1.0f);

	/** 爆発の光る球の明るさ(マテリアル M_LampGlow の Brightness) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual", meta = (ClampMin = "0.0"))
	float BlastBrightness = 30.0f;

	/** 爆発の光る球のマテリアル(初期値は M_LampGlow。パラメーター Color と Brightness を使う) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual")
	TObjectPtr<UMaterialInterface> BlastMaterial;

	/** 爆発の瞬間の光の強さ(カンデラ。0 なら光なし) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual", meta = (ClampMin = "0.0"))
	float BlastLightIntensity = 200000.0f;

	/** 爆発のエフェクト(Niagara)。入れれば、光る球といっしょに出る。空なら出ない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual")
	TObjectPtr<UNiagaraSystem> ExplosionEffect;

	/** 爆発で近くの人の画面をゆらす(Camera Shake のクラス)。空ならゆらさない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual")
	TSubclassOf<UCameraShakeBase> ExplosionCameraShake;

	/** 画面がゆれる距離(cm。この中にいる人の画面がゆれる。遠いほど弱い) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Visual", meta = (ClampMin = "0.0"))
	float CameraShakeRadius = 3000.0f;

	/** 爆発の音(空なら鳴らない。初期値は Freesound の Huge Explosion = S_AirstrikeExplosion) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Airstrike|Sound")
	FFPSSound ExplosionSound = FFPSSound(EFPSSoundCategory::Weapon, 20.0f, 200.0f, 1.0f);

	// ===== 落とした人(サーバーの GameMode が、出す前に入れる) =====

	/** 落とした人のチーム(このチームの人には当たらない) */
	int32 CallerTeamId = -1;

	/** 落とした人の戦績の Key(倒したら、この人のキルになる) */
	int32 CallerScoreKey = 0;

	/** 落とした人の名前(キルログに出す) */
	FString CallerName;

	/** 落とした人のコントローラー(人間なら、当てたときにヒットマーカーを出す)。抜けていたら空 */
	TWeakObjectPtr<AController> CallerController;

	/**
	 * 落ちる先(地面の上の点)と、落ち始めたサーバーの時刻を入れる(サーバー。出したすぐあとに呼ぶ)。
	 * 全員の PC に送られて、それぞれの PC で同じように落ちて見える
	 */
	void StartFall(const FVector& InTargetLocation, float InStartServerTime);

	/**
	 * 爆心地からの距離(cm)から、ダメージを決める(Damage Tiers を上から順に見る)。
	 * どの段階にも入らなければ 0(ダメージなし)。
	 */
	float GetDamageForDistance(float Distance) const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 地面に着いた:ダメージを与えて、全員の PC に爆発を見せる(サーバー) */
	void Explode();

	/** その人が、爆心地から見て壁や屋根のかげにいるか(いれば当たらない) */
	bool IsVictimCovered(const FVector& Center, const AActor* Victim) const;

	/** 全員の PC で、爆発の見た目(光る球・光・エフェクト・音・画面のゆれ)を出す */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastExplode(FVector Location);

	/** 爆弾の見た目:円柱の体 */
	UPROPERTY(VisibleAnywhere, Category = "Airstrike|Visual")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	/** 爆弾の見た目:下を向いた円すいの先 */
	UPROPERTY(VisibleAnywhere, Category = "Airstrike|Visual")
	TObjectPtr<UStaticMeshComponent> NoseMesh;

	/** 爆発の光る球(爆発するまでは見えない) */
	UPROPERTY(VisibleAnywhere, Category = "Airstrike|Visual")
	TObjectPtr<UStaticMeshComponent> BlastMesh;

	/** 爆発の光(爆発するまでは消えている) */
	UPROPERTY(VisibleAnywhere, Category = "Airstrike|Visual")
	TObjectPtr<UPointLightComponent> BlastLight;

private:

	/** 落ちる先(地面の上の点)。全員の PC に送られる */
	UPROPERTY(Replicated)
	FVector TargetLocation = FVector::ZeroVector;

	/** 落ち始めたサーバーの時刻(秒)。全員の PC に送られる */
	UPROPERTY(Replicated)
	float StartServerTime = 0.0f;

	/** もう爆発したか(2 回爆発しないように) */
	bool bExploded = false;

	/** この PC で、爆発の見た目を出し始めた時刻(-1 = まだ) */
	float BlastVisualStartTime = -1.0f;
};
