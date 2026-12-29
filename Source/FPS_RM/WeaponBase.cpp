// WeaponBase.cpp

#include "WeaponBase.h"
#include "RailgunTracer.h"
#include "FPSCharacterBase.h"
#include "BotCharacter.h"
#include "FPSRoundGameState.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "FPS_RMEffectUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// アニメーション BP に置いた Slot(アニメを流す口)の名前。腕と体で名前がちがう
	const FName WeaponBase_FirstPersonSlotName(TEXT("Arms"));
	const FName WeaponBase_BodySlotName(TEXT("DefaultSlot"));

	/**
	 * 見た目の弾・マズルフラッシュを出す「銃口の場所」を返す。
	 * 自分の画面の銃は「一人称用の描き方」(一人称用の FOV)で描かれるので、画面で見える銃口は、本当の銃口の場所とずれている。
	 * ふつうの描き方の弾やフラッシュを本当の銃口から出すと、画面のまん中寄りから出て見える。
	 * そこで「画面で銃口が見えている所」と同じ方向にある点を計算して返す(相手の画面・ボットの銃は、本当の銃口のまま)。
	 * 名前は、ほかのファイルとかぶらないように WeaponBase_ を付けている(Live Coding・まとめてビルドで、名前がかぶるとエラーになるため)
	 */
	FVector WeaponBase_GetVisualMuzzleLocation(const AActor* Weapon, const USceneComponent* MuzzleComponent)
	{
		const FVector RealLocation = MuzzleComponent->GetComponentLocation();

		// 1. 銃口がくっついている「見た目の部品」(銃のモデル)を、親をたどって探す
		const UPrimitiveComponent* GunModel = nullptr;
		for (const USceneComponent* Part = MuzzleComponent; Part; Part = Part->GetAttachParent())
		{
			GunModel = Cast<UPrimitiveComponent>(Part);
			if (GunModel)
			{
				break;
			}
		}

		// 2. 銃が「一人称用の描き方」でなければ、本当の銃口のまま
		if (!GunModel || GunModel->FirstPersonPrimitiveType != EFirstPersonPrimitiveType::FirstPerson)
		{
			return RealLocation;
		}

		// 3. 持ち主のカメラ(この PC の画面)の情報を取る
		const APawn* OwnerPawn = Cast<APawn>(Weapon->GetOwner());
		const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
		if (!PC || !PC->PlayerCameraManager)
		{
			return RealLocation;
		}

		// 4. 「一人称用の描き方では、本当の場所がどこに描かれるか」を Unreal に計算してもらう。
		//    true = 一人称用の大きさ(First Person Scale 0.6)はかけない
		//    → 画面で銃口が見える所と同じ方向で、本当の銃口と同じくらいの遠さの点になる
		return PC->PlayerCameraManager->GetCameraCacheView().TransformWorldToFirstPerson(RealLocation, true);
	}
}

AWeaponBase::AWeaponBase()
{
	PrimaryActorTick.bCanEverTick = false;

	// 銃はサーバーで作られて、全員の PC にコピーが作られる(レプリケーション)
	bReplicates = true;
	// 銃の位置は、それぞれの PC で「手」や「カメラ」にくっつけるので、位置は送らない
	SetReplicateMovement(false);

	// 見えない土台(ルート)。ルートは Blueprint で回転できないので、銃の見た目はこの子にする。
	// ※ 名前(Root / WeaponMesh / Muzzle)を変えると、Blueprint で設定した位置などが消えるので変えない
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// 銃の見た目。プレイヤーを押したり、自分の弾の当たり判定に引っかかったりしないように、コリジョンはオフ
	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetupAttachment(Root);

	// 銃口。銃のメッシュの子にしておくと、銃と一緒に動く
	Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(WeaponMesh);

	// マガジンだけの見た目。ふだんは隠しておいて、リロード中だけ見せる
	MagazineMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MagazineMesh"));
	MagazineMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MagazineMesh->SetupAttachment(WeaponMesh);
	MagazineMesh->SetVisibility(false);

	// リロードのアニメ:テンプレートに入っているライフルのリロード(2.2 秒)を、最初の値にする
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> ReloadAnimAsset(TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload.MM_Rifle_Reload"));
	if (ReloadAnimAsset.Succeeded())
	{
		ReloadAnim = ReloadAnimAsset.Object;
	}
}

// ========== 名前 ==========

FText AWeaponBase::GetDisplayName() const
{
	return GetDisplayNameOfClass(GetClass());
}

float AWeaponBase::GetDamageAtDistance(float Distance) const
{
	// 減らない設定、または Start より近いなら、そのままのダメージ
	if (FalloffMinMultiplier >= 1.0f || Distance <= FalloffStartRange)
	{
		return Damage;
	}

	// End より遠いなら、いちばん小さいダメージ
	if (FalloffEndRange <= FalloffStartRange || Distance >= FalloffEndRange)
	{
		return Damage * FalloffMinMultiplier;
	}

	// あいだは、まっすぐ(直線で)だんだん減らす。Alpha = 0(Start)〜 1(End)
	const float Alpha = (Distance - FalloffStartRange) / (FalloffEndRange - FalloffStartRange);
	return Damage * FMath::Lerp(1.0f, FalloffMinMultiplier, Alpha);
}

FText AWeaponBase::GetStatsText() const
{
	// ダメージは小数(9.5 など)もあるので、小数点以下 1 けたまで出す(15.0 なら「15」)
	FNumberFormattingOptions DamageFormat;
	DamageFormat.MinimumFractionalDigits = 0;
	DamageFormat.MaximumFractionalDigits = 1;

	// 1 秒に何発か(FireCooldown が 0.1 なら 10 発)
	FNumberFormattingOptions RateFormat;
	RateFormat.MinimumFractionalDigits = 0;
	RateFormat.MaximumFractionalDigits = 1;
	const float ShotsPerSecond = (FireCooldown > 0.0f) ? 1.0f / FireCooldown : 0.0f;

	const FText AmmoText = HasInfiniteAmmo() ? FText::FromString(TEXT("∞")) : FText::AsNumber(MagazineSize);

	return FText::Format(FText::FromString(TEXT("ダメージ {0} ・ 1秒に{1}発 ・ 弾 {2}")),
		FText::AsNumber(Damage, &DamageFormat), FText::AsNumber(ShotsPerSecond, &RateFormat), AmmoText);
}

FText AWeaponBase::GetDisplayNameOfClass(TSubclassOf<AWeaponBase> WeaponClass)
{
	if (!WeaponClass)
	{
		return FText::GetEmpty();
	}

	// CDO(クラスのデフォルトオブジェクト)= その武器の「設定の見本」。
	// 武器を実際に作らなくても、Blueprint で入れた Weapon Name を読める
	const AWeaponBase* Defaults = WeaponClass->GetDefaultObject<AWeaponBase>();
	if (Defaults && !Defaults->WeaponName.IsEmpty())
	{
		return Defaults->WeaponName;
	}

	// Weapon Name が空なら、Blueprint の名前を使う(「BP_AssaultRifle_C」→「AssaultRifle」)
	FString Name = WeaponClass->GetName();
	Name.RemoveFromStart(TEXT("BP_"));
	Name.RemoveFromEnd(TEXT("_C"));
	return FText::FromString(Name);
}

void AWeaponBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 弾の数とリロード中かどうかは、全員に送る(HUD に出すため)
	DOREPLIFETIME(AWeaponBase, CurrentAmmo);
	DOREPLIFETIME(AWeaponBase, bIsReloading);
}

void AWeaponBase::OnRep_AttachmentReplication()
{
	// 何もしない(Super も呼ばない)。くっつけ先は、それぞれの PC のキャラクターが UpdateWeaponAttachment で決める。
	// 理由:サーバーの決めたくっつけ先が届くと、
	// ホストの剣がクライアントから見て頭の近くに浮いたり、クライアントの一人称の剣が体のほうへ行って腕が画面をふさいだりするため
}

void AWeaponBase::BeginPlay()
{
	Super::BeginPlay();

	// 最初は弾が満タン(ラウンドごとにキャラクターが作り直されるので、ラウンドの最初も満タン)
	if (HasAuthority())
	{
		CurrentAmmo = MagazineSize;
	}
}

void AWeaponBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 銃が消えるときに、動いているタイマーを止めておく(消えたあとに撃たないように)
	GetWorldTimerManager().ClearTimer(FireTimerHandle);
	GetWorldTimerManager().ClearTimer(ReloadTimerHandle);
	FPSSound::Stop(ActiveReloadSound);
	ActiveReloadSound = nullptr;
	StopReloadAnims();
	Super::EndPlay(EndPlayReason);
}

// ======================================================================
// 撃つ(サーバー)
// ======================================================================

void AWeaponBase::StartFire()
{
	// 撃つかどうかを決めるのはサーバーだけ
	if (!HasAuthority())
	{
		return;
	}

	bWantsToFire = true;

	// もう次の1発のタイマーが動いているなら、それに任せる
	// (ボットは何度も StartFire を呼ぶので、そのたびに撃ちすぎないように)
	if (GetWorldTimerManager().IsTimerActive(FireTimerHandle))
	{
		return;
	}
	TryFire();
}

void AWeaponBase::StopFire()
{
	bWantsToFire = false;
	GetWorldTimerManager().ClearTimer(FireTimerHandle);
}

void AWeaponBase::TryFire()
{
	if (!HasAuthority() || !bWantsToFire)
	{
		return;
	}

	// リロード中は撃てない(リロードが終わったときに、まだ押していればまた呼ばれる)
	if (bIsReloading)
	{
		return;
	}

	// 弾がなければリロード
	if (!HasAmmo())
	{
		StartReload();
		return;
	}

	// 倒されている・ラウンド中でない ときは撃てない(押し直しが必要)
	if (!IsOwnerAllowedToFire())
	{
		bWantsToFire = false;
		return;
	}

	// 撃った直後の待ち時間中なら、待ち時間が終わったときにもう一度ためす
	const float Now = GetWorld()->GetTimeSeconds();
	const float Wait = LastFireTime + FireCooldown - Now;
	if (Wait > 0.001f)
	{
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AWeaponBase::TryFire, Wait, false);
		return;
	}

	FireShot();

	// セミオート:1回押すごとに1発だけ
	if (!bAutomatic)
	{
		bWantsToFire = false;
		return;
	}

	// 連射:まだ押していて、撃てる弾があれば、FireCooldown 秒後に次の1発
	if (bWantsToFire && !bIsReloading && HasAmmo())
	{
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AWeaponBase::TryFire, FMath::Max(FireCooldown, 0.01f), false);
	}
}

bool AWeaponBase::IsOwnerAllowedToFire() const
{
	// 持ち主が倒されていたら撃てない
	if (const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner()))
	{
		if (OwnerCharacter->IsDead())
		{
			return false;
		}
		if (OwnerCharacter->IsTruckTeleportCharging()) {
			return false;
		}
		// 持ち主が決闘のアニメ中(IsInDuelIntro が true)なら、撃てない(false を返す)。引きずりこむ人も、引きずりこまれる人も
		// (アニメ中は 2 人とも無敵なので、撃てると「無敵のまま、ほかの人を撃てる」になってしまうため)
		if (OwnerCharacter->IsInDuelIntro()) {
			return false;
		}
	}

	// ラウンド制のときは、「ラウンド中」以外は撃てない(カウントダウン中・ラウンドが終わったあとなど)
	if (const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>())
	{
		return RoundState->CanFire();
	}
	return true;
}

// ========== ブレの大きさ ==========

bool AWeaponBase::IsOwnerAiming() const
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	return bHasScope && OwnerCharacter && OwnerCharacter->IsAiming();
}

float AWeaponBase::GetBaseSpread() const
{
	const bool bOwnerIsBot = GetOwner() && GetOwner()->IsA<ABotCharacter>();
	if (!bOwnerIsBot && !IsOwnerAiming())
	{
		return HipSpreadDegrees;
	}
	return SpreadDegrees;
}

float AWeaponBase::GetEffectiveSpread() const
{
	float Spread = GetCurrentSpread();
	if (IsOwnerAiming())
	{
		Spread *= ScopeSpreadMultiplier;
	}
	return Spread;
}

void AWeaponBase::GetAimPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	// 持ち主がプレイヤーやボット(Pawn)なら、その「視点」を照準にする。
	// プレイヤーならカメラの位置と向き = 画面の中心。
	// (ネット対戦では、クライアントのカメラの向きはサーバーに送られているので、サーバーでも分かる)
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (const AController* OwnerController = OwnerPawn->GetController())
		{
			OwnerController->GetPlayerViewPoint(OutLocation, OutRotation);
			return;
		}
		OwnerPawn->GetActorEyesViewPoint(OutLocation, OutRotation);
		return;
	}

	// 持ち主がいないとき(レベルに直接置いたときなど)は、銃口の向きで撃つ
	OutLocation = Muzzle->GetComponentLocation();
	OutRotation = Muzzle->GetComponentRotation();
}

void AWeaponBase::FireShot()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	LastFireTime = World->GetTimeSeconds();

	// --- 0. 弾を1つ減らす(弾が無限なら減らさない) ---
	if (!HasInfiniteAmmo())
	{
		CurrentAmmo = FMath::Max(CurrentAmmo - 1, 0);
	}

	// --- 1. 照準から、まっすぐ見えない線を飛ばす(ライントレース) ---
	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);

	FVector Direction = AimRotation.Vector();

	// ブレの大きさ:腰うちなら Hip Spread Degrees、のぞいているなら小さくする(サーバーが判断するので、ズルはできない)。
	// 腰うちの照準も同じ関数で広がりを決めているので、照準と弾のブレがぴったり合う
	const float Spread = GetEffectiveSpread();
	if (Spread > 0.0f)
	{
		// VRandCone:元の方向を中心にした「円すい」の中から、ランダムな方向を選ぶ
		Direction = FMath::VRandCone(Direction, FMath::DegreesToRadians(Spread));
	}
	const FVector TraceEnd = AimLocation + Direction * MaxRange;

	// 自分(銃)と持ち主(撃った人)には当たらないようにする
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WeaponTrace), true);
	QueryParams.AddIgnoredActor(this);
	if (AActor* OwnerActor = GetOwner())
	{
		QueryParams.AddIgnoredActor(OwnerActor);
	}

	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, AimLocation, TraceEnd, TraceChannel, QueryParams);
	const FVector EndLocation = bHit ? Hit.ImpactPoint : TraceEnd;

	if (bDrawDebugTrace)
	{
		// 当たったら赤、外れたら緑の線を 2 秒間表示(サーバーの画面だけ)
		DrawDebugLine(World, AimLocation, EndLocation, bHit ? FColor::Red : FColor::Green, false, 2.0f, 0, 1.0f);
	}

	// --- 2. 当たった相手にダメージ(サーバーだけ) ---
	if (bHit && Hit.GetActor())
	{
		APawn* OwnerPawn = Cast<APawn>(GetOwner());
		AController* InstigatorController = OwnerPawn ? OwnerPawn->GetController() : nullptr;
		// ダメージを与えた Actor は「撃った人」にする(HealthComponent の OnDeath の Killer になる)
		AActor* DamageCauser = OwnerPawn ? static_cast<AActor*>(OwnerPawn) : static_cast<AActor*>(this);

		// Apply Point Damage は「どこに当たったか」の情報付きのダメージ。
		// HealthComponent はこれも受け取れる(将来ヘッドショットの判定にも使える)
		// 遠いほどダメージを減らす(距離 = 照準の位置から、当たった所まで)
		const float HitDistance = FVector::Dist(AimLocation, Hit.ImpactPoint);
		UGameplayStatics::ApplyPointDamage(Hit.GetActor(), GetDamageAtDistance(HitDistance), Direction, Hit,
			InstigatorController, DamageCauser, UDamageType::StaticClass());
	}

	// --- 3. 子クラスに「撃った」ことを知らせる(ブレを広げるなど) ---
	OnShotFired();

	// --- 4. 全員の PC に「発射の見た目を出して」と伝える ---
	MulticastFired(EndLocation, bHit, Hit.ImpactPoint, Hit.ImpactNormal);

	// --- 5. 弾がなくなったら、自動でリロード ---
	if (!HasAmmo())
	{
		StartReload();
	}
}

// ======================================================================
// リロード(サーバー)
// ======================================================================

void AWeaponBase::StartReload()
{
	// 弾が無限・もうリロード中・弾が満タン なら何もしない
	if (!HasAuthority() || HasInfiniteAmmo() || bIsReloading || CurrentAmmo >= MagazineSize)
	{
		return;
	}

	// 倒されていたらリロードしない
	if (const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner()))
	{
		if (OwnerCharacter->IsDead())
		{
			return;
		}
	}

	// リロード中は撃たない
	GetWorldTimerManager().ClearTimer(FireTimerHandle);

	if (ReloadTime <= 0.0f)
	{
		// リロード時間が 0 なら、すぐ満タン
		CurrentAmmo = MagazineSize;
		return;
	}

	bIsReloading = true;
	UpdateReloadVisuals();   // サーバーでは OnRep は自動で呼ばれないので、自分で呼ぶ

	GetWorldTimerManager().SetTimer(ReloadTimerHandle, this, &AWeaponBase::FinishReload, ReloadTime, false);
}

void AWeaponBase::FinishReload()
{
	CurrentAmmo = MagazineSize;
	bIsReloading = false;
	UpdateReloadVisuals();

	// リロード中もずっと引き金を引いていたら、そのまま撃ち始める
	if (bWantsToFire)
	{
		TryFire();
	}
}

void AWeaponBase::CancelAllActions()
{
	if (!HasAuthority())
	{
		return;
	}

	StopFire();

	if (bIsReloading)
	{
		GetWorldTimerManager().ClearTimer(ReloadTimerHandle);
		bIsReloading = false;
		UpdateReloadVisuals();
	}
}

float AWeaponBase::GetReloadProgress() const
{
	if (!bIsReloading || ReloadTime <= 0.0f)
	{
		return 0.0f;
	}
	const float Elapsed = GetWorld()->GetTimeSeconds() - VisualReloadStartTime;
	return FMath::Clamp(Elapsed / ReloadTime, 0.0f, 1.0f);
}

void AWeaponBase::OnRep_IsReloading()
{
	UpdateReloadVisuals();
}

void AWeaponBase::UpdateReloadVisuals()
{
	// 状態が変わったときだけ、イベントを呼ぶ
	if (bIsReloading == bVisualReloading)
	{
		return;
	}
	bVisualReloading = bIsReloading;

	if (bIsReloading)
	{
		VisualReloadStartTime = GetWorld()->GetTimeSeconds();

		// リロードの音(銃にくっつけて鳴らす。持っている人が動いてもついてくる)
		FPSSound::Stop(ActiveReloadSound);
		ActiveReloadSound = FPSSound::PlayAttached(ReloadSound, WeaponMesh);

		PlayReloadAnims();
		BeginMagazineVisual();

		OnReloadStarted();
	}
	else
	{
		// リロードが終わった / やめた:音がまだ鳴っていたら止める
		FPSSound::Stop(ActiveReloadSound);
		ActiveReloadSound = nullptr;

		StopReloadAnims();
		EndMagazineVisual();

		OnReloadFinished();
	}
}

// ========== リロードのアニメ ==========
// しくみ:リロードを始めると UpdateReloadVisuals が全員の PC で呼ばれる → そこから、アニメーション BP に置いた口(Slot)へアニメを流す。
//         ・自分の画面の腕   = 一人称用のマネキン(ABP_FP_Rifle)の口 Arms
//         ・相手から見た体   = 見えないマネキン(ABP_TP_Rifle)の口 DefaultSlot(みみの体は、このマネキンをまねする)

void AWeaponBase::PlayReloadAnims()
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!OwnerCharacter || !ReloadAnim || ReloadTime <= 0.0f)
	{
		return;
	}

	const float AnimLength = ReloadAnim->GetPlayLength();
	const float StartTime = FMath::Clamp(ReloadAnimStartTime, 0.0f, AnimLength * 0.9f);
	const float PlayRate = (AnimLength - StartTime) / ReloadTime;

	auto PlayOn = [this, PlayRate, StartTime](UAnimInstance* AnimInstance, FName SlotName)
	{
		if (AnimInstance && AnimInstance->PlaySlotAnimationAsDynamicMontage(ReloadAnim, SlotName, ReloadAnimBlendTime, ReloadAnimBlendTime, PlayRate, 1, -1.0f, StartTime))
		{
			ReloadAnimInstances.Add(AnimInstance);
		}
	};

	PlayOn(OwnerCharacter->GetFirstPersonGunAnimInstance(), WeaponBase_FirstPersonSlotName);
	PlayOn(OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr, WeaponBase_BodySlotName);
}

void AWeaponBase::StopReloadAnims()
{
	for (const TWeakObjectPtr<UAnimInstance>& Instance : ReloadAnimInstances)
	{
		if (UAnimInstance* AnimInstance = Instance.Get())
		{
			for (const FName& SlotName : { WeaponBase_FirstPersonSlotName, WeaponBase_BodySlotName })
			{
				if (AnimInstance->IsPlayingSlotAnimation(ReloadAnim, SlotName))
				{
					AnimInstance->StopSlotAnimation(ReloadAnimBlendTime, SlotName);
				}
			}
		}
	}
	ReloadAnimInstances.Reset();
}

float AWeaponBase::GetReloadLeftHandScale() const
{
	if (!bIsReloading) {
		return 1.0f;
	}
	const float Progress = GetReloadProgress();
	const float ReleaseAmount = 1.0f - Progress / LeftHandReleaseTime;
	const float ReturnAmount = (Progress- LeftHandReturnStart)/ LeftHandReturnTime;
	const float Bigger = FMath::Max(ReleaseAmount, ReturnAmount);
	return FMath::Clamp(Bigger, 0.0f, 1.0f);
}

// ========== マガジンが外れる動き ==========
// しくみ:
//   リロードの始まり(BeginMagazineVisual)… 銃を「マガジンなし」のモデルに入れかえて、同じ場所に「マガジンだけ」を見せる(見た目は変わらない)
//   毎フレーム(UpdateMagazineVisual)     … 「今どこ?」を聞いて、変わったら銃 ⇔ 左手 にくっつけ直す
//   リロードの終わり(EndMagazineVisual)  … 元の銃のモデルにもどす
// 左手にくっついている間は、アニメで手が動けば、マガジンもいっしょに動く

EMagazinePlace AWeaponBase::GetMagazinePlace() const
{
	if (!bIsReloading) {
		return EMagazinePlace::Gun;
	}
	if (!ReloadAnim) {
		return EMagazinePlace::Gun;
	}
	const float Progress = GetReloadProgress();
	const float AnimLength = ReloadAnim->GetPlayLength();
	const float PlayLength = AnimLength - ReloadAnimStartTime;
	const float AnimTime = ReloadAnimStartTime +(PlayLength * Progress);
	const bool bTakenOut = AnimTime>= MagazineTakeOutTime;
	const bool bInserted = AnimTime>= MagazineInsertTime;
	if (bTakenOut && !bInserted) {
		return EMagazinePlace::LeftHand;
	}
	return EMagazinePlace::Gun;
}

void AWeaponBase::BeginMagazineVisual()
{
	if (!GunWithoutMagazineMesh || !MagazineOnlyMesh || FullGunMesh)
	{
		return;
	}

	FullGunMesh = WeaponMesh->GetStaticMesh();
	WeaponMesh->SetStaticMesh(GunWithoutMagazineMesh);

	MagazineMesh->SetStaticMesh(MagazineOnlyMesh);
	for (int32 Index = 0; Index < WeaponMesh->GetNumOverrideMaterials(); Index++)
	{
		MagazineMesh->SetMaterial(Index, WeaponMesh->GetMaterial(Index));
	}
	MagazineMesh->SetFirstPersonPrimitiveType(WeaponMesh->FirstPersonPrimitiveType);
	MagazineMesh->SetVisibility(true);
}

void AWeaponBase::EndMagazineVisual()
{
	if (!FullGunMesh)
	{
		return;
	}
	WeaponMesh->SetStaticMesh(FullGunMesh);
	FullGunMesh = nullptr;
	MagazineMesh->SetVisibility(false);
	MagazineMesh->AttachToComponent(WeaponMesh, FAttachmentTransformRules::SnapToTargetIncludingScale);
	CurrentMagazinePlace = EMagazinePlace::Gun;
	MagazineMoveAlpha = 1.0f;
}

void AWeaponBase::UpdateMagazineVisual(float DeltaSeconds)
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!FullGunMesh || !OwnerCharacter)
	{
		return;
	}

	USkeletalMeshComponent* HandMesh = OwnerCharacter->GetVisibleHandMesh();
	const FName HandBone = OwnerCharacter->BodyLeftHandBoneName;
	const EMagazinePlace WantedPlace = HandMesh ? GetMagazinePlace() : EMagazinePlace::Gun;

	if (WantedPlace != CurrentMagazinePlace)
	{
		CurrentMagazinePlace = WantedPlace;
		if (WantedPlace == EMagazinePlace::LeftHand)
		{
			MagazineMesh->AttachToComponent(HandMesh, FAttachmentTransformRules::KeepWorldTransform, HandBone);
		}
		else
		{
			MagazineMesh->AttachToComponent(WeaponMesh, FAttachmentTransformRules::KeepWorldTransform);
		}
		MagazineMoveStart = MagazineMesh->GetRelativeTransform();
		MagazineMoveAlpha = 0.0f;
	}

	// めざす場所。銃なら「ずれなし」= ぴったりはまった場所
	FTransform Target = FTransform::Identity;
	if (CurrentMagazinePlace == EMagazinePlace::LeftHand)
	{
		// 手の大きさがちがっても、マガジンが銃と同じ大きさに見えるように割りもどす
		const FVector Scale = WeaponMesh->GetComponentScale() / HandMesh->GetSocketTransform(HandBone).GetScale3D();
		Target = FTransform(MagazineHandRotation, MagazineHandLocation, Scale);
	}

	MagazineMoveAlpha = FMath::Min(MagazineMoveAlpha + DeltaSeconds / FMath::Max(MagazineMoveTime, 0.001f), 1.0f);
	FTransform Now;
	Now.Blend(MagazineMoveStart, Target, MagazineMoveAlpha);
	MagazineMesh->SetRelativeTransform(Now);
}

// ======================================================================
// 見た目(マルチキャスト:全員の PC で実行される)
// ======================================================================

void AWeaponBase::MulticastFired_Implementation(FVector_NetQuantize EndLocation, bool bHit,
	FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal)
{
	// クライアントの PC でも「撃った」ことを子クラスに知らせる(アサルトライフルのブレの広がりを、この PC でも計算するため)。
	// サーバーは FireShot の中でもう呼んでいるので、2 回にならないように、サーバーでは呼ばない
	if (!HasAuthority())
	{
		OnShotFired();
	}

	HandleFiredVisuals(EndLocation, bHit, ImpactPoint, ImpactNormal);
}

void AWeaponBase::HandleFiredVisuals(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal)
{
	// 銃口の位置は「この PC の画面での」銃口。
	// 自分の画面では一人称の銃から、相手の画面では手に持った銃から弾が出る
	// (自分の画面では「画面で銃口が見えている所」にする)
	const FVector MuzzleLocation = WeaponBase_GetVisualMuzzleLocation(this, Muzzle);

	SpawnFireEffects(EndLocation, bHit, ImpactPoint, ImpactNormal);

	// 銃声(全員の PC で、この PC での銃口の位置から鳴らす)
	FPSSound::PlayAtLocation(this, FireSound, MuzzleLocation);

	// 撃った人の画面だけ、視点をはねさせる
	ApplyRecoil();

	// Blueprint に「撃った」ことを知らせる(音などを追加したいとき用)
	FHitResult Hit;
	Hit.bBlockingHit = bHit;
	Hit.ImpactPoint = ImpactPoint;
	Hit.Location = ImpactPoint;
	Hit.ImpactNormal = ImpactNormal;
	Hit.Normal = ImpactNormal;
	OnFired(MuzzleLocation, EndLocation, bHit, Hit);
}

void AWeaponBase::ApplyRecoil()
{
	if (RecoilPitch <= 0.0f && RecoilYaw <= 0.0f)
	{
		return;
	}

	// この PC で操作している「人間のプレイヤー」が撃ったときだけ(ボットや相手の画面では何もしない)
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	if (!PC)
	{
		return;
	}

	// 視点の向き(コントロールローテーション)を、少し上に・少し左右にずらす。
	// Pitch(ピッチ)= 上下の角度。プラスで上を向く / Yaw(ヨー)= 左右の角度
	FRotator ViewRotation = PC->GetControlRotation();
	ViewRotation.Pitch += RecoilPitch;
	ViewRotation.Yaw += FMath::FRandRange(-RecoilYaw, RecoilYaw);
	PC->SetControlRotation(ViewRotation);
}

void AWeaponBase::SpawnFireEffects(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal)
{
	UWorld* World = GetWorld();
	const FVector MuzzleLocation = WeaponBase_GetVisualMuzzleLocation(this, Muzzle);
	const bool bVisualMuzzleMoved = !MuzzleLocation.Equals(Muzzle->GetComponentLocation(), 0.1f);

	// --- マズルフラッシュ:銃口にくっつけて一瞬出す。弾が飛ぶ向き(照準の先)に向ける ---
	if (MuzzleFlashEffect)
	{
		const FRotator FlashRotation = (EndLocation - MuzzleLocation).Rotation();
		UNiagaraComponent* Flash = nullptr;
		if (bVisualMuzzleMoved)
		{
			// 一人称の銃:銃口にはくっつけずに、見た目の銃口の場所に出す(くっつけると本当の銃口の場所に出てしまうため)。
			// 一瞬で消えるので、銃についてこなくても目立たない
			Flash = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, MuzzleFlashEffect,
				MuzzleLocation, FlashRotation, FVector(1.0f), true, true, ENCPoolMethod::None, false);
		}
		else
		{
			Flash = UNiagaraFunctionLibrary::SpawnSystemAttached(
				MuzzleFlashEffect, Muzzle, NAME_None,
				FVector::ZeroVector, FlashRotation, FVector(1.0f),
				EAttachLocation::SnapToTarget, true, ENCPoolMethod::None, true, false);
		}
		if (Flash)
		{
			// SnapToTarget だと回転が銃口の向きになるので、照準の方向に向け直す
			Flash->SetWorldRotation(FlashRotation);
			FPS_RMEffectUtils::ApplyScale(Flash, MuzzleFlashScale);
			FPS_RMEffectUtils::StopAfter(World, Flash, MuzzleFlashDuration);
		}
	}

	// --- 見た目だけの弾:銃口から、弾が届く場所に向かって飛ばす(この PC だけに出す) ---
	if (TracerClass)
	{
		const FVector ToEnd = EndLocation - MuzzleLocation;

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = Cast<APawn>(GetOwner());
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (ARailgunTracer* Tracer = World->SpawnActor<ARailgunTracer>(TracerClass, MuzzleLocation, ToEnd.Rotation(), SpawnParams))
		{
			Tracer->SetTravelDistance(ToEnd.Size());
		}
	}

	// --- 着弾:何かに当たったときだけ出す ---
	if (!bHit || !ImpactEffect)
	{
		return;
	}

	// 見た目の弾が着くまでの時間(距離 ÷ 弾の速さ)だけ待ってから出す。
	// こうすると「弾が当たった瞬間に火花が出る」ように見える。
	float Delay = 0.0f;
	if (TracerClass)
	{
		const ARailgunTracer* TracerDefaults = TracerClass->GetDefaultObject<ARailgunTracer>();
		const float Distance = FVector::Dist(MuzzleLocation, EndLocation);
		Delay = Distance / FMath::Max(TracerDefaults->Speed, 1.0f);
	}

	// 当たった面の向き(法線)にエフェクトを向ける
	const FVector ImpactLocation = ImpactPoint;
	const FRotator ImpactRotation = ImpactNormal.Rotation();

	// CreateWeakLambda:銃が先に消えていたら、この処理は実行されない(安全のため)
	FTimerDelegate SpawnImpact = FTimerDelegate::CreateWeakLambda(this, [this, ImpactLocation, ImpactRotation]()
	{
		UNiagaraComponent* Impact = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactEffect,
			ImpactLocation, ImpactRotation, FVector(1.0f), true, true, ENCPoolMethod::None, false);
		FPS_RMEffectUtils::ApplyScale(Impact, ImpactEffectScale);
		FPS_RMEffectUtils::StopAfter(GetWorld(), Impact, ImpactEffectDuration);
	});

	if (Delay > KINDA_SMALL_NUMBER)
	{
		FTimerHandle ImpactTimerHandle;
		GetWorldTimerManager().SetTimer(ImpactTimerHandle, SpawnImpact, Delay, false);
	}
	else
	{
		SpawnImpact.Execute();
	}
}
