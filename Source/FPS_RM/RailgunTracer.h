// RailgunTracer.h
// レールガンの「見た目だけの弾」。
// 当たり判定やダメージは RailgunWeapon が発射の瞬間に済ませているので、
// この弾はまっすぐ飛んで、目標の場所に着いたら消えるだけ。
//
// エフェクトは2種類つけられる:
//   - Trail Effect:弾にくっついて一緒に飛ぶエフェクト(光の尾など)
//   - Beam Effect :「出発点(銃口)→ 今の弾の位置」に線を引くエフェクト(レーザーなど)
//                   弾が進むにつれて線が伸びていき、着いたあとも少し残ってから消える

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RailgunTracer.generated.h"

class UProjectileMovementComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class FPS_RM_API ARailgunTracer : public AActor
{
	GENERATED_BODY()

public:
	ARailgunTracer();

	/** 弾の動きを担当するコンポーネント(速さ・重力などはここで決まる) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Railgun Tracer")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	/** 弾の速さ(cm/秒)。30000 = 秒速300m */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Railgun Tracer", meta = (ClampMin = "100.0"))
	float Speed = 30000.0f;

	/** 何にも当たらなかったときに、最大で何秒後に消えるか */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Railgun Tracer", meta = (ClampMin = "0.1"))
	float MaxLifeTime = 3.0f;

	/**
	 * 目標までの距離を受け取って、ちょうど着くころに消えるようにする。
	 * RailgunWeapon が弾を出した直後に呼ぶ。
	 */
	UFUNCTION(BlueprintCallable, Category = "Railgun Tracer")
	void SetTravelDistance(float Distance);

	// ===== エフェクト:弾にくっついて飛ぶもの =====

	/** 弾にくっついて一緒に飛ぶエフェクト(光の尾など)。弾が消えたあとも少し残ってから消える */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects")
	TObjectPtr<UNiagaraSystem> TrailEffect;

	/** 弾のエフェクトの大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects", meta = (ClampMin = "0.01"))
	float TrailEffectScale = 1.0f;

	// ===== エフェクト:銃口から弾まで線を引くもの(ビーム) =====

	/** 「銃口 → 弾」に線を引くエフェクト(レーザーなど)。弾が進むと線が伸びる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects")
	TObjectPtr<UNiagaraSystem> BeamEffect;

	/** ビームの大きさ(太さ)。1.0 = そのまま */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects", meta = (ClampMin = "0.01"))
	float BeamEffectScale = 1.0f;

	/** ビームのエフェクトの中にある「終点」の設定の名前(Stylized Laser Beam VFX なら LaserEnd) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects")
	FName BeamEndParameterName = TEXT("LaserEnd");

	/** ビームの終点を「出発点からの相対位置」で渡すか。ビームが変な方向に伸びるときに切り替える */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects")
	bool bBeamEndIsRelative = false;

	/** 弾が着いたあと、ビームを何秒残すか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Railgun Tracer|Effects", meta = (ClampMin = "0.0"))
	float BeamLingerTime = 0.3f;

	// ===== 光の棒を銃口から出す =====

	/**
	 * 弾に付けた「光の棒」(スタティックメッシュ)を、銃口より後ろ・着弾点より先に出さないか。
	 * ON にすると、棒は銃口から伸びて出てきて、着弾点に吸いこまれるように短くなって消える。
	 * (OFF だと、出た瞬間に棒の後ろのはしが銃口より後ろになり、相手から見ると体から弾が出ているように見える)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Railgun Tracer|Effects")
	bool bClipStreakToMuzzle = true;

	/**
	 * 撃ってから何秒のあいだ、光の棒の後ろのはしを銃口にくっつけておくか。
	 * 弾は 1 秒に 300m 進むので、最初に画面に出るときには、もう 5〜10m 先にいる。
	 * そのままだと、棒が銃口からはなれた所に急に出て見える → 最初だけ「銃口 〜 弾」をつないで見せる。
	 * 0 にしても、最初の 1 回だけは銃口につながる。長くすると、銃口から伸びる線がはっきり見える
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Railgun Tracer|Effects", meta = (ClampMin = "0.0", EditCondition = "bClipStreakToMuzzle"))
	float StreakMuzzleHoldTime = 0.03f;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 光の棒を探して、元の長さと場所を覚える(BeginPlay で 1 回だけ) */
	void FindStreak();

	/** 光の棒の長さと場所を、「銃口 〜 着弾点」の間だけに見えるように決める(毎フレーム) */
	void UpdateStreak();

	/** 光の棒の部品(BP で付けたスタティックメッシュ)。なければ「なし」 */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> StreakMesh;

	FVector StreakBaseLocation = FVector::ZeroVector;
	FVector StreakBaseScale = FVector::OneVector;
	float StreakBack = 0.0f;
	float StreakFront = 0.0f;
	int32 StreakAxis = 2;
	float TravelDistance = 0.0f;
	float StreakAge = 0.0f;
	int32 StreakTickCount = 0;

	/** ビームの終点を、今の弾の位置にする */
	void UpdateBeamEnd();

	/** 今出ている弾のエフェクト */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> TrailComponent;

	/** 今出ているビーム */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> BeamComponent;

	/** ビームの出発点(弾が出た場所 = 銃口) */
	FVector BeamStartLocation = FVector::ZeroVector;
};
