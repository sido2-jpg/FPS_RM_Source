// AirstrikeBomb.cpp

#include "AirstrikeBomb.h"
#include "FPSCharacterBase.h"
#include "FPSRoundGameState.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameStateBase.h"
#include "Camera/CameraShakeBase.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	/** 光る球の形(エンジンの球)の直径(cm)。大きさの計算に使う */
	constexpr float SphereMeshDiameter = 100.0f;
}

AAirstrikeBomb::AAirstrikeBomb()
{
	PrimaryActorTick.bCanEverTick = true;

	bReplicates = true;
	SetReplicateMovement(false);
	bAlwaysRelevant = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// --- エンジンに最初から入っている形とマテリアルを読みこむ ---
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(TEXT("/Game/FPS_RM/Materials/M_LampGlow.M_LampGlow"));

	// --- 爆発の音の初期値(Freesound の Huge Explosion・unfa・CC0)---
	static ConstructorHelpers::FObjectFinder<USoundBase> ExplosionSoundAsset(TEXT("/Game/FPS_RM/Audio/Weapons/S_AirstrikeExplosion.S_AirstrikeExplosion"));
	if (ExplosionSoundAsset.Succeeded())
	{
		ExplosionSound.Sounds.Add(ExplosionSoundAsset.Object);
	}

	// --- 爆弾の体(円柱)---
	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Root);
	if (CylinderMesh.Succeeded())
	{
		BodyMesh->SetStaticMesh(CylinderMesh.Object);
	}
	BodyMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 80.0f));
	BodyMesh->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.8f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(false);

	// --- 爆弾の先(下を向いた円すい)---
	NoseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NoseMesh"));
	NoseMesh->SetupAttachment(Root);
	if (ConeMesh.Succeeded())
	{
		NoseMesh->SetStaticMesh(ConeMesh.Object);
	}
	NoseMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	NoseMesh->SetRelativeRotation(FRotator(180.0f, 0.0f, 0.0f));
	NoseMesh->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.4f));
	NoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NoseMesh->SetCastShadow(false);

	// --- 爆発の光る球(最初は見えない)---
	BlastMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlastMesh"));
	BlastMesh->SetupAttachment(Root);
	if (SphereMesh.Succeeded())
	{
		BlastMesh->SetStaticMesh(SphereMesh.Object);
	}
	BlastMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlastMesh->SetCastShadow(false);
	BlastMesh->SetVisibility(false);

	// --- 爆発の光(最初は消えている)---
	BlastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlastLight"));
	BlastLight->SetupAttachment(Root);
	BlastLight->SetVisibility(false);
	BlastLight->SetCastShadows(false);
	BlastLight->SetAttenuationRadius(2500.0f);
	BlastLight->SetLightColor(FLinearColor(1.0f, 0.6f, 0.3f));

	if (GlowMaterial.Succeeded())
	{
		BlastMaterial = GlowMaterial.Object;
	}

	// --- ダメージの段階の初期値(BP の詳細パネルで変えられる)---
	auto AddTier = [this](float Radius, float Damage)
	{
		FAirstrikeDamageTier Tier;
		Tier.Radius = Radius;
		Tier.Damage = Damage;
		DamageTiers.Add(Tier);
	};
	AddTier(300.0f, 10000.0f);
	AddTier(600.0f, 100.0f);
	AddTier(900.0f, 50.0f);
}

void AAirstrikeBomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAirstrikeBomb, TargetLocation);
	DOREPLIFETIME(AAirstrikeBomb, StartServerTime);
}

void AAirstrikeBomb::BeginPlay()
{
	Super::BeginPlay();
}

void AAirstrikeBomb::StartFall(const FVector& InTargetLocation, float InStartServerTime)
{
	TargetLocation = InTargetLocation;
	StartServerTime = InStartServerTime;
	SetActorLocation(TargetLocation + FVector(0.0f, 0.0f, FallHeight));
}

float AAirstrikeBomb::GetDamageForDistance(float Distance) const
{
	// 段階を上から順に見て、最初に「半径以内」になった段のダメージ。どれにも入らなければ 0
	for (const FAirstrikeDamageTier& Tier : DamageTiers) {
		if (Distance <= Tier.Radius) {
			return Tier.Damage;
		}
	}
	return 0.0f;
}

bool AAirstrikeBomb::IsVictimCovered(const FVector& Center, const AActor* Victim) const
{
	if (!Victim)
	{
		return true;
	}

	const FVector Start = Center + FVector(0.0f, 0.0f, CoverCheckHeight);

	// その人の体の高さの半分(わからなければ 90cm)
	float HalfHeight = 90.0f;
	if (const ACharacter* VictimCharacter = Cast<ACharacter>(Victim))
	{
		HalfHeight = VictimCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	// 体の 3 か所(まん中・頭のあたり・足のあたり)のうち、1 か所でも見えていれば「かげにいない」
	const FVector BodyCenter = Victim->GetActorLocation();
	const TArray<FVector> Points = {
		BodyCenter,
		BodyCenter + FVector(0.0f, 0.0f, HalfHeight * 0.8f),
		BodyCenter - FVector(0.0f, 0.0f, HalfHeight * 0.6f)
	};

	const FCollisionObjectQueryParams ObjectTypes(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AirstrikeCover), false, this);

	for (const FVector& Point : Points)
	{
		if (!GetWorld()->LineTraceTestByObjectType(Start, Point, ObjectTypes, Params))
		{
			return false;
		}
	}
	return true;
}

void AAirstrikeBomb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// --- 落ちる(まだ爆発していなくて、落ち始めた時刻が届いていれば)---
	if (!bExploded && StartServerTime > 0.0f)
	{
		const AGameStateBase* GameState = World->GetGameState();
		const float Now = GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
		const float Alpha = FMath::Clamp((Now - StartServerTime) / FallTime, 0.0f, 1.0f);
		SetActorLocation(TargetLocation + FVector(0.0f, 0.0f, FallHeight * (1.0f - Alpha)));

		if (HasAuthority() && Alpha >= 1.0f)
		{
			Explode();
		}
	}

	// --- 爆発の見た目(光る球が大きくなって、小さくなって消える。光はだんだん暗くなる)---
	if (BlastVisualStartTime >= 0.0f)
	{
		const float T = (World->GetTimeSeconds() - BlastVisualStartTime) / BlastVisualTime;
		if (T >= 1.0f)
		{
			BlastMesh->SetVisibility(false);
			BlastLight->SetVisibility(false);
			BlastVisualStartTime = -1.0f;
		}
		else
		{
			// 最初の 3 割で一気に大きくなって、残りの 7 割でしぼむ
			const float Size = (T < 0.3f) ? (T / 0.3f) : (1.0f - (T - 0.3f) / 0.7f);
			const float Scale = FMath::Max(Size, 0.01f) * BlastVisualRadius * 2.0f / SphereMeshDiameter;
			BlastMesh->SetWorldScale3D(FVector(Scale));
			BlastLight->SetIntensity(BlastLightIntensity * (1.0f - T));
		}
	}
}

void AAirstrikeBomb::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;

	const FVector Center = TargetLocation;

	// ダメージは「ラウンド中」だけ(ラウンドが終わったあとに落ちてきたものは、見た目だけ)
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	const bool bCanHurt = !RoundState || RoundState->Phase == ERoundPhase::InProgress;

	if (bCanHurt)
	{
		// 先にリストに集める(ダメージで倒れると、数えている途中で中身が変わることがあるため)
		TArray<AFPSCharacterBase*> Targets;
		for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It) && !It->IsDead())
			{
				Targets.Add(*It);
			}
		}

		for (AFPSCharacterBase* Victim : Targets)
		{
			// 落とした人の味方と自分には当たらない
			if (CallerTeamId >= 0 && Victim->TeamId == CallerTeamId)
			{
				continue;
			}

			const float Distance = FVector::Dist(Center, Victim->GetActorLocation());
			const float Damage = GetDamageForDistance(Distance);
			if (Damage <= 0.0f)
			{
				continue;
			}
			if (IsVictimCovered(Center, Victim))
			{
				continue;
			}

			// ダメージを与えた物(DamageCauser)= この爆弾。GameMode が爆弾から「落とした人」を調べて、キルやダメージの記録に入れる
			UGameplayStatics::ApplyDamage(Victim, Damage, CallerController.Get(), this, UDamageType::StaticClass());
		}
	}

	MulticastExplode(Center);
	SetLifeSpan(BlastVisualTime + 1.0f);
}

void AAirstrikeBomb::MulticastExplode_Implementation(FVector Location)
{
	bExploded = true;
	SetActorLocation(Location);

	BodyMesh->SetVisibility(false);
	NoseMesh->SetVisibility(false);

	// 光る球:マテリアルの色と明るさを入れてから出す
	if (BlastMaterial)
	{
		if (UMaterialInstanceDynamic* Material = BlastMesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BlastMaterial))
		{
			Material->SetVectorParameterValue(TEXT("Color"), BlastColor);
			Material->SetScalarParameterValue(TEXT("Brightness"), BlastBrightness);
		}
	}
	BlastMesh->SetWorldScale3D(FVector(0.01f));
	BlastMesh->SetVisibility(true);

	BlastLight->SetIntensity(BlastLightIntensity);
	BlastLight->SetVisibility(BlastLightIntensity > 0.0f);

	BlastVisualStartTime = GetWorld()->GetTimeSeconds();

	if (ExplosionEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ExplosionEffect, Location);
	}

	FPSSound::PlayAtLocation(this, ExplosionSound, Location);

	if (ExplosionCameraShake)
	{
		UGameplayStatics::PlayWorldCameraShake(this, ExplosionCameraShake, Location, 0.0f, CameraShakeRadius);
	}
}
