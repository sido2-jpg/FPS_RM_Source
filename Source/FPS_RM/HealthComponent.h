// HealthComponent.h
// HP(体力)を管理するコンポーネント。
// プレイヤーでも敵でも的でも、どの Actor にも「部品」として付けられる。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

class UHealthComponent;

// ===== イベント(デリゲート)の型を宣言 =====
// Blueprint の「イベントディスパッチャー」と同じもの。
// HP が変わったとき:どのコンポーネントか / 新しいHP / 変化量(マイナス=ダメージ、プラス=回復)/ ダメージを与えた Actor
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnHealthChangedSignature, UHealthComponent*, HealthComponent, float, NewHealth, float, Delta, AActor*, DamageCauser);

// HP が 0 になったとき:倒された Actor / 倒した Actor
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDeathSignature, AActor*, DeadActor, AActor*, Killer);

// BlueprintSpawnableComponent を付けると、Blueprint の「コンポーネントを追加」から選べるようになる
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_RM_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHealthComponent();

	// ===== 調整用の数値(エディタの詳細パネルで変更できる) =====

	/** 最大HP(200 = Apex のフルアーマーくらいの硬さ) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = "1.0"))
	float MaxHealth = 200.0f;

	/** true の間はダメージを受けない(デバッグやイベント中の無敵に使う) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	bool bInvincible = false;

	// ===== Blueprint から呼べる関数 =====

	/** ダメージを受ける。実際に減った量を返す */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float ReceiveDamage(float Amount, AActor* DamageCauser = nullptr);

	/** 回復する。実際に増えた量を返す(倒されたあとは回復しない) */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float Heal(float Amount);

	/** HP を最大に戻して、生き返らせる */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void ResetHealth();

	/** 今のHP */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetCurrentHealth() const { return CurrentHealth; }

	/** HP の割合(0.0 〜 1.0)。HPバーの表示に使う */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const;

	/** 倒されているか */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bIsDead; }

	// ===== Blueprint でバインドできるイベント =====

	/** HP が変わったときに呼ばれる */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnHealthChangedSignature OnHealthChanged;

	/** HP が 0 になったときに 1 回だけ呼ばれる */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDeathSignature OnDeath;

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * 今のHP(エディタでは見るだけ。変更は関数を通して行う)。
	 * サーバーで決めた値が、全員の PC に送られる(レプリケーション)
	 */
	UPROPERTY(ReplicatedUsing = OnRep_CurrentHealth, VisibleInstanceOnly, BlueprintReadOnly, Category = "Health")
	float CurrentHealth = 0.0f;

	/** 倒されたかどうか(全員の PC に送られる) */
	UPROPERTY(ReplicatedUsing = OnRep_IsDead, VisibleInstanceOnly, BlueprintReadOnly, Category = "Health")
	bool bIsDead = false;

	/** クライアントで HP が変わったときに呼ばれる。OldHealth = 変わる前の HP */
	UFUNCTION()
	void OnRep_CurrentHealth(float OldHealth);

	/** クライアントで「倒された」が変わったときに呼ばれる */
	UFUNCTION()
	void OnRep_IsDead();

private:
	// 持ち主の Actor が Unreal 標準の「ダメージを与える(Apply Damage)」を受けたときに呼ばれる
	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const class UDamageType* DamageType,
		class AController* InstigatedBy, AActor* DamageCauser);
};
