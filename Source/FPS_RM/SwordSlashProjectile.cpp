// SwordSlashProjectile.cpp

#include "SwordSlashProjectile.h"
#include "FPSCharacterBase.h"
#include "FPSRoundGameState.h"
#include "TimerManager.h"
#include "Engine/BlockingVolume.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitterHandle.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ASwordSlashProjectile::ASwordSlashProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(10.0f);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetGenerateOverlapEvents(true);

	HitArea = CreateDefaultSubobject<USphereComponent>(TEXT("HitArea"));
	HitArea->SetupAttachment(Collision);
	HitArea->InitSphereRadius(60.0f);
	HitArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitArea->SetCollisionObjectType(ECC_WorldDynamic);
	HitArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	HitArea->SetGenerateOverlapEvents(true);
	HitArea->SetCanEverAffectNavigation(false);

	VisualMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisualMesh"));
	VisualMesh->SetupAttachment(Collision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		VisualMesh->SetStaticMesh(CubeMesh.Object);
	}
	VisualMesh->SetRelativeScale3D(FVector(0.1f, 2.0f, 0.15f));
	VisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisualMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(TEXT("/Game/FPS_RM/Materials/M_LampGlow.M_LampGlow"));
	if (GlowMaterial.Succeeded())
	{
		SlashMaterial = GlowMaterial.Object;
	}

	// 飛ぶエフェクトの最初の値 = Fab の Niagara Slash
	// 0.3〜0.4 秒で消えるエフェクトなので、飛んでいるあいだずっと見せるには、寿命をのばしたコピーにさしかえる
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> AllySlashFX(TEXT("/Game/Knife_light/VFX/NE_attack03.NE_attack03"));
	if (AllySlashFX.Succeeded())
	{
		AllyFlyEffect = AllySlashFX.Object;
	}
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> EnemySlashFX(TEXT("/Game/Knife_light/VFX/NE_attack02.NE_attack02"));
	if (EnemySlashFX.Succeeded())
	{
		EnemyFlyEffect = EnemySlashFX.Object;
	}

	// 壁に当たったときのエフェクトの最初の値(ガードの火花・レールガンの着弾と同じ NS_Hit_01。BP_SwordSlash で変えられる)
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> WallHitFX(TEXT("/Game/FreeStylizedLaserBeamVFX/VFX/Hit/NS_Hit_01.NS_Hit_01"));
	if (WallHitFX.Succeeded())
	{
		AllyWallHitEffect = WallHitFX.Object;
		EnemyWallHitEffect = WallHitFX.Object;
	}
}

void ASwordSlashProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ASwordSlashProjectile, Speed, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ASwordSlashProjectile, MaxDistance, COND_InitialOnly);
}

void ASwordSlashProjectile::BeginPlay()
{
	Super::BeginPlay();

	Collision->SetSphereRadius(WallCollisionRadius);
	HitArea->SetSphereRadius(Radius);
	if (AActor* OwnerActor = GetOwner())
	{
		Collision->IgnoreActorWhenMoving(OwnerActor, true);
	}
	HitArea->OnComponentBeginOverlap.AddDynamic(this, &ASwordSlashProjectile::HandleOverlap);

	if (HasAuthority())
	{
		for (TActorIterator<ABlockingVolume> It(GetWorld()); It; ++It)
		{
			InvisibleWalls.Add(*It);
			Collision->IgnoreActorWhenMoving(*It, true);
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		const FSwordSlashEffectDebug& Debug = GetEffectDebug();
		if (Debug.bActive)
		{
			EffectOffset = Debug.Offset;
			EffectRotation = Debug.Rotation;
			EffectFreezeTime = Debug.FreezeTime;
			FrozenEmitterNames = Debug.FrozenEmitterNames;
		}

		UNiagaraSystem* FlyEffect = ChooseSlashEffect(AllyFlyEffect, EnemyFlyEffect);
		const bool bSplitEmitters = FlyEffect && EffectFreezeTime > 0.0f && FrozenEmitterNames.Num() > 0;

		auto MakeFlyComponent = [this, FlyEffect, bSplitEmitters](bool bFrozenPart) -> UNiagaraComponent*
		{
			UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(FlyEffect, Collision, NAME_None,
				EffectOffset, EffectRotation, EAttachLocation::KeepRelativeOffset, true, false);
			if (!Component)
			{
				return nullptr;
			}
			Component->SetRelativeScale3D(FVector(EffectScale));
			if (!EffectLifetimeParameterName.IsNone())
			{
				Component->SetVariableFloat(EffectLifetimeParameterName, MaxDistance / FMath::Max(Speed, 1.0f));
			}
			if (bSplitEmitters)
			{
				for (const FNiagaraEmitterHandle& Handle : FlyEffect->GetEmitterHandles())
				{
					const bool bIsFrozenEmitter = FrozenEmitterNames.Contains(Handle.GetName());
					Component->SetEmitterEnable(Handle.GetName(), bIsFrozenEmitter == bFrozenPart);
				}
			}
			Component->Activate(true);
			return Component;
		};

		if (FlyEffect)
		{
			FlyEffectComponent = MakeFlyComponent(true);
			if (bSplitEmitters)
			{
				FlyMovingEffectComponent = MakeFlyComponent(false);
			}
		}
		if (FlyEffectComponent)
		{
			VisualMesh->SetVisibility(false);
		}

		SpawnEffectHere(ChooseSlashEffect(AllyLaunchEffect, EnemyLaunchEffect));
	}

	if (SlashMaterial)
	{
		if (UMaterialInstanceDynamic* Material = VisualMesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, SlashMaterial))
		{
			Material->SetVectorParameterValue(TEXT("Color"), SlashColor);
			Material->SetScalarParameterValue(TEXT("Brightness"), SlashBrightness);
		}
	}

	SetLifeSpan(MaxDistance / FMath::Max(Speed, 1.0f) + 1.0f);
}

void ASwordSlashProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (FlyEffectComponent && EffectFreezeTime > 0.0f && !bFlyEffectFrozen)
	{
		FlyEffectAge += DeltaSeconds;
		if (FlyEffectAge >= EffectFreezeTime)
		{
			FlyEffectComponent->SetCustomTimeDilation(0.0f);
			bFlyEffectFrozen = true;
		}
	}

	const float Step = Speed * DeltaSeconds;
	const FVector Delta = GetActorForwardVector() * Step;

	if (HasAuthority())
	{
		FHitResult Hit;
		AddActorWorldOffset(Delta, true, &Hit);
		if (Hit.bBlockingHit)
		{
			MulticastWallHit(Hit.ImpactPoint, Hit.ImpactNormal);
			Destroy();
			return;
		}
	}
	else
	{
		AddActorWorldOffset(Delta, false);
	}

	TraveledDistance += Step;
	if (HasAuthority() && TraveledDistance >= MaxDistance)
	{
		Destroy();
	}
}

void ASwordSlashProjectile::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority() || bHasHit)
	{
		return;
	}
	AFPSCharacterBase* Victim = Cast<AFPSCharacterBase>(OtherActor);
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!Victim || Victim == OwnerCharacter || Victim->IsDead())
	{
		return;
	}
	if (OwnerCharacter && Victim->TeamId == OwnerCharacter->TeamId)
	{
		return;
	}
	if (HasWallBetween(Victim))
	{
		return;
	}

	bHasHit = true;
	APawn* OwnerPawn = GetInstigator();
	// ダメージを与えた物 = 持ち主(ふつうの銃と同じ。キルログは持ち主の武器 = 剣)
	UGameplayStatics::ApplyDamage(Victim, Damage, OwnerPawn ? OwnerPawn->GetController() : nullptr,
		OwnerPawn ? static_cast<AActor*>(OwnerPawn) : static_cast<AActor*>(this), UDamageType::StaticClass());
	Destroy();
}

void ASwordSlashProjectile::Destroyed()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		SpawnEffectHere(ChooseSlashEffect(AllyVanishEffect, EnemyVanishEffect));
	}
	Super::Destroyed();
}

FSwordSlashEffectDebug& ASwordSlashProjectile::GetEffectDebug()
{
	static FSwordSlashEffectDebug Debug;
	return Debug;
}

FSwordSlashEffectDebug& ASwordSlashProjectile::StartEffectDebug(TSubclassOf<ASwordSlashProjectile> FromClass)
{
	FSwordSlashEffectDebug& Debug = GetEffectDebug();
	if (!Debug.bActive)
	{
		const ASwordSlashProjectile* Defaults = FromClass ? FromClass->GetDefaultObject<ASwordSlashProjectile>()
			: GetDefault<ASwordSlashProjectile>();
		Debug.Offset = Defaults->EffectOffset;
		Debug.Rotation = Defaults->EffectRotation;
		Debug.FreezeTime = Defaults->EffectFreezeTime;
		Debug.FrozenEmitterNames = Defaults->FrozenEmitterNames;
		Debug.bActive = true;
	}
	return Debug;
}

void ASwordSlashProjectile::SpawnEffectHere(UNiagaraSystem* Effect) const
{
	if (!Effect || !GetWorld())
	{
		return;
	}
	const FVector Location = GetActorTransform().TransformPosition(EffectOffset);
	const FRotator Rotation = (GetActorQuat() * EffectRotation.Quaternion()).Rotator();
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, Location, Rotation, FVector(EffectScale));
}

void ASwordSlashProjectile::MulticastWallHit_Implementation(FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal)
{
	// この関数は、サーバーで斬撃が壁に当たったとき(Tick)に、消す直前に 1 回呼ばれて、全員の PC で動く。
	// 受け取った「当たった場所(ImpactPoint)」に、「壁から外へ出る向き(ImpactNormal)」に合わせてエフェクトを出す。
	if (GetNetMode() == NM_DedicatedServer) {
		return;
	}
	UNiagaraSystem* Effect = ChooseSlashEffect(AllyWallHitEffect, EnemyWallHitEffect);
	if (!Effect) {
		return;
	}
	const FRotator NormalRotation = ImpactNormal.Rotation();
	const FRotator Rotation = (NormalRotation.Quaternion() * WallHitEffectRotation.Quaternion()).Rotator();
	UNiagaraComponent* Spark = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Effect, ImpactPoint, Rotation, FVector(WallHitEffectScale));

	// WallHitEffectDuration 秒たったら、エフェクトをその場でパッと消す
	// (ガードの火花の StopAfter は「新しい火花を出すのをやめるだけ」で、出ている火花が残ったので、こちらは全部すぐ消す)
	if (Spark && WallHitEffectDuration > 0.0f)
	{
		FTimerDelegate KillDelegate = FTimerDelegate::CreateWeakLambda(Spark, [Spark]()
		{
			Spark->DeactivateImmediate();
		});
		FTimerHandle KillHandle;
		GetWorld()->GetTimerManager().SetTimer(KillHandle, KillDelegate, WallHitEffectDuration, false);
		// (斬撃はすぐ消えるので、斬撃ではなく「世界」のタイマーにたのむ)
	}
}

UNiagaraSystem* ASwordSlashProjectile::ChooseSlashEffect(UNiagaraSystem* AllyEffect, UNiagaraSystem* EnemyEffect) const
{
	// この関数は、斬撃が出てきたとき(BeginPlay)と消えたとき(Destroyed)に、各 PC で呼ばれる。
	// AllyEffect と EnemyEffect から、この PC で見ている人にとっての色を 1 つ選んで返す。
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if(!Viewer || !RoundState || !OwnerCharacter) {
			return EnemyEffect;
	}
	const int32 MyTeam = RoundState->GetViewerTeamId(Viewer);
	if (OwnerCharacter->TeamId == MyTeam) {
		return AllyEffect;
	}
	return EnemyEffect;
	
}

bool ASwordSlashProjectile::HasWallBetween(const AActor* Target) const
{
	// この関数は、サーバーで、斬撃の当たる範囲がキャラクターと重なったとき(HandleOverlap)に 1 回呼ばれる。
	// 斬撃のまん中から相手のまん中まで、見えない線(ライントレース)を引いて、壁に当たるかを答える。
	if (!Target || !GetWorld()) {
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordSlashWall), false, this);
	Params.AddIgnoredActor(GetOwner());
	Params.AddIgnoredActor(Target);
	Params.AddIgnoredActor(this);
	for (AActor* wall : InvisibleWalls) {
		Params.AddIgnoredActor(wall);
	}
	FHitResult Hit;
	const FCollisionObjectQueryParams ObjectTypes(ECC_WorldStatic);
	const FVector Start = GetActorLocation();
	const FVector End = Target->GetActorLocation();
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, ObjectTypes, Params))
	{
		return true;
	}
	return false;
}
