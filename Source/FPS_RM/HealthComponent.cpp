// HealthComponent.cpp

#include "HealthComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "FPSRoundGameMode.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"

UHealthComponent::UHealthComponent()
{
	// HP は毎フレーム計算する必要がないので Tick はオフ(処理が軽くなる)
	PrimaryComponentTick.bCanEverTick = false;

	// このコンポーネントの変数(HP など)を、サーバーから全員の PC に送る
	SetIsReplicatedByDefault(true);
}

void UHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UHealthComponent, CurrentHealth);
	DOREPLIFETIME(UHealthComponent, bIsDead);
}

void UHealthComponent::OnRep_CurrentHealth(float OldHealth)
{
	// クライアントでも、HP が変わったことを Blueprint(HP バーなど)に知らせる
	OnHealthChanged.Broadcast(this, CurrentHealth, CurrentHealth - OldHealth, nullptr);
}

void UHealthComponent::OnRep_IsDead()
{
	// クライアントでも「倒された」を知らせる(ラグドールなどの見た目を、全員の画面で出すため)。
	// 倒した相手の情報は送っていないので、Killer は nullptr
	if (bIsDead)
	{
		OnDeath.Broadcast(GetOwner(), nullptr);
	}
}

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	// ゲーム開始時に HP を最大にする(サーバーだけ。クライアントにはレプリケーションで届く)
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		CurrentHealth = MaxHealth;
		bIsDead = false;
	}

	// 持ち主の Actor の「ダメージを受けた」イベントに、自分の関数をつなぐ。
	// これで Blueprint の「Apply Damage」ノードや、武器のダメージが自動でこのコンポーネントに届く。
	if (AActor* Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.AddDynamic(this, &UHealthComponent::HandleTakeAnyDamage);
	}
}

void UHealthComponent::HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* InstigatedBy, AActor* DamageCauser)
{
	// ダメージを与えた Actor が分からないときは、撃った人のコントローラーで代わりにする
	AActor* Attacker = DamageCauser ? DamageCauser : static_cast<AActor*>(InstigatedBy);
	ReceiveDamage(Damage, Attacker);
}

float UHealthComponent::ReceiveDamage(float Amount, AActor* DamageCauser)
{
	// HP を変えられるのはサーバーだけ(ネット対戦でズルや食い違いが起きないように)
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return 0.0f;
	}

	// ダメージが 0 以下 / 無敵 / すでに倒されている ときは何もしない
	if (Amount <= 0.0f || bInvincible || bIsDead)
	{
		return 0.0f;
	}

	// 味方からの攻撃は、ダメージなし(GameMode の Friendly Fire が OFF のとき)。
	// GameMode はサーバーにしかないが、ここはサーバーでしか通らないので大丈夫
	if (const AFPSRoundGameMode* RoundGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AFPSRoundGameMode>() : nullptr)
	{
		if (!RoundGameMode->CanDamage(DamageCauser, GetOwner()))
		{
			return 0.0f;
		}
	}

	const float OldHealth = CurrentHealth;
	// FMath::Clamp で HP が 0 〜 MaxHealth の範囲からはみ出さないようにする
	CurrentHealth = FMath::Clamp(CurrentHealth - Amount, 0.0f, MaxHealth);
	const float Delta = CurrentHealth - OldHealth; // ダメージなのでマイナスの値になる

	// HP が変わったことを知らせる(Blueprint 側で HPバー更新などに使う)
	OnHealthChanged.Broadcast(this, CurrentHealth, Delta, DamageCauser);

	// HP が 0 になったら倒された扱いにして、OnDeath を 1 回だけ呼ぶ
	if (CurrentHealth <= 0.0f)
	{
		bIsDead = true;
		OnDeath.Broadcast(GetOwner(), DamageCauser);
	}

	return -Delta; // 実際に減った量(プラスの値)を返す
}

float UHealthComponent::Heal(float Amount)
{
	if (Amount <= 0.0f || bIsDead || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return 0.0f;
	}

	const float OldHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.0f, MaxHealth);
	const float Delta = CurrentHealth - OldHealth;

	if (Delta > 0.0f)
	{
		OnHealthChanged.Broadcast(this, CurrentHealth, Delta, nullptr);
	}
	return Delta;
}

void UHealthComponent::ResetHealth()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	const float OldHealth = CurrentHealth;
	CurrentHealth = MaxHealth;
	bIsDead = false;
	OnHealthChanged.Broadcast(this, CurrentHealth, CurrentHealth - OldHealth, nullptr);
}

float UHealthComponent::GetHealthPercent() const
{
	// MaxHealth は 1 以上に制限しているが、念のため 0 で割らないようにする
	return MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0.0f;
}
