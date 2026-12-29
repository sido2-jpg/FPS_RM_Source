// FPSCharacterBase.cpp

#include "FPSCharacterBase.h"
#include "HealthComponent.h"
#include "WeaponBase.h"
#include "WeaponPickup.h"
#include "AirstrikeBomb.h"
#include "SwordWeapon.h"
#include "SwordPickup.h"
#include "SwordSlashProjectile.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "FPSRoundGameMode.h"
#include "FPSRoundGameState.h"
#include "Net/UnrealNetwork.h"
#include "FPSPlayerState.h"
#include "FPSPlayerController.h"
#include "TeamMarkerWidget.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/Engine.h"
#include "TruckTeleportSpot.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "FPS_RMEffectUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodyInstance.h"

namespace
{
	/**
	 * モデルの「基本のポーズ」での、ある骨の高さ(足もとから何 cm か)を調べる。
	 * 骨の位置は「親の骨から見た位置」で保存されているので、
	 * その骨 → 親 → 親の親 … と根元(root)までかけ合わせて、足もとから見た位置にする。
	 */
	float GetRefBoneHeight(const USkeletalMesh* Mesh, FName BoneName)
	{
		if (!Mesh)
		{
			return 0.0f;
		}
		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		int32 BoneIndex = RefSkeleton.FindBoneIndex(BoneName);
		if (BoneIndex == INDEX_NONE)
		{
			return 0.0f;
		}

		FTransform ComponentSpace = FTransform::Identity;
		while (BoneIndex != INDEX_NONE)
		{
			ComponentSpace = ComponentSpace * RefSkeleton.GetRefBonePose()[BoneIndex];
			BoneIndex = RefSkeleton.GetParentIndex(BoneIndex);
		}
		return ComponentSpace.GetLocation().Z;
	}
}

AFPSCharacterBase::AFPSCharacterBase()
{
	// 足の速さの最初の値。Unreal の最初の値は 600 だが、速すぎて弾を当てにくいので 450 にした(ボットと同じ)。
	// BP の詳細パネル(Max Walk Speed)で変えたら、そちらの数字が使われる
	GetCharacterMovement()->MaxWalkSpeed = 450.0f;

	// HP のコンポーネントを最初から付けておく
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	// 味方の頭の上に出すマーク。カプセル(体の中心)から 120cm 上に置く
	TeamMarker = CreateDefaultSubobject<UWidgetComponent>(TEXT("TeamMarker"));
	TeamMarker->SetupAttachment(GetCapsuleComponent());
	TeamMarker->SetRelativeLocation(FVector(0.0f, 0.0f, 120.0f));
	TeamMarker->SetWidgetSpace(EWidgetSpace::Screen);   // 画面に直接描く(壁の向こうでも見える・いつも正面を向く)
	TeamMarker->SetDrawAtDesiredSize(true);             // ウィジェットの中身に合わせた大きさで描く
	TeamMarker->SetPivot(FVector2D(0.5f, 1.0f));        // マークの「下の真ん中」を頭の上に合わせる
	TeamMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TeamMarker->SetGenerateOverlapEvents(false);
	TeamMarker->SetVisibility(false);                   // 最初は隠しておく(味方と分かったら出す)

	// 見た目の体。マネキン(Mesh)にくっつけて、いっしょに動く。
	// 当たり判定はマネキンのほうでするので、こちらは当たり判定なし(弾が 2 回当たらないように)
	BodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetMesh());
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetGenerateOverlapEvents(false);

	// 一人称の腕の見た目。最初はマネキン(Mesh)にくっつけておいて、
	// BeginPlay で一人称用のマネキン(FirstPersonMesh)が見つかったら、そちらにくっつけ直す
	FirstPersonArmsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArmsMesh"));
	FirstPersonArmsMesh->SetupAttachment(GetMesh());
	FirstPersonArmsMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonArmsMesh->SetGenerateOverlapEvents(false);
	FirstPersonArmsMesh->SetCastShadow(false);
	FirstPersonArmsMesh->SetOnlyOwnerSee(true);

	// トラックのテレポートのエフェクトと音の初期値。BP の詳細パネルで入れかえられる
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> TeleportEffectAsset(
		TEXT("/Game/AbsorbtionFX/FX/NS_Absorption_Purple.NS_Absorption_Purple"));
	if (TeleportEffectAsset.Succeeded())
	{
		TruckTeleportEffect = TeleportEffectAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> TeleportSoundAsset(
		TEXT("/Game/AbsorbtionFX/Sounds/S_Absorption.S_Absorption"));
	if (TeleportSoundAsset.Succeeded())
	{
		TruckTeleportSound.Sounds.Add(TeleportSoundAsset.Object);
	}

	// 飛んだ先の音の初期値
	static ConstructorHelpers::FObjectFinder<USoundBase> TeleportArriveSoundAsset(
		TEXT("/Game/FPS_RM/Audio/Effects/S_TeleportArrive.S_TeleportArrive"));
	if (TeleportArriveSoundAsset.Succeeded())
	{
		TruckTeleportArriveSound.Sounds.Add(TeleportArriveSoundAsset.Object);
	}
	// ※ 2 倍速は、音のファイルそのものに入れてある(Tools/Python/import_freesound_sounds.py)。速さ(Pitch Range)はふつうの 0.95〜1.05 のまま

	// 真っ二つの切り口の円盤の初期値。BP の詳細パネルで入れかえられる
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SliceDiscMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (SliceDiscMeshAsset.Succeeded())
	{
		SliceDiscMesh = SliceDiscMeshAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SliceDiscMaterialAsset(TEXT("/Game/FPS_RM/Materials/M_LampGlow.M_LampGlow"));
	if (SliceDiscMaterialAsset.Succeeded())
	{
		SliceDiscMaterial = SliceDiscMaterialAsset.Object;
		DuelRingMaterial = SliceDiscMaterialAsset.Object;
	}

	// 決闘のアニメの光の輪の形の初期値
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DuelRingMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (DuelRingMeshAsset.Succeeded())
	{
		DuelRingMesh = DuelRingMeshAsset.Object;
	}
}

bool AFPSCharacterBase::IsUsingBodyMesh() const
{
	return BodyMesh && TeamBodySkins.Num() > 0;
}

// ===== 相手から見た体の左手(IK) =====

bool AFPSCharacterBase::IsWeaponOnBody() const
{
	// 武器が、見た目の体(みみ)にくっついているか
	// (自分の画面では武器はカメラや一人称の腕にくっついている。決闘で地面に刺した剣は、どこにもくっついていない)
	if (!CurrentWeapon || !BodyMesh || !CurrentWeapon->GetRootComponent())
	{
		return false;
	}
	return CurrentWeapon->GetRootComponent()->GetAttachParent() == BodyMesh.Get();
}

FVector AFPSCharacterBase::GetThirdPersonLeftHandIKLocation() const
{
	// 左手を引っぱる場所を「みみの右手の骨(J_Bip_R_Hand)から見た場所」で答える
	// 考え方:① 武器から見た左手の場所 → 世界の中での場所 ② 世界の中での場所 → 右手の骨から見た場所
	// (武器は右手にくっついているので、② の答えは体がどう動いても変わらない = 左手が 1 フレームおくれない)
	if (!CurrentWeapon || !BodyMesh)
	{
		return FVector::ZeroVector;
	}

	const FVector LeftHandWorld = CurrentWeapon->GetActorTransform().TransformPosition(CurrentWeapon->GetThirdPersonLeftHandLocation());

	const FTransform RightHandWorld = BodyMesh->GetSocketTransform(BodyRightHandBoneName, RTS_World);

	return RightHandWorld.InverseTransformPosition(LeftHandWorld);
}

float AFPSCharacterBase::GetThirdPersonLeftHandIKAlpha() const
{
	if (!IsDead() && IsUsingBodyMesh() && CurrentWeapon && IsWeaponOnBody() && CurrentWeapon->bUseThirdPersonLeftHandIK) {
		return ThirdPersonLeftHandIKStrength * CurrentWeapon->GetThirdPersonLeftHandIKScale();
	}
	return 0.0f;
}

// ===== 相手から見た体の左手の向き =====

FRotator AFPSCharacterBase::GetThirdPersonLeftHandIKRotation() const
{
	// 左手の向きを「みみの右手の骨(J_Bip_R_Hand)から見た向き」で答える(考え方は上の GetThirdPersonLeftHandIKLocation と同じ)
	// ① 武器から見た左手の向き → 世界の中での向き ② 世界の中での向き → 右手の骨から見た向き
	if (!CurrentWeapon || !BodyMesh)
	{
		return FRotator::ZeroRotator;
	}

	const FQuat LeftHandWorld = CurrentWeapon->GetActorQuat() * CurrentWeapon->GetThirdPersonLeftHandRotation();

	const FQuat RightHandWorld = BodyMesh->GetSocketQuaternion(BodyRightHandBoneName);

	return (RightHandWorld.Inverse() * LeftHandWorld).Rotator();
}

float AFPSCharacterBase::GetThirdPersonLeftHandIKRotationAlpha() const
{
	// 向きの強さ:武器が「向きも合わせる」なら、場所の強さと同じ。そうでなければ 0(向きはアニメのまま)
	if (!CurrentWeapon || !CurrentWeapon->bUseThirdPersonLeftHandRotation || CurrentWeapon->bDebugLeftHandRotationAnim)
	{
		return 0.0f;
	}
	return GetThirdPersonLeftHandIKAlpha();
}

UAnimSequenceBase* AFPSCharacterBase::GetThirdPersonLeftHandGripPose() const
{
	return CurrentWeapon ? CurrentWeapon->ThirdPersonLeftHandGripPose.Get() : nullptr;
}

float AFPSCharacterBase::GetThirdPersonLeftHandGripPoseTime() const
{
	return CurrentWeapon ? CurrentWeapon->ThirdPersonLeftHandGripPoseTime : 0.0f;
}

float AFPSCharacterBase::GetThirdPersonLeftHandGripAlpha() const
{
	// 指をにぎる形にするのは、左手の向きも合わせているときだけ(向きと指はセット)
	if (!GetThirdPersonLeftHandGripPose())
	{
		return 0.0f;
	}
	return GetThirdPersonLeftHandIKRotationAlpha();
}

static void FPSChar_ShowLeftHandRotLine(int32 Key, const FString& Line)
{
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(Key, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

static int32 FPSChar_SetLeftHandRotation(UWorld* World, const UClass* HeldClass, const FRotator& NewRotation)
{
	int32 Count = 0;
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == HeldClass)
		{
			It->ThirdPersonLeftHandRotation = NewRotation;
			It->bUseThirdPersonLeftHandRotation = true;
			Count++;
		}
	}
	return Count;
}

static int32 FPSChar_SetGuardLeftHandRotation(UWorld* World, const FRotator& NewRotation)
{
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->ThirdPersonGuardLeftHandRotation = NewRotation;
		It->bUseThirdPersonLeftHandRotation = true;
		Count++;
	}
	return Count;
}

void AFPSCharacterBase::TPLeftHandRot(float Pitch, float Yaw, float Roll)
{
	UWorld* World = GetWorld();
	if (!CurrentWeapon || !World)
	{
		return;
	}
	const FRotator NewRotation(Pitch, Yaw, Roll);
	const int32 Count = FPSChar_SetLeftHandRotation(World, CurrentWeapon->GetClass(), NewRotation);
	FPSChar_ShowLeftHandRotLine(9183, FString::Printf(TEXT("[%s] 相手から見た左手の向き: TPLeftHandRot %.1f %.1f %.1f (この画面の %d 本を変えた)"),
		*CurrentWeapon->GetClass()->GetName(), Pitch, Yaw, Roll, Count));
}

void AFPSCharacterBase::TPLeftHandRotAdd(float Pitch, float Yaw, float Roll)
{
	UWorld* World = GetWorld();
	if (!CurrentWeapon || !World)
	{
		return;
	}
	// 今の向きのあとに「手そのものの向きで」少し回す(右に A をかけると、A の外 = 手の骨の向きで回る)
	const FQuat NewQuat = CurrentWeapon->ThirdPersonLeftHandRotation.Quaternion() * FRotator(Pitch, Yaw, Roll).Quaternion();
	const FRotator NewRotation = NewQuat.Rotator();
	const int32 Count = FPSChar_SetLeftHandRotation(World, CurrentWeapon->GetClass(), NewRotation);
	FPSChar_ShowLeftHandRotLine(9183, FString::Printf(TEXT("[%s] 相手から見た左手の向き: TPLeftHandRot %.1f %.1f %.1f (Add %.1f %.1f %.1f・この画面の %d 本)"),
		*CurrentWeapon->GetClass()->GetName(), NewRotation.Pitch, NewRotation.Yaw, NewRotation.Roll, Pitch, Yaw, Roll, Count));
}

void AFPSCharacterBase::TPGuardLeftHandRot(float Pitch, float Yaw, float Roll)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const int32 Count = FPSChar_SetGuardLeftHandRotation(World, FRotator(Pitch, Yaw, Roll));
	FPSChar_ShowLeftHandRotLine(9184, FString::Printf(TEXT("[Sword] 相手から見たガードの左手の向き: TPGuardLeftHandRot %.1f %.1f %.1f (この画面の剣 %d 本)"),
		Pitch, Yaw, Roll, Count));
}

void AFPSCharacterBase::TPGuardLeftHandRotAdd(float Pitch, float Yaw, float Roll)
{
	UWorld* World = GetWorld();
	const ASwordWeapon* Sword = Cast<ASwordWeapon>(CurrentWeapon);
	if (!World || !Sword)
	{
		FPSChar_ShowLeftHandRotLine(9184, TEXT("[Sword] TPGuardLeftHandRotAdd:剣を持ってから打ってね"));
		return;
	}
	const FRotator NewRotation = (Sword->ThirdPersonGuardLeftHandRotation.Quaternion() * FRotator(Pitch, Yaw, Roll).Quaternion()).Rotator();
	const int32 Count = FPSChar_SetGuardLeftHandRotation(World, NewRotation);
	FPSChar_ShowLeftHandRotLine(9184, FString::Printf(TEXT("[Sword] 相手から見たガードの左手の向き: TPGuardLeftHandRot %.1f %.1f %.1f (Add %.1f %.1f %.1f・この画面の剣 %d 本)"),
		NewRotation.Pitch, NewRotation.Yaw, NewRotation.Roll, Pitch, Yaw, Roll, Count));
}

void AFPSCharacterBase::TPLeftHandRotAnim(int32 AnimFlag)
{
	UWorld* World = GetWorld();
	if (!CurrentWeapon || !World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == CurrentWeapon->GetClass())
		{
			It->bDebugLeftHandRotationAnim = (AnimFlag != 0);
			Count++;
		}
	}
	FPSChar_ShowLeftHandRotLine(9185, FString::Printf(TEXT("[%s] 左手の向きをアニメのままにする: TPLeftHandRotAnim %d (この画面の %d 本)"),
		*CurrentWeapon->GetClass()->GetName(), AnimFlag, Count));
}

void AFPSCharacterBase::TPLeftHandRotCapture(int32 GuardFlag)
{
	UWorld* World = GetWorld();
	if (!CurrentWeapon || !World)
	{
		return;
	}
	const UClass* HeldClass = CurrentWeapon->GetClass();

	// ① いちばん近くの相手(自分と同じ種類の武器を、見た目の体に持っている人)をさがす
	const AFPSCharacterBase* Target = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AFPSCharacterBase> It(World); It; ++It)
	{
		const AFPSCharacterBase* Other = *It;
		if (Other == this || !Other->CurrentWeapon || Other->CurrentWeapon->GetClass() != HeldClass || !Other->IsWeaponOnBody())
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Other->GetActorLocation(), GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Target = Other;
		}
	}
	if (!Target)
	{
		FPSChar_ShowLeftHandRotLine(9186, FString::Printf(TEXT("[%s] TPLeftHandRotCapture:同じ武器を持った相手が見つからない"), *HeldClass->GetName()));
		return;
	}

	// ② 相手の左手の骨の、今の向き(世界の中)を、相手の武器から見た向きに直す
	const FQuat LeftHandWorld = Target->BodyMesh->GetSocketQuaternion(BodyLeftHandBoneName);
	const FRotator Captured = (Target->CurrentWeapon->GetActorQuat().Inverse() * LeftHandWorld).Rotator();

	// ③ 武器に入れる(0 = ふだんの向き・1 = 剣のガードの向き)
	int32 Count = 0;
	if (GuardFlag != 0)
	{
		Count = FPSChar_SetGuardLeftHandRotation(World, Captured);
	}
	else
	{
		Count = FPSChar_SetLeftHandRotation(World, HeldClass, Captured);
	}
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == HeldClass)
		{
			It->bDebugLeftHandRotationAnim = false;
		}
	}
	FPSChar_ShowLeftHandRotLine(9186, FString::Printf(TEXT("[%s] %s を写し取った(%s から): %s %.1f %.1f %.1f (この画面の %d 本)"),
		*HeldClass->GetName(),
		GuardFlag != 0 ? TEXT("ガードの左手の向き") : TEXT("左手の向き"),
		*Target->GetName(),
		GuardFlag != 0 ? TEXT("TPGuardLeftHandRot") : TEXT("TPLeftHandRot"),
		Captured.Pitch, Captured.Yaw, Captured.Roll, Count));
}

void AFPSCharacterBase::TPLeftHand(float X, float Y, float Z)
{
	// 相手から見た体の左手でにぎる場所をその場で変える
	// 自分の武器と同じ種類の武器(この画面にあるもの全部)に入れる。相手の武器は相手を見ている画面で変わる
	UWorld* World = GetWorld();
	if (!CurrentWeapon || !World)
	{
		return;
	}

	const UClass* HeldClass = CurrentWeapon->GetClass();
	int32 Count = 0;
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == HeldClass)
		{
			It->ThirdPersonLeftHandLocation = FVector(X, Y, Z);
			Count++;
		}
	}

	const FString Line = FString::Printf(TEXT("[%s] 相手から見た左手: TPLeftHand %.1f %.1f %.1f (この画面の %d 本を変えた)"),
		*HeldClass->GetName(), X, Y, Z, Count);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9180, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::TPGuardLeftHand(float X, float Y, float Z)
{
	// 相手から見た体の、ガードのときの左手の場所をその場で変える(この画面の剣ぜんぶ)
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->ThirdPersonGuardLeftHandLocation = FVector(X, Y, Z);
		Count++;
	}
	const FString Line = FString::Printf(TEXT("[Sword] 相手から見たガードの左手: TPGuardLeftHand %.1f %.1f %.1f (この画面の剣 %d 本を変えた)"), X, Y, Z, Count);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9181, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::TPSwordGuardShow(int32 ShowFlag)
{
	// この画面の剣を持った人を、右クリックなしでガードの形で止める
	// ⚠️ その画面の中だけで「ガードのボタンを押している」ことにする。ホストの画面で打つと、ホストの PC ではガードが効く(調整用なので OK)
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->SetDebugShowBodyGuard(ShowFlag != 0);
		Count++;
	}
	const FString Line = FString::Printf(TEXT("[Sword] 相手から見たガードの形で止める: TPSwordGuardShow %d (この画面の剣 %d 本)"), ShowFlag, Count);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9182, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

// ===== 相手から見た体の右手(決闘で地面に突き立てた剣をにぎる) =====

bool AFPSCharacterBase::ComputeThirdPersonRightHandIKTransform(FTransform& Out) const
{
	// 考え方:ふだん剣は「右手の骨 → SwordSocket(ずれ)→ 剣」の順でくっついている。
	// 剣が地面に刺さっているときは、その逆をたどる:「剣 → ずれを逆にもどす → 右手の骨があるべき所」
	const ASwordWeapon* Sword = GetHeldSword();
	if (!Sword || !BodyMesh)
	{
		return false;
	}

	const USkeletalMeshSocket* Socket = BodyMesh->GetSocketByName(Sword->GetCurrentBodySocketName());
	if (!Socket)
	{
		Socket = BodyMesh->GetSocketByName(Sword->BodySocketName);
	}
	if (!Socket)
	{
		return false;
	}

	const FQuat HandQuat = Sword->GetActorQuat() * Socket->RelativeRotation.Quaternion().Inverse();
	const FVector SocketOffset = Socket->RelativeLocation * BodyMesh->GetComponentScale();
	const FVector HandLocation = Sword->GetActorLocation() - HandQuat.RotateVector(SocketOffset);
	Out = FTransform(HandQuat, HandLocation);
	return true;
}

FVector AFPSCharacterBase::GetThirdPersonRightHandIKLocation() const
{
	FTransform Hand;
	return ComputeThirdPersonRightHandIKTransform(Hand) ? Hand.GetLocation() : FVector::ZeroVector;
}

FRotator AFPSCharacterBase::GetThirdPersonRightHandIKRotation() const
{
	FTransform Hand;
	return ComputeThirdPersonRightHandIKTransform(Hand) ? Hand.Rotator() : FRotator::ZeroRotator;
}

float AFPSCharacterBase::GetThirdPersonRightHandIKAlpha() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (IsDead() || !IsUsingBodyMesh() || !Sword)
	{
		return 0.0f;
	}
	return Sword->GetDuelPlantHandIKAlpha();
}

static void FPSChar_ShowDuelGripLine(int32 Key, const FString& Line)
{
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(Key, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::TPSwordDuelPlantShow(int32 ShowFlag)
{
	// この画面の剣を持った人に、決闘の「剣を突き立てる」動きをさせて止めておく(この画面の中だけ。ゲームのルールは何も変わらない)
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<AFPSCharacterBase> It(World); It; ++It)
	{
		ASwordWeapon* Sword = It->GetHeldSword();
		if (!Sword)
		{
			continue;
		}
		if (ShowFlag != 0)
		{
			Sword->StartDuelPlant();
			Sword->SetDebugDuelPlantShow(true);
		}
		else if (Sword->IsDuelPlanted())
		{
			Sword->StopDuelPlant();
			It->UpdateWeaponAttachment();
		}
		Count++;
	}
	FPSChar_ShowDuelGripLine(9183, FString::Printf(TEXT("[Sword] 決闘の突き立てる形で止める: TPSwordDuelPlantShow %d (この画面の剣 %d 本)"), ShowFlag, Count));
}

void AFPSCharacterBase::TPDuelGrip(float X, float Y, float Z)
{
	// この画面の剣ぜんぶの「柄の場所」を変えて、突き立てている剣は、すぐ新しい場所へ動かす
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->DuelPlantGripOffset = FVector(X, Y, Z);
		if (It->IsDuelPlanted())
		{
			It->UpdateDuelPlantTarget();
		}
		Count++;
	}
	FPSChar_ShowDuelGripLine(9184, FString::Printf(TEXT("[Sword] 決闘の柄の場所: TPDuelGrip %.1f %.1f %.1f (この画面の剣 %d 本)"), X, Y, Z, Count));
}

void AFPSCharacterBase::TPDuelPlantYaw(float Yaw)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->DuelPlantYaw = Yaw;
		if (It->IsDuelPlanted())
		{
			It->UpdateDuelPlantTarget();
		}
		Count++;
	}
	FPSChar_ShowDuelGripLine(9185, FString::Printf(TEXT("[Sword] 決闘の刺さった剣の向き: TPDuelPlantYaw %.1f (この画面の剣 %d 本)"), Yaw, Count));
}

void AFPSCharacterBase::TPDuelHandIK(int32 OnFlag)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<ASwordWeapon> It(World); It; ++It)
	{
		It->SetDebugDuelPlantHandIKOff(OnFlag == 0);
		Count++;
	}
	FPSChar_ShowDuelGripLine(9186, FString::Printf(TEXT("[Sword] 決闘の右手の IK: TPDuelHandIK %d (この画面の剣 %d 本)"), OnFlag, Count));
}

void AFPSCharacterBase::TPDuelGripCapture()
{
	// 突き立てている人の「今のアニメの右手(SwordSocket)」の場所を、体から見た 前・右・足元からの高さ に直して、柄の場所にする
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<AFPSCharacterBase> It(World); It; ++It)
	{
		ASwordWeapon* Sword = It->GetHeldSword();
		if (!Sword || !Sword->IsDuelPlanted() || !It->BodyMesh)
		{
			continue;
		}
		if (!Sword->IsDebugDuelPlantHandIKOff())
		{
			FPSChar_ShowDuelGripLine(9187, TEXT("[Sword] 先に「TPDuelHandIK 0」で右手の IK を止めてから、TPDuelGripCapture を打ってください"));
			return;
		}
		const FVector GripWorld = It->BodyMesh->GetSocketLocation(Sword->GetCurrentBodySocketName());
		const FRotator Facing(0.0f, It->GetActorRotation().Yaw, 0.0f);
		const FVector Feet = It->GetActorLocation() - FVector(0.0f, 0.0f, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const FVector Local = Facing.UnrotateVector(GripWorld - Feet);
		TPDuelGrip(Local.X, Local.Y, Local.Z);
		FPSChar_ShowDuelGripLine(9187, FString::Printf(TEXT("[Sword] 写し取った柄の場所: %.1f %.1f %.1f → BP_Sword の Duel Plant Grip Offset に入れる"), Local.X, Local.Y, Local.Z));
		return;
	}
	FPSChar_ShowDuelGripLine(9187, TEXT("[Sword] 剣を突き立てている人がいません(先に TPSwordDuelPlantShow 1)"));
}

USkeletalMeshComponent* AFPSCharacterBase::GetVisibleBody() const
{
	return IsUsingBodyMesh() ? BodyMesh.Get() : GetMesh();
}

void AFPSCharacterBase::SetupBodyMesh()
{
	USkeletalMeshComponent* Mannequin = GetMesh();
	if (!IsUsingBodyMesh() || !Mannequin)
	{
		return;
	}

	// 1. Body Mesh の見え方を、マネキンに合わせる
	//    (自分の画面では体を見せない・影だけは出す、などの設定。BP_FirstPersonCharacter の Mesh の設定をそのまま写す)
	BodyMesh->SetFirstPersonPrimitiveType(Mannequin->FirstPersonPrimitiveType);
	BodyMesh->SetOwnerNoSee(Mannequin->bOwnerNoSee);
	BodyMesh->SetOnlyOwnerSee(Mannequin->bOnlyOwnerSee);
	BodyMesh->SetCastShadow(Mannequin->CastShadow);
	BodyMesh->SetCastHiddenShadow(Mannequin->bCastHiddenShadow);

	// 2. マネキンは見えなくする。ただし、見えなくてもアニメは毎フレーム動かし続ける
	//    (Body Mesh がマネキンの動きを写すため。当たり判定・ラグドールもマネキンのまま)
	Mannequin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mannequin->SetVisibility(false, false);   // 2 つ目の false = くっついている Body Mesh や銃は見えなくしない
	Mannequin->SetCastShadow(false);          // 見えなくても影を出す設定だと、影が 2 つになるので消す

	// 3. 一人称の腕の準備(スキンを付ける前に)
	SetupFirstPersonArms();

	// 4. 最初のスキンを付ける(チーム番号が届いたら、UpdateTeamVisuals でまた付けかわる)
	UpdateBodySkin();
}

bool AFPSCharacterBase::IsUsingFirstPersonArms() const
{
	return FirstPersonArmsMesh && FirstPersonMannequin && TeamArmsSkins.Num() > 0;
}

bool AFPSCharacterBase::IsHoldingGun() const
{
	// 銃(剣ではない武器)を持っているか
	// 「武器を持っている」かつ「その武器が剣ではない」なら true
	return (CurrentWeapon && !CurrentWeapon->IsA<ASwordWeapon>());
}

bool AFPSCharacterBase::IsHoldingSword() const
{
	// 剣を持っているか
	// 「武器を持っている」かつ「その武器が剣である」なら true
	return (CurrentWeapon && CurrentWeapon->IsA<ASwordWeapon>());
}

FVector AFPSCharacterBase::GetFirstPersonLeftHandIKLocation() const
{
	// 左手を引っぱる場所を「右手の骨(hand_r)から見た場所」で答える
	// 考え方:銃は右手に「手から見た銃のずれ」でくっついている → 銃から見た左手の場所を、そのずれで右手から見た場所に直す
	if (!CurrentWeapon)
	{
		return FVector::ZeroVector;
	}

	FTransform HandOffset = GetCurrentFirstPersonHandOffset();
	HandOffset.SetScale3D(HandOffset.GetScale3D() * CurrentWeapon->ThirdPersonScale);
	return HandOffset.TransformPosition(CurrentWeapon->FirstPersonLeftHandLocation);
}

float AFPSCharacterBase::GetFirstPersonLeftHandIKAlpha() const
{
	// 銃を持っていて、その銃が左手の IK を使う設定なら、強さ(ふつう 1)を答える。それ以外は 0
	if (IsHoldingGun() && CurrentWeapon->bUseFirstPersonLeftHandIK)
	{
		return FirstPersonLeftHandIKStrength * CurrentWeapon->GetReloadLeftHandScale();
	}
	return 0.0f;
}

UAnimInstance* AFPSCharacterBase::GetFirstPersonGunAnimInstance() const
{
	if (IsLocallyControlled() && IsHoldingGun() && FirstPersonMannequin)
	{
		return FirstPersonMannequin->GetAnimInstance();
	}
	return nullptr;
}

// ===== 一人称で剣を両手でにぎる =====

FTransform AFPSCharacterBase::GetFirstPersonSwordHandIKTransform(bool bLeftHand) const
{
	// 剣の柄をにぎる手の場所と向きを、「一人称用のマネキンから見た場所(Component Space)」で答える
	// 考え方:① 剣の「にぎる所」の世界の場所 → ② そこから手のずれだけ動かす → ③ マネキンから見た場所に直す
	const ASwordWeapon* Sword = GetHeldSword();
	if (!Sword || !FirstPersonMannequin)
	{
		return FTransform::Identity;
	}

	const FTransform HandOnSword = bLeftHand ? Sword->GetFirstPersonLeftHandGrip() : Sword->FirstPersonRightHandGrip;
	FTransform GripWorld = Sword->GetGripWorldTransform();
	GripWorld.SetScale3D(FVector::OneVector);
	const FTransform HandWorld = HandOnSword * GripWorld;
	return HandWorld.GetRelativeTransform(FirstPersonMannequin->GetComponentTransform());
}

float AFPSCharacterBase::GetFirstPersonSwordIKAlpha() const
{
	// 剣を持っていれば、両手の IK の強さを答える。それ以外は 0
	if (IsHoldingSword()) {
		return FirstPersonSwordIKStrength;
	}
	return 0.0f;
}

ASwordWeapon* AFPSCharacterBase::GetHeldSword() const
{
	return Cast<ASwordWeapon>(CurrentWeapon);
}

bool AFPSCharacterBase::ShouldUseFirstPersonSwordPose(bool bIsMyPlayer) const
{
	// スイッチが ON、自分のキャラ、剣を持っている、剣用のアニメーション BP が入っている、マネキンとカメラがある ときだけ
	return bAttachFirstPersonMeshToCamera && bIsMyPlayer && IsHoldingSword() && FirstPersonSwordAnimClass
		&& FirstPersonMannequin && FindWeaponAttachComponent();
}

USkeletalMeshComponent* AFPSCharacterBase::FindFirstPersonMannequin()
{
	// もう見つけてあれば、それを返す
	if (FirstPersonMannequin)
	{
		return FirstPersonMannequin;
	}

	// 一人称用のマネキン(BP で作った FirstPersonMesh)を、名前で探す
	// (銃を一人称の手にくっつけるときにも使うので、SetupFirstPersonArms から分けた)
	TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes;
	GetComponents(SkeletalMeshes);
	for (USkeletalMeshComponent* Candidate : SkeletalMeshes)
	{
		if (Candidate && Candidate->GetFName() == FirstPersonMeshComponentName)
		{
			FirstPersonMannequin = Candidate;
			break;
		}
	}
	return FirstPersonMannequin;
}

void AFPSCharacterBase::SetupFirstPersonArms()
{
	if (!FirstPersonArmsMesh || TeamArmsSkins.Num() == 0)
	{
		return;
	}

	// 1. 一人称用のマネキン(BP で作った FirstPersonMesh)を探す
	if (!FindFirstPersonMannequin())
	{
		// ボットには一人称用のマネキンがない → 腕は使わない
		FirstPersonArmsMesh->SetVisibility(false);
		return;
	}

	// 2. 腕を一人称用のマネキンにくっつけ直す。
	//    ABP_MimiFollow(Retarget From = Parent Skeletal Mesh Component)は「くっついている親」の動きをまねするので、
	//    親を一人称用のマネキンにすると、自分の画面の腕の動きをまねするようになる
	FirstPersonArmsMesh->AttachToComponent(FirstPersonMannequin, FAttachmentTransformRules::SnapToTargetIncludingScale);

	// 3. 見え方を一人称用のマネキンに合わせる(一人称の FOV で描く・自分の画面だけに見せる)
	FirstPersonArmsMesh->SetFirstPersonPrimitiveType(FirstPersonMannequin->FirstPersonPrimitiveType);
	FirstPersonArmsMesh->SetOnlyOwnerSee(FirstPersonMannequin->bOnlyOwnerSee);

	// 4. 動きは体の見た目(Body Mesh)と同じアニメーション BP でまねする(みみなら ABP_MimiFollow)
	//    髪・服のゆれの後処理も、体と同じく止める
	FirstPersonArmsMesh->SetAnimInstanceClass(BodyMesh->GetAnimClass());
	FirstPersonArmsMesh->SetDisablePostProcessBlueprint(true);

	// 5. 一人称用のマネキンを見えなくする。ただし、見えなくてもアニメは毎フレーム動かし続ける
	//    (腕がマネキンの動きをまねするため。カメラや銃がマネキンにくっついていても、いっしょには消さない)
	AFPSCharacterBase::FirstPersonMannequin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	AFPSCharacterBase::FirstPersonMannequin->SetVisibility(false, false);
	AFPSCharacterBase::FirstPersonMannequin->SetCastShadow(false);
}

void AFPSCharacterBase::UpdateBodySkin()
{
	if (!IsUsingBodyMesh() || !GetWorld())
	{
		return;
	}
	if (bSlicedInHalf)
	{
		return;
	}

	// 試合ごとのランダム(0 か 1)を足して、スキンの数で割ったあまり → 使うスキンの番号
	// 例:スキン 2 つ、ランダム = 1 なら、チーム0 → 1 番目、チーム1 → 0 番目
	int32 Offset = 0;
	if (const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>())
	{
		Offset = RoundState->TeamSkinOffset;
	}
	const int32 Index = FMath::Abs(TeamId + Offset) % TeamBodySkins.Num();
	USkeletalMesh* WantedSkin = TeamBodySkins[Index];

	// ちがうときだけ付けかえる(0.25 秒ごとに呼ばれるので、毎回付けかえると重い)
	if (WantedSkin && BodyMesh->GetSkeletalMeshAsset() != WantedSkin)
	{
		BodyMesh->SetSkeletalMeshAsset(WantedSkin);

		// 背の高さをマネキンにそろえる(スキンごとに背がちがうかもしれないので、付けかえるたびに計算)
		// 当たり判定はマネキンのままなので、見た目の頭と当たり判定の頭の高さを合わせるため
		const float MannequinHeight = GetRefBoneHeight(GetMesh()->GetSkeletalMeshAsset(), TEXT("head"));

		// 見た目の体の頭の高さ:キャラによって頭の骨の名前がちがう(Belica = head、みみ = J_Bip_C_Head)ので、
		// BodyHeadBoneNames の名前を順に試して、最初に見つかった骨の高さを使う
		float BodyHeight = 0.0f;
		for (const FName& HeadBone : BodyHeadBoneNames)
		{
			const float Height = GetRefBoneHeight(WantedSkin, HeadBone);
			if (Height >0.0f)
			{
				BodyHeight = Height;
				break;
			}
		}

		if (MannequinHeight > 0.0f && BodyHeight > 0.0f)
		{
			const float Scale = FMath::Clamp(MannequinHeight / BodyHeight, 0.5f, 2.0f);
			BodyMesh->SetRelativeScale3D(FVector(Scale));
		}

		// 体を付けかえたら、武器もくっつけ直す(剣は体のソケットにくっつくので、体が決まる前にくっつけた剣を付けかえる)
		// ※ 武器を持っているときだけ。UpdateBodySkin はゲームの始めの BeginPlay(武器を作る前)にも呼ばれる。
		//   そこで UpdateWeaponAttachment を呼ぶと、UpdateFirstPersonMeshForGun が「一人称の腕とカメラの元の場所」を
		//   準備ができる前に覚えてしまい、一人称の表示がくずれるため
		if (CurrentWeapon)
		{
			UpdateWeaponAttachment();
		}
	}

	// 一人称の腕も、体と同じ番号のモデルにする
	// 腕のモデルは体のモデルを切り取ったものなので、大きさ(背の高さをそろえる倍率)も体と同じにする
	if (IsUsingFirstPersonArms())
	{
		USkeletalMesh* WantedArms = TeamArmsSkins[Index % TeamArmsSkins.Num()];
		if (WantedArms && FirstPersonArmsMesh->GetSkeletalMeshAsset() != WantedArms)
		{
			FirstPersonArmsMesh->SetSkeletalMeshAsset(WantedArms);
			FirstPersonArmsMesh->SetRelativeScale3D(BodyMesh->GetRelativeScale3D());
		}
	}

	// Belica 付属の銃を見えなくする(付けかえるとリセットされるので、見えていたらもう一度かくす)
	// 銃の骨の名前(どちらも右手 hand_r の子):
	//   weapon = サブマシンガン、pistol = ピストル
	if (BodyMesh->GetSkeletalMeshAsset())
	{
		const FName HiddenBones[] = { TEXT("weapon"), TEXT("pistol") };
		for (const FName& BoneName : HiddenBones)
		{
			if (BodyMesh->GetBoneIndex(BoneName) != INDEX_NONE && !BodyMesh->IsBoneHiddenByName(BoneName))
			{
				BodyMesh->HideBoneByName(BoneName, EPhysBodyOp::PBO_None);
			}
		}
	}
}

void AFPSCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// チーム番号と、持っている武器は全員に送る
	DOREPLIFETIME(AFPSCharacterBase, TeamId);
	DOREPLIFETIME(AFPSCharacterBase, BotDisplayName);
	DOREPLIFETIME(AFPSCharacterBase, CurrentWeapon);
	DOREPLIFETIME(AFPSCharacterBase, bInDuel);
	DOREPLIFETIME(AFPSCharacterBase, bTruckTeleportCharging);
	DOREPLIFETIME_CONDITION(AFPSCharacterBase, TruckTeleportUsedCount, COND_OwnerOnly);
	DOREPLIFETIME(AFPSCharacterBase, CleaveSliceDirection);
	DOREPLIFETIME(AFPSCharacterBase, DuelIntroRole);

	// のぞいているかは、自分以外に送る(自分の PC では、押した瞬間にもう変わっているので)
	DOREPLIFETIME_CONDITION(AFPSCharacterBase, bIsAiming, COND_SkipOwner);
}

void AFPSCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	// 見た目の体(Belica など)を使うなら、マネキンを見えなくして準備する(武器を作る前に)
	SetupBodyMesh();

	// 弾の当たり判定(ヘッドショットのため)
	// 体をすっぽり包むカプセルで弾を止めると、どこに当たったかわからない。
	// カプセルは弾を通して、見えないマネキンの「骨ごとの当たり判定」(物理アセット)で止めると、当たった骨の名前がわかる
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);

	// のぞいていないときの歩く速さを覚えておく(のぞいているあいだ遅くする設定のため)
	BaseMaxWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;

	// クライアントでは、BeginPlay より先に武器が届いていることがある → ここで武器ごとの速さにしておく
	ApplyAimMoveSpeed();

	// HP が 0 になったら HandleDeath が呼ばれるようにする(全員の PC で)
	HealthComponent->OnDeath.AddDynamic(this, &AFPSCharacterBase::HandleDeath);

	// ダメージを受けたら HandleHealthChanged が呼ばれるようにする(HP を変えるのはサーバーだけなので、サーバーだけ)
	if (HasAuthority())
	{
		HealthComponent->OnHealthChanged.AddDynamic(this, &AFPSCharacterBase::HandleHealthChanged);
	}

	// 武器を作るのはサーバー(1人プレイなら自分)だけ。
	// クライアントには、CurrentWeapon のレプリケーションで届く
	if (HasAuthority())
	{
		SpawnWeapon();
	}

	// 敵・味方の見た目は「画面がある PC」だけで必要(専用サーバーには画面がない)。
	// 0.25 秒ごとに調べ直す(すぐ 1 回目を実行する)
	if (GetNetMode() != NM_DedicatedServer)
	{
		GetWorldTimerManager().SetTimer(TeamVisualsTimerHandle, this, &AFPSCharacterBase::UpdateTeamVisuals, 0.25f, true, 0.0f);
	}
}

// ======================================================================
// 足音・着地の音(全員の PC で、それぞれ鳴らす。ネットでは送らない)
// ======================================================================

void AFPSCharacterBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateFirstPersonSwordArms();
	UpdateFirstPersonReloadArms();
	if (CurrentWeapon)
	{
		CurrentWeapon->UpdateMagazineVisual(DeltaSeconds);
	}
	UpdateSwordCameraDip();
	UpdateDuelIntroVisuals();

	// 画面のない専用サーバーでは、音はいらない
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateFootsteps();
	}
}

void AFPSCharacterBase::UpdateFirstPersonSwordArms()
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!Sword || !FirstPersonMannequin || !Sword->IsFirstPersonStanceActive())
	{
		return;
	}

	FTransform ArmsOffset;
	ArmsOffset.Blend(GetCurrentFirstPersonGunMeshOffset(), Sword->FirstPersonGuardArmsOffset, Sword->GetGuardAlpha());
	const float WarpAlpha = Sword->GetWarpPoseAlpha();
	if (WarpAlpha > 0.0f)
	{
		FTransform WithWarp;
		WithWarp.Blend(ArmsOffset, Sword->FirstPersonWarpArmsOffset, WarpAlpha);
		ArmsOffset = WithWarp;
	}

	// 一人称用のマネキン(FirstPersonMannequin)の「カメラから見た場所」を、まぜた腕のずれ(ArmsOffset)にする
	FirstPersonMannequin->SetRelativeTransform(ArmsOffset);
}

void AFPSCharacterBase::UpdateFirstPersonReloadArms()
{
	if (!FirstPersonMannequin || !IsLocallyControlled() || !IsHoldingGun() || FirstPersonMannequin->GetAttachParent() != FindWeaponAttachComponent())
	{
		bReloadArmsMoved = false;
		return;
	}

	// 進み具合(0 = 始まり・1 = 終わり)から「腕をずらす割合」を決める。
	// 例(まぜる割合 0.2):進み具合 0 → 0・0.1 → 0.5・0.2〜0.8 → 1・0.9 → 0.5・1 → 0(リロードしていないときも 0)
	const float Progress = CurrentWeapon->GetReloadProgress();
	const float Blend = FMath::Max(CurrentWeapon->FirstPersonReloadArmsBlend, 0.01f);
	const float Alpha = FMath::SmoothStep(0.0f, 1.0f, FMath::Min(Progress, 1.0f - Progress) / Blend);
	if (Alpha <= 0.0f && !bReloadArmsMoved)
	{
		return;
	}

	FTransform ArmsOffset = GetCurrentFirstPersonGunMeshOffset();
	const FQuat Turn = (CurrentWeapon->FirstPersonReloadArmsRotation * Alpha).Quaternion();
	const FVector Pivot = CurrentWeapon->FirstPersonReloadArmsPivot;
	// 「まん中を動かさずに回す」には、回してずれた分(Pivot − 回した Pivot)を足してもどす
	const FVector Move = Pivot - Turn.RotateVector(Pivot) + CurrentWeapon->FirstPersonReloadArmsOffset * Alpha;
	ArmsOffset = ArmsOffset * FTransform(Turn, Move);
	FirstPersonMannequin->SetRelativeTransform(ArmsOffset);
	bReloadArmsMoved = Alpha > 0.0f;
}

void AFPSCharacterBase::UpdateSwordCameraDip()
{
	const ASwordWeapon* Sword = GetHeldSword();
	// 自分の画面で剣を構えているときだけ下げる(銃・素手・ほかの人の PC では 0 = 下げない)
	const float WantedDip = (Sword && Sword->IsFirstPersonStanceActive()) ? Sword->GetFirstPersonCameraDip() : 0.0f;
	if (FMath::IsNearlyEqual(WantedDip, AppliedCameraDip))
	{
		return;
	}
	USceneComponent* Camera = FindWeaponAttachComponent();
	if (!Camera)
	{
		return;
	}
	// 「下げたい深さ」と「今の下げ分」のちがいだけ動かす(カメラの元の場所は、銃・剣・素手で変わるので、元の場所は覚えなくてよい)
	Camera->AddRelativeLocation(FVector(0.0f, 0.0f, AppliedCameraDip - WantedDip));
	AppliedCameraDip = WantedDip;
}

bool AFPSCharacterBase::IsMakingFootstepNoise() const
{
	// 足音を鳴らすときと同じ条件(地面の上を、ある程度の速さで動いている)
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	return !IsDead() && Movement && Movement->IsMovingOnGround() && GetVelocity().Size2D() >= FootstepMinSpeed;
}

void AFPSCharacterBase::UpdateFootsteps()
{
	const FVector CurrentLocation = GetActorLocation();
	const FVector Delta = CurrentLocation - LastFootstepLocation;
	const bool bHadLast = bHasLastFootstepLocation;
	LastFootstepLocation = CurrentLocation;
	bHasLastFootstepLocation = true;

	if (!bHadLast || IsDead() || !FootstepSound.HasSound())
	{
		return;
	}

	// 地面の上を、ある程度の速さで動いているときだけ数える
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	const bool bOnGround = Movement && Movement->IsMovingOnGround();
	const float Speed = GetVelocity().Size2D();
	if (!bOnGround || Speed < FootstepMinSpeed)
	{
		// 止まったら、次は歩き始めてすぐ鳴るように、半歩ぶん進めておく
		DistanceSinceFootstep = FMath::Max(DistanceSinceFootstep, FootstepDistance * 0.5f);
		return;
	}

	// 1 フレームで 3m 以上動いたら、ワープ台や出現のときの「瞬間移動」なので数えない
	const float Moved = Delta.Size2D();
	if (Moved > 300.0f)
	{
		return;
	}

	DistanceSinceFootstep += Moved;
	if (DistanceSinceFootstep >= FootstepDistance)
	{
		DistanceSinceFootstep = 0.0f;
		FPSSound::PlayAtLocation(this, FootstepSound, GetFeetLocation(), GetFootstepVolumeScale());
	}
}

void AFPSCharacterBase::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement || !GetWorld())
	{
		return;
	}

	// 落ち始めた(ジャンプ・段差から落ちた):時刻を覚える
	if (Movement->MovementMode == MOVE_Falling)
	{
		FallStartTime = GetWorld()->GetTimeSeconds();
		return;
	}

	// 落ちていて、地面に着いた:少しのあいだ落ちていたなら、着地の音
	if (PrevMovementMode == MOVE_Falling && Movement->IsMovingOnGround() && FallStartTime >= 0.0f)
	{
		const float FallTime = GetWorld()->GetTimeSeconds() - FallStartTime;
		FallStartTime = -1.0f;
		if (FallTime >= LandSoundMinFallTime && !IsDead() && GetNetMode() != NM_DedicatedServer)
		{
			FPSSound::PlayAtLocation(this, LandSound, GetFeetLocation(), GetFootstepVolumeScale());
		}
		// 着地した直後に足音が重ならないように、数え直す
		DistanceSinceFootstep = 0.0f;
	}
}

FVector AFPSCharacterBase::GetFeetLocation() const
{
	// キャラクターの位置はカプセルのまん中なので、カプセルの半分の高さだけ下げる
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	return GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);
}

float AFPSCharacterBase::GetFootstepVolumeScale() const
{
	// この PC で自分が操作しているキャラクターなら、小さめにする(相手の足音を聞きやすくするため)
	// (ボットはホストの PC で操作されているので、IsPlayerControlled で「人間が操作している」かも調べる)
	// 大きさは設定画面の「自分の足音」(PC ごとに保存)
	return (IsLocallyControlled() && IsPlayerControlled()) ? FPSSound::GetOwnFootstepVolume() : 1.0f;
}

void AFPSCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TeamVisualsTimerHandle);
	GetWorldTimerManager().ClearTimer(TruckTeleportTimerHandle);
	StopTruckTeleportChargeVisuals();
	StopDuelCamera();

	// キャラクターが消えるときは、持っている武器も消す(消すのはサーバー。クライアントには自動で伝わる)
	if (CurrentWeapon && HasAuthority())
	{
		CurrentWeapon->Destroy();
		CurrentWeapon = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

// ======================================================================
// 武器
// ======================================================================

void AFPSCharacterBase::SpawnWeapon()
{
	if (!WeaponClass)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;        // 武器の持ち主 = このキャラクター(自分の弾が自分に当たらない)
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	CurrentWeapon = GetWorld()->SpawnActor<AWeaponBase>(WeaponClass, GetActorTransform(), SpawnParams);
	UpdateWeaponAttachment();

	// 武器ごとの歩く速さにする(サーバー。クライアントは OnRep_CurrentWeapon で同じことをする)
	ApplyAimMoveSpeed();
}

void AFPSCharacterBase::EquipWeapon(TSubclassOf<AWeaponBase> NewWeaponClass)
{
	// 武器を作ったり消したりするのはサーバーだけ
	if (!HasAuthority() || !NewWeaponClass)
	{
		return;
	}

	// もう同じ種類の武器を持っているなら、何もしない(弾の数などがリセットされないように)
	if (CurrentWeapon && CurrentWeapon->GetClass() == NewWeaponClass)
	{
		return;
	}

	// 武器を持ちかえるので、スコープはやめる
	SetAiming(false);

	// 今の武器を消す(クライアントの武器も自動で消える)
	if (CurrentWeapon)
	{
		CurrentWeapon->Destroy();
		CurrentWeapon = nullptr;
	}

	// 新しい武器を作る。CurrentWeapon が変わると、クライアントには OnRep_CurrentWeapon で届く
	WeaponClass = NewWeaponClass;
	SpawnWeapon();
}

void AFPSCharacterBase::OnRep_CurrentWeapon()
{
	// 武器が変わったら、スコープはやめる(自分の PC にはのぞいているかが送られてこないので、ここで戻す)
	bIsAiming = false;

	// 武器ごとの歩く速さにする(サーバーと同じ速さにしないと、動きがカクつく)
	ApplyAimMoveSpeed();

	// クライアントに武器が届いたので、この PC での見え方に合わせてくっつける
	UpdateWeaponAttachment();
}

void AFPSCharacterBase::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// 「自分が操作しているか」が変わったかもしれないので、銃の付け先を選び直す
	UpdateWeaponAttachment();
}

USceneComponent* AFPSCharacterBase::FindWeaponAttachComponent() const
{
	// 自分の画面で武器をくっつける部品(ふつうはカメラ)を、名前で探す
	// (一人称用のマネキンをカメラにくっつけるときにも使うので、UpdateWeaponAttachment から分けた)
	if (WeaponAttachComponentName.IsNone())
	{
		return nullptr;
	}
	TArray<USceneComponent*> SceneComponents;
	GetComponents<USceneComponent>(SceneComponents);
	for (USceneComponent* Component : SceneComponents)
	{
		if (Component && Component->GetFName() == WeaponAttachComponentName)
		{
			return Component;
		}
	}
	return nullptr;
}

void AFPSCharacterBase::UpdateFirstPersonMeshForGun(bool bIsMyPlayer)
{
	// 一人称用のマネキンがないキャラ(ボット)は何もしない
	if (!FindFirstPersonMannequin())
	{
		return;
	}

	// 1. 元のくっつき先を覚えておく(最初の 1 回だけ。カメラからもどすときに使う)
	if (!bFirstPersonMeshHomeSaved)
	{
		FirstPersonMeshHomeParent = FirstPersonMannequin->GetAttachParent();
		FirstPersonMeshHomeSocket = FirstPersonMannequin->GetAttachSocketName();
		FirstPersonMeshHomeTransform = FirstPersonMannequin->GetRelativeTransform();
		bFirstPersonMeshHomeSaved = true;
	}

	// 2. 銃の構えにするか決める
	//    自分が操作している + 銃を持っている + カメラが見つかった ときだけ
	USceneComponent* Camera = FindWeaponAttachComponent();
	const bool bUseGunPose = bAttachFirstPersonMeshToCamera && bIsMyPlayer && IsHoldingGun() && Camera;
	const bool bUseSwordPose = ShouldUseFirstPersonSwordPose(bIsMyPlayer);
	const bool bArmsOnCamera = bUseGunPose || bUseSwordPose;

	// カメラの元のくっつき先も覚えておく(最初の 1 回だけ。テンプレートでは「一人称用のマネキンの head ソケット」)
	if (Camera && !bCameraHomeSaved)
	{
		CameraHomeParent = Camera->GetAttachParent();
		CameraHomeSocket = Camera->GetAttachSocketName();
		CameraHomeTransform = Camera->GetRelativeTransform();
		bCameraHomeSaved = true;
	}

	// 3. くっつき先を変える(剣の構えのときも)
	if (bArmsOnCamera)
	{
		// 3-1. カメラがマネキンの子ども(頭にくっついている)なら、先にカプセルへくっつけかえる。
		//      (このままマネキンをカメラにくっつけると「親の親が自分」のぐるぐる回りになって、くっつけられない)
		//      カメラの向きは、Use Pawn Control Rotation で毎フレーム「見ている向き」になるので、場所だけ決めればよい
		if (Camera->IsAttachedTo(FirstPersonMannequin))
		{
			Camera->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			Camera->SetRelativeLocationAndRotation(FirstPersonGunCameraLocation, FRotator::ZeroRotator);
			AppliedCameraDip = 0.0f;
		}

		// 3-2. 銃を持っている:マネキンをカメラの子どもにする → 上下を向くと、腕もいっしょに回る
		if (FirstPersonMannequin->GetAttachParent() != Camera)
		{
			FirstPersonMannequin->AttachToComponent(Camera, FAttachmentTransformRules::KeepRelativeTransform);
		}
		FirstPersonMannequin->SetRelativeTransform(GetCurrentFirstPersonGunMeshOffset());
	}
	else
	{
		// 銃を持っていない(剣・素手)・ほかのプレイヤー:元の場所にもどす。
		// 順番が大事:先にマネキンを体にもどしてから、カメラをマネキンの頭にもどす(逆だと、ぐるぐる回りになる)

		// 3-3. マネキンを元の場所(体の Mesh)にもどす
		if (FirstPersonMeshHomeParent && FirstPersonMannequin->GetAttachParent() != FirstPersonMeshHomeParent)
		{
			FirstPersonMannequin->AttachToComponent(FirstPersonMeshHomeParent, FAttachmentTransformRules::KeepRelativeTransform, FirstPersonMeshHomeSocket);
			FirstPersonMannequin->SetRelativeTransform(FirstPersonMeshHomeTransform);
		}

		// 3-4. カメラを元の場所(マネキンの頭)にもどす
		// ⚠️ Camera は見つからないこともある → if の最初に「Camera があるか」も入れる
		if (Camera && CameraHomeParent && Camera->GetAttachParent() != CameraHomeParent)
		{
			Camera->AttachToComponent(CameraHomeParent, FAttachmentTransformRules::KeepRelativeTransform, CameraHomeSocket);
			Camera->SetRelativeTransform(CameraHomeTransform);
			AppliedCameraDip = 0.0f;
		}
	}

	// 4. アニメーション BP を選ぶ
	TSubclassOf<UAnimInstance> WantedAnimClass = FirstPersonNoGunAnimClass;

	// 銃の構えにするとき(上の 2 で作った true / false)は、WantedAnimClass を「銃を持っているとき」のアニメーション BP に入れかえる
	if (bUseGunPose)
	{
		WantedAnimClass = FirstPersonGunAnimClass;
	}

	// 剣の構えにするとき(上の 2 で作った bUseSwordPose)は、WantedAnimClass を「剣を持っているとき」のアニメーション BP に入れかえる
	if (bUseSwordPose) {
		WantedAnimClass = FirstPersonSwordAnimClass;
	}

	if (WantedAnimClass && FirstPersonMannequin->GetAnimClass() != WantedAnimClass)
	{
		FirstPersonMannequin->SetAnimInstanceClass(WantedAnimClass);
	}
}

// ===== 銃ごとの一人称の位置 =====

FTransform AFPSCharacterBase::GetCurrentFirstPersonGunMeshOffset() const
{
	if (CurrentWeapon && CurrentWeapon->bUseOwnFirstPersonOffsets)
	{
		return CurrentWeapon->FirstPersonGunMeshOffset;
	}
	return FirstPersonGunMeshOffset;
}

FTransform AFPSCharacterBase::GetCurrentFirstPersonHandOffset() const
{
	// 今の銃で使う「手から見た銃の場所」を選ぶ
	if (CurrentWeapon && CurrentWeapon->bUseOwnFirstPersonOffsets)
	{
		return CurrentWeapon->FirstPersonHandOffset;
	}
	return FirstPersonHandOffset;
}

AWeaponBase* AFPSCharacterBase::PrepareGunForOffsetCommand()
{
	// 銃を持っていない(素手・剣)ときは、変える銃がない
	if (!IsHoldingGun())
	{
		return nullptr;
	}

	// その銃のスイッチがまだ OFF なら、今見えている数字(キャラクターの数字)を写してから ON にする
	// (写さないと、銃の C++ の最初の数字に切りかわって、打ったとたんに腕が飛ぶことがある)
	if (!CurrentWeapon->bUseOwnFirstPersonOffsets)
	{
		CurrentWeapon->FirstPersonGunMeshOffset = FirstPersonGunMeshOffset;
		CurrentWeapon->FirstPersonHandOffset = FirstPersonHandOffset;
		CurrentWeapon->bUseOwnFirstPersonOffsets = true;
	}
	return CurrentWeapon;
}

void AFPSCharacterBase::ShowCurrentGunOffsets() const
{
	// 調整用のコマンド(FPGunOffset など)を打ったときに、今の数字を画面の左上に 10 秒出す。
	// 決まった数字は Tools/Python/set_fp_gun_offsets.py の銃の名前の所に書いて実行すると、銃の BP に残る
	if (!GEngine)
	{
		return;
	}
	const FTransform GunMeshOffset = GetCurrentFirstPersonGunMeshOffset();
	const FTransform HandOffset = GetCurrentFirstPersonHandOffset();
	const FVector GunLocation = GunMeshOffset.GetLocation();
	const FRotator GunRotation = GunMeshOffset.Rotator();
	const FVector HandLocation = HandOffset.GetLocation();
	const FRotator HandRotation = HandOffset.Rotator();
	const FString WeaponName = GetNameSafe(CurrentWeapon ? CurrentWeapon->GetClass() : nullptr);
	GEngine->AddOnScreenDebugMessage(9100, 10.0f, FColor::Cyan, FString::Printf(
		TEXT("[%s] FPGunOffset %.1f %.1f %.1f / FPGunRotation %.1f %.1f %.1f / FPHandOffset %.1f %.1f %.1f / FPHandRotation %.1f %.1f %.1f / FPHandScale %.2f"),
		*WeaponName,
		GunLocation.X, GunLocation.Y, GunLocation.Z,
		GunRotation.Pitch, GunRotation.Yaw, GunRotation.Roll,
		HandLocation.X, HandLocation.Y, HandLocation.Z,
		HandRotation.Pitch, HandRotation.Yaw, HandRotation.Roll,
		HandOffset.GetScale3D().X));

	// 左手でにぎる場所も、もう 1 行で出す
	if (CurrentWeapon)
	{
		const FVector LeftHand = CurrentWeapon->FirstPersonLeftHandLocation;
		GEngine->AddOnScreenDebugMessage(9101, 10.0f, FColor::Cyan, FString::Printf(
			TEXT("[%s] FPLeftHand %.1f %.1f %.1f (IK %s)"),
			*WeaponName,
			LeftHand.X, LeftHand.Y, LeftHand.Z,
			CurrentWeapon->bUseFirstPersonLeftHandIK ? TEXT("ON") : TEXT("OFF")));
	}
}

void AFPSCharacterBase::FPGunOffset(float X, float Y, float Z)
{
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}
	Gun->FirstPersonGunMeshOffset.SetLocation(FVector(X, Y, Z));
	UpdateWeaponAttachment();
	ShowCurrentGunOffsets();
}

void AFPSCharacterBase::FPReloadArms(float X, float Y, float Z)
{
	if (!IsHoldingGun())
	{
		return;
	}
	CurrentWeapon->FirstPersonReloadArmsOffset = FVector(X, Y, Z);
}

void AFPSCharacterBase::FPReloadArmsRot(float Pitch, float Yaw, float Roll)
{
	if (!IsHoldingGun())
	{
		return;
	}
	CurrentWeapon->FirstPersonReloadArmsRotation = FRotator(Pitch, Yaw, Roll);
}

USkeletalMeshComponent* AFPSCharacterBase::GetVisibleHandMesh() const
{
	if (GetFirstPersonGunAnimInstance() && IsUsingFirstPersonArms())
	{
		return FirstPersonArmsMesh;
	}
	if (IsUsingBodyMesh())
	{
		return BodyMesh;
	}
	return nullptr;
}

void AFPSCharacterBase::FPMagazine(float X, float Y, float Z)
{
	UWorld* World = GetWorld();
	if (!World || !IsHoldingGun())
	{
		return;
	}
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == CurrentWeapon->GetClass())
		{
			It->MagazineHandLocation = FVector(X, Y, Z);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[%s] FPMagazine %.1f %.1f %.1f"), *CurrentWeapon->GetClass()->GetName(), X, Y, Z);
}

void AFPSCharacterBase::FPMagazineRot(float Pitch, float Yaw, float Roll)
{
	UWorld* World = GetWorld();
	if (!World || !IsHoldingGun())
	{
		return;
	}
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		if (It->GetClass() == CurrentWeapon->GetClass())
		{
			It->MagazineHandRotation = FRotator(Pitch, Yaw, Roll);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[%s] FPMagazineRot %.1f %.1f %.1f"), *CurrentWeapon->GetClass()->GetName(), Pitch, Yaw, Roll);
}

void AFPSCharacterBase::FPGunRotation(float Pitch, float Yaw, float Roll)
{
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}
	Gun->FirstPersonGunMeshOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	UpdateWeaponAttachment();
	ShowCurrentGunOffsets();
}

void AFPSCharacterBase::FPHandOffset(float X, float Y, float Z)
{
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}
	Gun->FirstPersonHandOffset.SetLocation(FVector(X, Y, Z));
	UpdateWeaponAttachment();
	ShowCurrentGunOffsets();
}

void AFPSCharacterBase::FPHandRotation(float Pitch, float Yaw, float Roll)
{
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}
	Gun->FirstPersonHandOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	UpdateWeaponAttachment();
	ShowCurrentGunOffsets();
}

void AFPSCharacterBase::FPHandScale(float Scale)
{
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}
	Gun->FirstPersonHandOffset.SetScale3D(FVector(Scale));
	UpdateWeaponAttachment();
	ShowCurrentGunOffsets();
}

void AFPSCharacterBase::FPLeftHand(float X, float Y, float Z)
{
	// 左手でにぎる場所をその場で変える
	AWeaponBase* Gun = PrepareGunForOffsetCommand();
	if (!Gun)
	{
		return;
	}

	// 銃(Gun)の「左手でにぎる場所」を、打ちこんだ X・Y・Z にする
	Gun->FirstPersonLeftHandLocation = FVector(X, Y, Z);
	// アニメーション BP が毎フレーム読むので、くっつけ直し(UpdateWeaponAttachment)はいらない
	ShowCurrentGunOffsets();
}

// ===== 剣の調整用のコマンド =====
// 決まった数字は、あとで Python のスクリプトで BP_Sword に入れる(PIE を止めると元にもどるため)

void AFPSCharacterBase::ShowCurrentSwordOffsets() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!GEngine || !Sword)
	{
		return;
	}
	const FVector StanceLocation = Sword->FirstPersonStanceOffset.GetLocation();
	const FRotator StanceRotation = Sword->FirstPersonStanceOffset.Rotator();
	const FVector RightLocation = Sword->FirstPersonRightHandGrip.GetLocation();
	const FRotator RightRotation = Sword->FirstPersonRightHandGrip.Rotator();
	const FVector LeftLocation = Sword->FirstPersonLeftHandGrip.GetLocation();
	const FRotator LeftRotation = Sword->FirstPersonLeftHandGrip.Rotator();

	// 腕の場所と IK の強さも出す
	const FTransform ArmsOffset = GetCurrentFirstPersonGunMeshOffset();
	const FVector ArmsLocation = ArmsOffset.GetLocation();
	const FRotator ArmsRotation = ArmsOffset.Rotator();

	// 出す 4 行を作る(コマンドと同じ形にしておくと、そのまま打ち直せる)
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordStance %.1f %.1f %.1f / FPSwordStanceRot %.1f %.1f %.1f"),
		StanceLocation.X, StanceLocation.Y, StanceLocation.Z,
		StanceRotation.Pitch, StanceRotation.Yaw, StanceRotation.Roll));
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordRightHand %.1f %.1f %.1f / FPSwordRightHandRot %.1f %.1f %.1f"),
		RightLocation.X, RightLocation.Y, RightLocation.Z,
		RightRotation.Pitch, RightRotation.Yaw, RightRotation.Roll));
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordLeftHand %.1f %.1f %.1f / FPSwordLeftHandRot %.1f %.1f %.1f"),
		LeftLocation.X, LeftLocation.Y, LeftLocation.Z,
		LeftRotation.Pitch, LeftRotation.Yaw, LeftRotation.Roll));
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordArms %.1f %.1f %.1f / FPSwordArmsRot %.1f %.1f %.1f (%s) / FPSwordIK %.2f"),
		ArmsLocation.X, ArmsLocation.Y, ArmsLocation.Z,
		ArmsRotation.Pitch, ArmsRotation.Yaw, ArmsRotation.Roll,
		Sword->bUseOwnFirstPersonOffsets ? TEXT("剣の数字") : TEXT("キャラクターの数字"),
		FirstPersonSwordIKStrength));

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		GEngine->AddOnScreenDebugMessage(9110 + Index, 10.0f, FColor::Cyan, Lines[Index]);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Lines[Index]);
	}
}

ASwordWeapon* AFPSCharacterBase::PrepareSwordForArmsCommand()
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return nullptr;
	}
	if (!Sword->bUseOwnFirstPersonOffsets)
	{
		Sword->FirstPersonGunMeshOffset = FirstPersonGunMeshOffset;
		Sword->bUseOwnFirstPersonOffsets = true;
	}
	return Sword;
}

void AFPSCharacterBase::FPSwordIK(float Strength)
{
	// 両手の IK の強さをその場で変える
	// キャラクターの「両手の IK の強さ」を、打ちこんだ Strength にする
	FirstPersonSwordIKStrength = Strength;
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordArms(float X, float Y, float Z)
{
	ASwordWeapon* Sword = PrepareSwordForArmsCommand();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGunMeshOffset.SetLocation(FVector(X, Y, Z));
	UpdateWeaponAttachment();
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordArmsRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = PrepareSwordForArmsCommand();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGunMeshOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	UpdateWeaponAttachment();
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordStance(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonStanceOffset.SetLocation(FVector(X, Y, Z));
	UpdateWeaponAttachment();
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordStanceRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonStanceOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	UpdateWeaponAttachment();
	ShowCurrentSwordOffsets();
}

// ===== 剣の 4 つの振り方の調整用のコマンド =====
// 見た目だけの数字なので、自分の PC の剣だけを変える。決まった数字は Python(set_fp_sword.py)で BP_Sword に入れる

void AFPSCharacterBase::ShowCurrentSwordSwings() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!GEngine || !Sword)
	{
		return;
	}
	for (int32 Index = 0; Index < Sword->FirstPersonSwings.Num(); ++Index)
	{
		const FSwordSwingShape& Shape = Sword->FirstPersonSwings[Index];
		const FString Line = FString::Printf(TEXT("[Sword] %d: 始まり FPSwordSwing %d 0 %.1f %.1f %.1f / FPSwordSwingAngle %d 0 %.1f   終わり FPSwordSwing %d 1 %.1f %.1f %.1f / FPSwordSwingAngle %d 1 %.1f"),
			Index + 1,
			Index + 1, Shape.StartLocation.X, Shape.StartLocation.Y, Shape.StartLocation.Z, Index + 1, Shape.StartAngle,
			Index + 1, Shape.EndLocation.X, Shape.EndLocation.Y, Shape.EndLocation.Z, Index + 1, Shape.EndAngle);
		GEngine->AddOnScreenDebugMessage(9130 + Index, 10.0f, FColor::Cyan, Line);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
	}
}

void AFPSCharacterBase::FPSwordSwing(int32 Number, int32 EndFlag, float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	const int32 Index = Number - 1;
	if (!Sword || !Sword->FirstPersonSwings.IsValidIndex(Index))
	{
		return;
	}
	FSwordSwingShape& Shape = Sword->FirstPersonSwings[Index];
	if (EndFlag != 0)
	{
		Shape.EndLocation = FVector(X, Y, Z);
	}
	else
	{
		Shape.StartLocation = FVector(X, Y, Z);
	}
	ShowCurrentSwordSwings();
}

void AFPSCharacterBase::FPSwordSwingAngle(int32 Number, int32 EndFlag, float Angle)
{
	ASwordWeapon* Sword = GetHeldSword();
	const int32 Index = Number - 1;
	if (!Sword || !Sword->FirstPersonSwings.IsValidIndex(Index))
	{
		return;
	}
	FSwordSwingShape& Shape = Sword->FirstPersonSwings[Index];
	if (EndFlag != 0)
	{
		Shape.EndAngle = Angle;
	}
	else
	{
		Shape.StartAngle = Angle;
	}
	ShowCurrentSwordSwings();
}

void AFPSCharacterBase::FPSwordSwingShow(int32 Number, int32 EndFlag)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->SetDebugShowSwing(Number - 1, EndFlag != 0);
	ShowCurrentSwordSwings();
}

void AFPSCharacterBase::FPSwordRightHand(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonRightHandGrip.SetLocation(FVector(X, Y, Z));
	// アニメーション BP が毎フレーム読むので、くっつけ直しはいらない
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordRightHandRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonRightHandGrip.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordLeftHand(float X, float Y, float Z)
{
	// 左手でにぎる場所をその場で変える
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}

	// 剣(Sword)の「左手でにぎる場所」の場所を、打ちこんだ X・Y・Z にする
	Sword->FirstPersonLeftHandGrip.SetLocation(FVector(X, Y, Z));
	ShowCurrentSwordOffsets();
}

void AFPSCharacterBase::FPSwordLeftHandRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonLeftHandGrip.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	ShowCurrentSwordOffsets();
}

// ===== 剣のガードの形の調整用 =====

void AFPSCharacterBase::FPSwordGuard(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardLocation = FVector(X, Y, Z);
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardAngle(float Angle)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardAngle = Angle;
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardRotation = FRotator(Pitch, Yaw, Roll);
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardArms(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardArmsOffset.SetLocation(FVector(X, Y, Z));
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardArmsRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardArmsOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardLeftHand(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardLeftHandGrip.SetLocation(FVector(X, Y, Z));
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardLeftHandRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonGuardLeftHandGrip.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardShow(int32 ShowFlag)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->SetDebugShowGuard(ShowFlag != 0);
	ShowCurrentSwordGuard();
}

void AFPSCharacterBase::FPSwordGuardSpark()
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	const FVector AttackFrom = GetActorLocation() + GetControlRotation().Vector() * 1000.0f;
	Sword->PlayGuardBlockedEffects(AttackFrom);
}

// ===== F の横振りの調整用のコマンド =====
// 見た目だけの数字なので、自分の PC の剣だけを変える。決まった数字は Python(set_fp_sword.py の CLEAVE)で BP_Sword に入れる

void AFPSCharacterBase::FPSwordCleaveCenter(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	FSwordCleaveArc* Arc = GetSwordArcForTuning();
	if (!Arc)
	{
		return;
	}
	Arc->Center = FVector(X, Y, Z);
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveYaw(float StartYaw, float EndYaw)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	FSwordCleaveArc* Arc = GetSwordArcForTuning();
	if (!Arc)
	{
		return;
	}
	Arc->StartYaw = StartYaw;
	Arc->EndYaw = EndYaw;
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveReach(float StartReach, float FullReach, float FullReachYaw)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	FSwordCleaveArc* Arc = GetSwordArcForTuning();
	if (!Arc)
	{
		return;
	}
	Arc->StartReach = StartReach;
	Arc->FullReach = FullReach;
	Arc->FullReachYaw = FullReachYaw;
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveBlade(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	FSwordCleaveArc* Arc = GetSwordArcForTuning();
	if (!Arc)
	{
		return;
	}
	Arc->BladeRotation = FRotator(Pitch, Yaw, Roll);
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveShow(int32 ShowFlag, int32 EndFlag)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->SetDebugShowCleave(ShowFlag != 0 ? (EndFlag != 0 ? 1 : 0) : -1, 0.0f, SwordArcEditTarget);
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveAt(float Yaw)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->SetDebugShowCleave(2, Yaw, SwordArcEditTarget);
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordArcEdit(int32 Target)
{
	SwordArcEditTarget = Target;
	ShowCurrentSwordCleave();
}

void AFPSCharacterBase::FPSwordCleaveTilt(float Tilt)
{
	FSwordCleaveArc* Arc = GetSwordArcForTuning();
	if (!Arc)
	{
		return;
	}
	Arc->PlaneTilt = Tilt;
	ShowCurrentSwordCleave();
}

FSwordCleaveArc* AFPSCharacterBase::GetSwordArcForTuning() const
{
	ASwordWeapon* Sword = GetHeldSword();
	return Sword ? Sword->GetArcForTuning(SwordArcEditTarget) : nullptr;
}

// ===== Q のワープ斬りの調整用のコマンド =====

void AFPSCharacterBase::FPSwordWarp(int32 EndFlag, float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	if (EndFlag != 0)
	{
		Sword->FirstPersonWarpStrike.EndLocation = FVector(X, Y, Z);
	}
	else
	{
		Sword->FirstPersonWarpStrike.StartLocation = FVector(X, Y, Z);
	}
	Sword->SetDebugShowWarp(EndFlag != 0 ? 1 : 0);
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpAngle(int32 EndFlag, float Angle)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	if (EndFlag != 0)
	{
		Sword->FirstPersonWarpStrike.EndAngle = Angle;
	}
	else
	{
		Sword->FirstPersonWarpStrike.StartAngle = Angle;
	}
	Sword->SetDebugShowWarp(EndFlag != 0 ? 1 : 0);
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpRot(int32 EndFlag, float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	// 終わり(EndFlag が 0 ではない)なら、ワープ斬りの EndRotation を、ちがえば StartRotation を、打ちこんだ向きにする(if / else)
	// 打ちこんだ向き = FRotator(Pitch, Yaw, Roll)
	if (EndFlag != 0)
	{
		Sword->FirstPersonWarpStrike.EndRotation = FRotator(Pitch, Yaw, Roll);
	}
	else
	{
		Sword->FirstPersonWarpStrike.StartRotation = FRotator(Pitch, Yaw, Roll);
	}
	Sword->SetDebugShowWarp(EndFlag != 0 ? 1 : 0);
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpShow(int32 ShowFlag, int32 EndFlag)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->SetDebugShowWarp(ShowFlag != 0 ? (EndFlag != 0 ? 1 : 0) : -1);
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpCrouch(float Depth)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->WarpCrouchDepth = FMath::Max(0.0f, Depth);
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpArms(float X, float Y, float Z)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonWarpArmsOffset.SetLocation(FVector(X, Y, Z));
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::FPSwordWarpArmsRot(float Pitch, float Yaw, float Roll)
{
	ASwordWeapon* Sword = GetHeldSword();
	if (!Sword)
	{
		return;
	}
	Sword->FirstPersonWarpArmsOffset.SetRotation(FRotator(Pitch, Yaw, Roll).Quaternion());
	ShowCurrentSwordWarp();
}

void AFPSCharacterBase::ShowCurrentSwordWarp() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!GEngine || !Sword)
	{
		return;
	}
	const FSwordSwingShape& Warp = Sword->FirstPersonWarpStrike;
	const FString Line = FString::Printf(TEXT("[Sword] ワープ斬り: FPSwordWarp 0 %.1f %.1f %.1f / FPSwordWarpAngle 0 %.1f / FPSwordWarpRot 0 %.1f %.1f %.1f / FPSwordWarp 1 %.1f %.1f %.1f / FPSwordWarpAngle 1 %.1f / FPSwordWarpRot 1 %.1f %.1f %.1f / FPSwordWarpCrouch %.1f"),
		Warp.StartLocation.X, Warp.StartLocation.Y, Warp.StartLocation.Z, Warp.StartAngle,
		Warp.StartRotation.Pitch, Warp.StartRotation.Yaw, Warp.StartRotation.Roll,
		Warp.EndLocation.X, Warp.EndLocation.Y, Warp.EndLocation.Z, Warp.EndAngle,
		Warp.EndRotation.Pitch, Warp.EndRotation.Yaw, Warp.EndRotation.Roll,
		Sword->WarpCrouchDepth);
	GEngine->AddOnScreenDebugMessage(9160, 10.0f, FColor::Cyan, Line);
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);

	const FVector ArmsLocation = Sword->FirstPersonWarpArmsOffset.GetLocation();
	const FRotator ArmsRotation = Sword->FirstPersonWarpArmsOffset.Rotator();
	const FString ArmsLine = FString::Printf(TEXT("[Sword] ワープ斬りの腕: FPSwordWarpArms %.1f %.1f %.1f / FPSwordWarpArmsRot %.1f %.1f %.1f"),
		ArmsLocation.X, ArmsLocation.Y, ArmsLocation.Z, ArmsRotation.Pitch, ArmsRotation.Yaw, ArmsRotation.Roll);
	GEngine->AddOnScreenDebugMessage(9161, 10.0f, FColor::Cyan, ArmsLine);
	UE_LOG(LogTemp, Display, TEXT("%s"), *ArmsLine);
}

// ===== 剣の大きさ・厚みの調整用のコマンド =====

void AFPSCharacterBase::FPSwordSize(float LengthScale, float ThicknessScale, float WidthScale, float FirstPersonScale)
{
	if (WidthScale <= 0.0f)
	{
		WidthScale = 1.0f;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	int32 SwordCount = 0;
	float HeldLength = 0.0f;
	float ShownFirstPersonScale = 0.0f;
	for (TActorIterator<AFPSCharacterBase> It(World); It; ++It)
	{
		AFPSCharacterBase* Character = *It;
		if (ASwordWeapon* Sword = Character->GetHeldSword())
		{
			Sword->ApplySwordSize(LengthScale, ThicknessScale, WidthScale);
			if (FirstPersonScale > 0.0f)
			{
				Sword->FirstPersonScale = FMath::Max(0.1f, FirstPersonScale);
			}
			Character->UpdateWeaponAttachment();
			HeldLength = Sword->HeldLength;
			ShownFirstPersonScale = Sword->FirstPersonScale;
			++SwordCount;
		}
	}

	int32 PickupCount = 0;
	for (TActorIterator<ASwordPickup> It(World); It; ++It)
	{
		It->FitStuckSword(FMath::Max(0.1f, ThicknessScale), FMath::Max(0.1f, WidthScale));
		++PickupCount;
	}

	const FString Line = FString::Printf(TEXT("[Sword] 大きさ: FPSwordSize %.2f %.2f %.2f %.2f (相手から見た大きさ・厚み・幅・自分の画面の大きさ。相手から見た長さ 約 %.0fcm。持っている剣 %d 本・刺さった剣 %d 本を変えた)"),
		FMath::Max(0.1f, LengthScale), FMath::Max(0.1f, ThicknessScale), FMath::Max(0.1f, WidthScale), ShownFirstPersonScale,
		HeldLength * FMath::Max(0.1f, LengthScale), SwordCount, PickupCount);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9170, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

// ===== 斬撃のエフェクトの調整用のコマンド =====

FSwordSlashEffectDebug& AFPSCharacterBase::StartSlashFXDebug() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	return ASwordSlashProjectile::StartEffectDebug(Sword ? Sword->SlashProjectileClass : nullptr);
}

void AFPSCharacterBase::ShowSlashFXDebug() const
{
	const FSwordSlashEffectDebug& Debug = ASwordSlashProjectile::GetEffectDebug();
	FString Names;
	for (const FName& Name : Debug.FrozenEmitterNames)
	{
		if (!Names.IsEmpty())
		{
			Names += TEXT(",");
		}
		Names += Name.ToString();
	}
	if (Names.IsEmpty())
	{
		Names = TEXT("all");
	}
	const FString Line = FString::Printf(
		TEXT("[Slash] FPSwordSlashFXRot %.1f %.1f %.1f / FPSwordSlashFXOffset %.1f %.1f %.1f / FPSwordSlashFXTime %.3f / FPSwordSlashFXFreeze %s (次の斬撃から。BP にはまだ入っていない)"),
		Debug.Rotation.Pitch, Debug.Rotation.Yaw, Debug.Rotation.Roll, Debug.Offset.X, Debug.Offset.Y, Debug.Offset.Z, Debug.FreezeTime, *Names);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9190, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::FPSwordSlashFXRot(float Pitch, float Yaw, float Roll)
{
	StartSlashFXDebug().Rotation = FRotator(Pitch, Yaw, Roll);
	ShowSlashFXDebug();
}

void AFPSCharacterBase::FPSwordSlashFXOffset(float X, float Y, float Z)
{
	StartSlashFXDebug().Offset = FVector(X, Y, Z);
	ShowSlashFXDebug();
}

void AFPSCharacterBase::FPSwordSlashFXTime(float Seconds)
{
	StartSlashFXDebug().FreezeTime = FMath::Max(0.0f, Seconds);
	ShowSlashFXDebug();
}

void AFPSCharacterBase::FPSwordSlashFXFreeze(const FString& EmitterNames)
{
	FSwordSlashEffectDebug& Debug = StartSlashFXDebug();
	Debug.FrozenEmitterNames.Reset();
	if (!EmitterNames.Equals(TEXT("all"), ESearchCase::IgnoreCase))
	{
		TArray<FString> Parts;
		EmitterNames.ParseIntoArray(Parts, TEXT(","), true);
		for (const FString& Part : Parts)
		{
			Debug.FrozenEmitterNames.Add(FName(*Part.TrimStartAndEnd()));
		}
	}
	ShowSlashFXDebug();
}

void AFPSCharacterBase::FPSwordSlashFXReset()
{
	ASwordSlashProjectile::GetEffectDebug().bActive = false;
	const FString Line = TEXT("[Slash] 調整用の数字をやめた(次の斬撃から BP_SwordSlash の数字)");
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9190, 10.0f, FColor::Cyan, Line);
	}
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::ShowCurrentSwordCleave() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!GEngine || !Sword)
	{
		return;
	}
	const FSwordCleaveArc* ArcPointer = GetSwordArcForTuning();
	if (!ArcPointer)
	{
		const FString Error = FString::Printf(TEXT("[Sword] FPSwordArcEdit %d の弧はありません(0 = F の横振り・1 = ① の弧・2 = ③ の弧)"), SwordArcEditTarget);
		GEngine->AddOnScreenDebugMessage(9150, 10.0f, FColor::Red, Error);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Error);
		return;
	}
	const FSwordCleaveArc& Arc = *ArcPointer;
	const TCHAR* ArcName = SwordArcEditTarget == 0 ? TEXT("横振り(F)") : (SwordArcEditTarget == 1 ? TEXT("左クリック ① の弧(② は逆)") : TEXT("左クリック ③ の弧(④ は逆)"));
	const FString Line = FString::Printf(TEXT("[Sword] %s: FPSwordArcEdit %d / FPSwordCleaveCenter %.1f %.1f %.1f / FPSwordCleaveYaw %.1f %.1f / FPSwordCleaveReach %.1f %.1f %.1f / FPSwordCleaveBlade %.1f %.1f %.1f / FPSwordCleaveTilt %.1f"),
		ArcName, SwordArcEditTarget,
		Arc.Center.X, Arc.Center.Y, Arc.Center.Z, Arc.StartYaw, Arc.EndYaw,
		Arc.StartReach, Arc.FullReach, Arc.FullReachYaw,
		Arc.BladeRotation.Pitch, Arc.BladeRotation.Yaw, Arc.BladeRotation.Roll, Arc.PlaneTilt);
	GEngine->AddOnScreenDebugMessage(9150, 10.0f, FColor::Cyan, Line);
	UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
}

void AFPSCharacterBase::ShowCurrentSwordGuard() const
{
	const ASwordWeapon* Sword = GetHeldSword();
	if (!GEngine || !Sword)
	{
		return;
	}
	const FVector GuardLocation = Sword->FirstPersonGuardLocation;
	const FVector LeftLocation = Sword->FirstPersonGuardLeftHandGrip.GetLocation();
	const FRotator LeftRotation = Sword->FirstPersonGuardLeftHandGrip.Rotator();

	TArray<FString> Lines;
	const FRotator GuardRotation = Sword->FirstPersonGuardRotation;
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordGuard %.1f %.1f %.1f / FPSwordGuardAngle %.1f / FPSwordGuardRot %.1f %.1f %.1f"),
		GuardLocation.X, GuardLocation.Y, GuardLocation.Z, Sword->FirstPersonGuardAngle,
		GuardRotation.Pitch, GuardRotation.Yaw, GuardRotation.Roll));
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordGuardLeftHand %.1f %.1f %.1f / FPSwordGuardLeftHandRot %.1f %.1f %.1f"),
		LeftLocation.X, LeftLocation.Y, LeftLocation.Z, LeftRotation.Pitch, LeftRotation.Yaw, LeftRotation.Roll));
	const FVector ArmsLocation = Sword->FirstPersonGuardArmsOffset.GetLocation();
	const FRotator ArmsRotation = Sword->FirstPersonGuardArmsOffset.Rotator();
	Lines.Add(FString::Printf(TEXT("[Sword] FPSwordGuardArms %.1f %.1f %.1f / FPSwordGuardArmsRot %.1f %.1f %.1f"),
		ArmsLocation.X, ArmsLocation.Y, ArmsLocation.Z, ArmsRotation.Pitch, ArmsRotation.Yaw, ArmsRotation.Roll));

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		GEngine->AddOnScreenDebugMessage(9140 + Index, 10.0f, FColor::Cyan, Lines[Index]);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Lines[Index]);
	}
}

void AFPSCharacterBase::UpdateWeaponAttachment()
{
	// この PC で「自分が操作しているプレイヤー」か?
	// (IsLocallyControlled = この PC で操作している、PlayerController = 人間のプレイヤー)
	const bool bIsMyPlayer = IsLocallyControlled() && Cast<APlayerController>(GetController()) != nullptr;

	// 一人称用のマネキンのくっつき先とアニメを選びなおす(武器がなくなったときももどすので、下の「武器がなければ終わり」より前)
	UpdateFirstPersonMeshForGun(bIsMyPlayer);

	if (!CurrentWeapon)
	{
		return;
	}

	// 決闘のアニメで、剣を地面に突き立てているあいだは、手にもどさない(アニメが終わったら、もう一度この関数が呼ばれる)
	if (const ASwordWeapon* PlantedSword = Cast<ASwordWeapon>(CurrentWeapon); PlantedSword && PlantedSword->IsDuelPlanted())
	{
		return;
	}

	const bool bHasFirstPersonSetting = !WeaponAttachComponentName.IsNone();

	// 自分の画面で、剣を両手でにぎる構えを使うか
	const bool bUseSwordPose = bHasFirstPersonSetting && ShouldUseFirstPersonSwordPose(bIsMyPlayer);

	// 剣に「カメラにくっつけた構えを使っているか」を教える(使っているあいだは、剣が自分で場所を動かして 4 つの振り方をする)
	if (ASwordWeapon* HeldSword = Cast<ASwordWeapon>(CurrentWeapon))
	{
		HeldSword->SetFirstPersonStanceActive(bUseSwordPose);
	}

	// 体にくっつけるときは、マネキン(Mesh)の手にくっつける。
	// Belica を使っているときも、マネキンは見えないだけで同じ動きをしているので、
	// マネキンのときに合わせた位置・向き(オフセット)がそのまま使える。
	// Belica は背の高さをマネキンにそろえてあるので、手の位置もほぼ同じになる。
	USceneComponent* AttachParent = GetMesh();
	FName SocketName = NAME_None;
	FTransform Offset = FTransform::Identity;

	if (!bHasFirstPersonSetting)
	{
		// ボットなど:いつも体(Mesh)のソケットにくっつける
		SocketName = WeaponAttachSocketName;
		Offset = WeaponAttachOffset;
	}
	else if (bIsMyPlayer && !FirstPersonHandSocketName.IsNone() && IsHoldingGun() && FindFirstPersonMannequin())
	{
		// 自分の画面で銃を持つとき:一人称用のマネキンの右手にくっつける。
		// 腕のアニメ(ABP_FP_Rifle)で手が動くと、銃もいっしょに動く(歩くときのゆれ・撃つときの反動など)
		// 剣はカメラにくっつける(剣の動きは C++ で作っているため)
		AttachParent = FirstPersonMannequin;
		SocketName = FirstPersonHandSocketName;
		Offset = GetCurrentFirstPersonHandOffset();
	}
	else if (bUseSwordPose)
	{
		// 自分の画面で剣を構えるとき:剣はカメラにくっつけて、剣の「構えのずれ」を使う。
		// 両手は、アニメーション BP の IK が剣の柄に引っぱる(剣の動きは C++ の Tick)
		AttachParent = FindWeaponAttachComponent();
		SocketName = NAME_None;
		Offset = GetHeldSword()->FirstPersonStanceOffset;

		FirstPersonMannequin->AddTickPrerequisiteActor(CurrentWeapon);
	}
	else if (bIsMyPlayer)
	{
		// 自分の画面:一人称のカメラなどにくっつける
		if (USceneComponent* Component = FindWeaponAttachComponent())
		{
			AttachParent = Component;
		}
		SocketName = WeaponAttachSocketName;
		Offset = WeaponAttachOffset;
	}
	else
	{
		// 相手の画面:体(Mesh)の手のソケットにくっつける
		SocketName = ThirdPersonWeaponSocketName;
		Offset = ThirdPersonWeaponOffset;
	}

	// 相手から見た武器を、見えないマネキンの手ではなく、見た目の体(みみ)のソケットにくっつける。
	// みみの体はマネキンと形がちがうので、マネキンの手にくっつけると、剣をにぎっていないように見える
	// 手順:くっつけ先がマネキン(= 相手の画面・ボット。自分の画面はカメラなので入らない)で、
	//       見た目の体を使っていて、体に武器のソケット(剣なら SwordSocket)があるなら、くっつけ先を体のソケットに変える
	// 剣は F・ガードなど一部のアニメの間だけ、別のソケット(SwordSocket_Cleave など)を使う。
	//   体にそのソケットがなければ、いつものソケット(BodySocketName)にもどす
	FName BodySocket = CurrentWeapon->GetCurrentBodySocketName();
	if (IsUsingBodyMesh() && !BodyMesh->DoesSocketExist(BodySocket))
	{
		BodySocket = CurrentWeapon->BodySocketName;
	}

	if (AttachParent == GetMesh() && IsUsingBodyMesh() && BodyMesh->DoesSocketExist(BodySocket))
	// ※ && は左から順に調べて、false が出たらそこで止まる。IsUsingBodyMesh が BodyMesh があるかも確かめるので、空の BodyMesh に -> を使わずにすむ
	{
		AttachParent = BodyMesh;
		SocketName = BodySocket;
		Offset = FTransform::Identity;
	}

	// 体(三人称)にくっつけるときは、武器ごとの「三人称の大きさ」をかける。
	// 一人称(自分の画面)でカメラにくっつけた銃は、大きくすると画面が見づらいので、かけない。
	// 一人称の手に持たせるときは、手の大きさに合わせて、かける(かけないと手に対して銃が小さく見えた)
	const bool bAttachToBody = !bHasFirstPersonSetting || !bIsMyPlayer;

	// 一人称の手(一人称用のマネキン)にくっつけるときも、大きさをかけたい
	// → 下の if の条件に「または、くっつける先(AttachParent)が一人称用のマネキン(FirstPersonMannequin)」を足す
	if (bAttachToBody || AttachParent == FirstPersonMannequin)
	{
		Offset.SetScale3D(Offset.GetScale3D() * CurrentWeapon->ThirdPersonScale);
	}

	// 見た目の体のソケットにくっつけたときは、体の倍率で割りもどす。
	// みみの体は背の高さをマネキンにそろえるために 1.164 倍にしてあるので、そのままだと剣も 1.164 倍になってしまう
	// (見本の剣 SM_SwordSocketPreview も、同じ倍率で割った大きさで作ってある)
	if (BodyMesh && AttachParent == BodyMesh.Get())
	{
		Offset.SetScale3D(Offset.GetScale3D() / BodyMesh->GetRelativeScale3D());
	}

	// くっつけてから、ずれ(位置・回転・大きさ)を反映する
	CurrentWeapon->AttachToComponent(AttachParent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	CurrentWeapon->SetActorRelativeTransform(Offset);

	// 一人称の手に持っているときは、銃も腕と同じ「一人称用の描き方」にする。
	// 腕は一人称用の FOV(70)で描かれるので、銃がふつうの FOV(90)のままだと、画面の大きさと場所が腕とずれて、手からはなれて見える
	// 剣の構えのときも、腕と同じ「一人称用の描き方」にする(手と柄がずれて見えないように)
	const bool bGunInFirstPersonHand = (FirstPersonMannequin && AttachParent == FirstPersonMannequin) || bUseSwordPose;
	const EFirstPersonPrimitiveType WantedType = bGunInFirstPersonHand ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None;
	TInlineComponentArray<UPrimitiveComponent*> WeaponParts;
	CurrentWeapon->GetComponents(WeaponParts);
	for (UPrimitiveComponent* Part : WeaponParts)
	{
		if (Part && Part->FirstPersonPrimitiveType != WantedType)
		{
			Part->SetFirstPersonPrimitiveType(WantedType);
		}
	}
}

void AFPSCharacterBase::StartFire()
{
	// クライアントなら、サーバーに「撃ちたい」を送るだけ(実際に撃つかはサーバーが決める)
	if (!HasAuthority())
	{
		ServerStartFire();
		return;
	}

	if (!CurrentWeapon || IsDead())
	{
		return;
	}

	// ラウンド制のときは、「ラウンド中」以外は撃てない(カウントダウン中など)
	if (const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>())
	{
		if (!RoundState->CanFire())
		{
			return;
		}
	}

	// どう撃つか(チャージ・連射など)は武器ごとに違う。
	// StartFire は virtual 関数なので、持っている武器の種類に合った StartFire が呼ばれる
	CurrentWeapon->StartFire();
}

void AFPSCharacterBase::ServerStartFire_Implementation()
{
	// サーバーで受け取ったので、サーバーとして StartFire を実行する
	StartFire();
}

void AFPSCharacterBase::StopFire()
{
	// クライアントなら、サーバーに「引き金をはなした」を送るだけ
	if (!HasAuthority())
	{
		ServerStopFire();
		return;
	}

	if (CurrentWeapon)
	{
		CurrentWeapon->StopFire();
	}
}

void AFPSCharacterBase::ServerStopFire_Implementation()
{
	StopFire();
}

void AFPSCharacterBase::Reload()
{
	// クライアントなら、サーバーに「リロードしたい」を送るだけ
	if (!HasAuthority())
	{
		ServerReload();
		return;
	}

	if (CurrentWeapon && !IsDead())
	{
		CurrentWeapon->StartReload();
	}
}

void AFPSCharacterBase::ServerReload_Implementation()
{
	Reload();
}

// ======================================================================
// 拾い武器
// ======================================================================

void AFPSCharacterBase::Interact()
{
	// クライアントなら、サーバーに「拾いたい」を送るだけ(拾えるかはサーバーが決める)
	if (!HasAuthority())
	{
		ServerInteract();
		return;
	}

	// 倒れている・動けない時間(カウントダウン中など)は拾えない
	if (IsDead() || IsMovementLocked())
	{
		return;
	}

	// サーバーでも、いちばん近い拾い武器を探し直して、近いかを確かめてから持たせる
	// (クライアントから「この拾い武器を」と送らせないのは、ずるができないようにするため)
	if (AWeaponPickup* Pickup = FindNearbyPickup())
	{
		Pickup->GiveTo(this);
	}
}

void AFPSCharacterBase::ServerInteract_Implementation()
{
	Interact();
}

// ======================================================================
// 剣
// ======================================================================

void AFPSCharacterBase::SwordCleave()
{
	if (!HasAuthority())
	{
		ServerSwordCleave();
		return;
	}
	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(CurrentWeapon))
	{
		if (!IsDead())
		{
			Sword->PerformCleave();
		}
	}
}

void AFPSCharacterBase::ServerSwordCleave_Implementation()
{
	SwordCleave();
}

void AFPSCharacterBase::SwordWarp()
{
	if (!HasAuthority())
	{
		ServerSwordWarp();
		return;
	}
	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(CurrentWeapon))
	{
		if (!IsDead() && !IsMovementLocked())
		{
			Sword->PerformWarp();
		}
	}
}

void AFPSCharacterBase::ServerSwordWarp_Implementation()
{
	SwordWarp();
}

void AFPSCharacterBase::SwordDuel()
{
	if (!HasAuthority())
	{
		ServerSwordDuel();
		return;
	}
	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(CurrentWeapon))
	{
		if (!IsDead() && !IsMovementLocked())
		{
			Sword->PerformDuel();
		}
	}
}

void AFPSCharacterBase::ServerSwordDuel_Implementation()
{
	SwordDuel();
}

void AFPSCharacterBase::SetInDuel(bool bNewInDuel)
{
	bInDuel = bNewInDuel;
	if (bNewInDuel)
	{
		CancelTruckTeleport();
	}
}

void AFPSCharacterBase::MakeInvulnerable(float Seconds)
{
	if (const UWorld* World = GetWorld())
	{
		InvulnerableUntil = World->GetTimeSeconds() + Seconds;
	}
}

bool AFPSCharacterBase::IsInvulnerable() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < InvulnerableUntil;
}

// ======================================================================
// 決闘のアニメ
// G → GameMode の BeginDuelIntro が 2 人に役目を入れる → 全員の PC で OnRep_DuelIntroRole → 見た目を出す
// → Duel Intro Time 秒後に、GameMode が役目を「なし」にもどす → 見た目をもどす → 決闘の舞台へ
// ======================================================================

void AFPSCharacterBase::SetDuelIntroRole(EDuelIntroRole NewRole)
{
	DuelIntroRole = NewRole;
	if (NewRole != EDuelIntroRole::None)
	{
		CancelFire();
		CancelTruckTeleport();
	}
	if (NewRole == EDuelIntroRole::Puller)
	{
		GetCharacterMovement()->StopMovementImmediately();
	}
	OnRep_DuelIntroRole();
}

void AFPSCharacterBase::OnRep_DuelIntroRole()
{
	if (DuelIntroRole == AppliedDuelIntroRole)
	{
		return;
	}
	if (AppliedDuelIntroRole != EDuelIntroRole::None)
	{
		StopDuelIntroVisuals();
	}
	AppliedDuelIntroRole = DuelIntroRole;
	if (DuelIntroRole != EDuelIntroRole::None && GetNetMode() != NM_DedicatedServer)
	{
		StartDuelIntroVisuals();
	}
}

void AFPSCharacterBase::StartDuelIntroVisuals()
{
	DuelIntroVisualStartTime = GetWorld()->GetTimeSeconds();

	if (AppliedDuelIntroRole == EDuelIntroRole::Puller)
	{
		SpawnDuelRing();
		if (ASwordWeapon* Sword = GetHeldSword())
		{
			Sword->StartDuelPlant();
		}
		StartDuelCamera();
	}
}

void AFPSCharacterBase::StopDuelIntroVisuals()
{
	if (DuelRingDisk && DuelRingShrinkStartTime < 0.0f)
	{
		DuelRingShrinkStartTime = GetWorld()->GetTimeSeconds();
	}

	if (AppliedDuelIntroRole == EDuelIntroRole::Puller)
	{
		if (ASwordWeapon* Sword = GetHeldSword())
		{
			Sword->StopDuelPlant();
		}
		UpdateWeaponAttachment();
		StopDuelCamera();
	}
}

void AFPSCharacterBase::UpdateDuelIntroVisuals()
{
	UpdateDuelRingShrink();

	if (AppliedDuelIntroRole == EDuelIntroRole::None)
	{
		return;
	}
	const float Elapsed = GetWorld()->GetTimeSeconds() - DuelIntroVisualStartTime;

	if (DuelRingDisk && DuelRingShrinkStartTime < 0.0f)
	{
		const float RingAlpha = FMath::Clamp(Elapsed / DuelRingExpandTime, 0.0f, 1.0f);
		LayoutDuelRing(GetDuelRingTargetRadius() * FMath::InterpEaseOut(0.0f, 1.0f, RingAlpha, 2.0f));
	}

	if (DuelCamera)
	{
		PlaceDuelCamera(FMath::Clamp(Elapsed / DuelCameraMoveTime, 0.0f, 1.0f));
	}
}

void AFPSCharacterBase::SpawnDuelRing()
{
	DestroyDuelRing();
	if (!DuelRingMesh)
	{
		return;
	}

	DuelRingCenter = GetFeetLocation() + FVector(0.0f, 0.0f, 1.0f);

	DuelRingDisk = NewObject<UStaticMeshComponent>(this);
	DuelRingDisk->SetStaticMesh(DuelRingMesh);
	DuelRingDisk->SetMobility(EComponentMobility::Movable);
	DuelRingDisk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DuelRingDisk->SetGenerateOverlapEvents(false);
	DuelRingDisk->SetCastShadow(false);

	if (DuelRingMaterial)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(DuelRingMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), DuelRingColor);
		Material->SetScalarParameterValue(TEXT("Brightness"), DuelRingBrightness);
		DuelRingDisk->SetMaterial(0, Material);
	}

	DuelRingDisk->RegisterComponent();
	DuelRingShrinkStartTime = -1.0f;
	LayoutDuelRing(0.0f);
}

void AFPSCharacterBase::LayoutDuelRing(float Radius)
{
	if (!DuelRingDisk)
	{
		return;
	}
	DuelRingRadius = Radius;

	// 円柱は直径 100cm・高さ 100cm なので、直径(半径 × 2)÷ 100 が横の倍率、厚み ÷ 100 が高さの倍率
	const float WidthScale = FMath::Max(Radius * 2.0f / 100.0f, 0.001f);
	const FVector Scale(WidthScale, WidthScale, DuelRingHeight / 100.0f);
	const FVector Location = DuelRingCenter + FVector(0.0f, 0.0f, DuelRingHeight * 0.5f);
	DuelRingDisk->SetWorldTransform(FTransform(FRotator::ZeroRotator, Location, Scale));
}

float AFPSCharacterBase::GetDuelRingTargetRadius() const
{
	float BestDistance = -1.0f;
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->GetDuelIntroRole() != EDuelIntroRole::Target)
		{
			continue;
		}
		const float Distance = FVector::Dist2D(DuelRingCenter, It->GetActorLocation());
		if (BestDistance < 0.0f || Distance < BestDistance)
		{
			BestDistance = Distance;
		}
	}
	// (役目はサーバーから届くので、届くのが少しおくれた PC では、最初の数フレームは見つからないことがある → そのあいだは DuelRingMaxRadius)
	return BestDistance < 0.0f ? DuelRingMaxRadius : BestDistance + DuelRingExtraRadius;
}

void AFPSCharacterBase::UpdateDuelRingShrink()
{
	if (!DuelRingDisk || DuelRingShrinkStartTime < 0.0f)
	{
		return;
	}
	const float ShrinkAlpha = (GetWorld()->GetTimeSeconds() - DuelRingShrinkStartTime) / DuelRingShrinkTime;
	if (ShrinkAlpha >= 1.0f)
	{
		DestroyDuelRing();
		return;
	}
	const float StartRadius = DuelRingRadius;
	LayoutDuelRing(StartRadius * (1.0f - FMath::InterpEaseIn(0.0f, 1.0f, ShrinkAlpha, 2.0f)));
	DuelRingRadius = StartRadius;
}

void AFPSCharacterBase::DestroyDuelRing()
{
	if (DuelRingDisk)
	{
		DuelRingDisk->DestroyComponent();
		DuelRingDisk = nullptr;
	}
	DuelRingShrinkStartTime = -1.0f;
}

void AFPSCharacterBase::StartDuelCamera()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController() || DuelCamera)
	{
		return;
	}

	DuelCameraPivot = GetActorLocation();
	DuelCameraFacing = FRotator(0.0f, GetControlRotation().Yaw, 0.0f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	DuelCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(DuelCameraFacing, DuelCameraPivot), SpawnParams);
	if (!DuelCamera)
	{
		return;
	}
	if (UCameraComponent* CameraComponent = DuelCamera->GetCameraComponent())
	{
		CameraComponent->SetConstraintAspectRatio(false);
		if (const AFPSPlayerController* FPSController = Cast<AFPSPlayerController>(PC))
		{
			CameraComponent->SetFieldOfView(FPSController->GetFieldOfView());
		}
	}
	PlaceDuelCamera(0.0f);

	PC->SetViewTargetWithBlend(DuelCamera, DuelCameraBlendTime, VTBlend_EaseInOut, 2.0f);
	//         画面に映しているのが自分のキャラではなくなるので、自分の体(ふだんは自分にだけ見えない)が見えて、一人称の腕(自分にだけ見える)は消える
}

void AFPSCharacterBase::StopDuelCamera()
{
	if (!DuelCamera)
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		const APlayerCameraManager* CameraManager = PC->PlayerCameraManager;
		const bool bShowingDuelCamera = PC->GetViewTarget() == DuelCamera.Get()
			|| (CameraManager && CameraManager->PendingViewTarget.Target.Get() == DuelCamera.Get());
		if (bShowingDuelCamera)
		{
			PC->SetViewTarget(this);
		}
	}
	DuelCamera->Destroy();
	DuelCamera = nullptr;
}

void AFPSCharacterBase::PlaceDuelCamera(float Alpha)
{
	if (!DuelCamera)
	{
		return;
	}
	const FVector Offset = FMath::Lerp(DuelCameraStartOffset, DuelCameraEndOffset, FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f));
	const FVector Wanted = DuelCameraPivot + DuelCameraFacing.RotateVector(Offset);
	const FVector LookAt = DuelCameraPivot + DuelCameraFacing.RotateVector(DuelCameraLookAtOffset);

	// 体からカメラまでのあいだに壁があれば、壁の手前に置く(壁の中にめりこまないように。観戦のカメラと同じ考え方)
	FVector Location = Wanted;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DuelIntroCamera), false, this);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, DuelCameraPivot, Wanted, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(12.0f), QueryParams))
	{
		Location = Hit.Location;
	}
	DuelCamera->SetActorLocationAndRotation(Location, (LookAt - Location).Rotation());
}

float AFPSCharacterBase::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(CurrentWeapon))
	{
		if (DamageCauser && DamageCauser != this)
		{
			const float GuardMultiplier = Sword->GetGuardMultiplierFor(DamageCauser->GetActorLocation());
			DamageAmount *= GuardMultiplier;

			// ガードの倍率(GuardMultiplier)が 1 より小さければ(= ガードで防いだ)、
			// 剣(Sword)の MulticastGuardBlocked を呼んで、全員の PC に火花と金属の音を出してもらう
			if (GuardMultiplier<1.0f) {
				Sword->MulticastGuardBlocked(DamageCauser->GetActorLocation());
			}
		}
	}

	// ----- ヘッドショット -----
	FName HitBoneName = NAME_None;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointDamageEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		HitBoneName = PointDamageEvent.HitInfo.BoneName;
	}
	bLastDamageWasHeadshot = IsHeadBone(HitBoneName);

	//頭に当たっていたら、ダメージ(DamageAmount)に倍率(HeadshotDamageMultiplier = 1.1)をかける
	if (bLastDamageWasHeadshot) {
		DamageAmount *= HeadshotDamageMultiplier;
	}

	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool AFPSCharacterBase::IsHeadBone(FName BoneName) const
{
	// 
	//頭の骨のリストから、骨の名前を 1 つずつ取り出す
	for (const FName& HeadBone : HeadBoneNames) {
		if (BoneName == HeadBone) {
			return true;
		}
		
	}
	return false;
}

// ======================================================================
// トラックのテレポート
// ======================================================================
// 流れ:T キー → (クライアントなら)サーバーに知らせる(RPC)→ サーバーが「使えるか」を調べる →
//       ためはじめる(bTruckTeleportCharging が全員に届いて、全員の画面にエフェクト)→
//       Truck Teleport Charge Time 秒後に FinishTruckTeleport → 自分のチーム側のトラックの荷台へ飛ぶ

void AFPSCharacterBase::TruckTeleport()
{
	if (!HasAuthority())
	{
		ServerTruckTeleport();
		return;
	}
	if (!CanStartTruckTeleport())
	{
		return;
	}

	bTruckTeleportCharging = true;
	OnRep_TruckTeleportCharging();
	if (CurrentWeapon)
	{
		CurrentWeapon->StopFire();
	}
	GetWorldTimerManager().SetTimer(TruckTeleportTimerHandle, this, &AFPSCharacterBase::FinishTruckTeleport,
		FMath::Max(TruckTeleportChargeTime, 0.01f), false);
}

void AFPSCharacterBase::ServerTruckTeleport_Implementation()
{
	TruckTeleport();
}

int32 AFPSCharacterBase::GetTruckTeleportUsesLeft() const
{
	return FMath::Max(MaxTruckTeleportUses - TruckTeleportUsedCount, 0);
}

bool AFPSCharacterBase::CanStartTruckTeleport() const
{
	if (IsDead() || IsMovementLocked() || bInDuel || bTruckTeleportCharging)
	{
		return false;
	}
	if (!IsPlayerControlled())
	{
		return false;
	}
	if (GetTruckTeleportUsesLeft() <= 0)
	{
		return false;
	}
	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	if (RoundState && !RoundState->CanFire())
	{
		return false;
	}
	const AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>();
	return RoundGameMode && RoundGameMode->FindTruckTeleportSpot(TeamId) != nullptr;
}

void AFPSCharacterBase::FinishTruckTeleport()
{
	bTruckTeleportCharging = false;
	OnRep_TruckTeleportCharging();

	const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>();
	if (IsDead() || bInDuel || (RoundState && !RoundState->CanFire()))
	{
		return;
	}

	const AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>();
	ATruckTeleportSpot* Spot = RoundGameMode ? RoundGameMode->FindTruckTeleportSpot(TeamId) : nullptr;
	FVector Destination;
	if (!Spot || !FindFreeTruckTeleportLocation(Spot, Destination))
	{
		UE_LOG(LogTemp, Warning, TEXT("トラックのテレポート:飛ぶ先が見つからない・ふさがっているので、飛びませんでした(回数は減らしません)"));
		return;
	}

	const FVector From = GetActorLocation();
	const FRotator Facing(0.0f, Spot->GetActorRotation().Yaw, 0.0f);
	if (!TeleportTo(Destination, Facing))
	{
		return;
	}
	GetCharacterMovement()->StopMovementImmediately();
	if (AController* MyController = GetController())
	{
		MyController->SetControlRotation(Facing);
		if (APlayerController* PC = Cast<APlayerController>(MyController))
		{
			PC->ClientSetRotation(Facing);
		}
	}

	TruckTeleportUsedCount++;

	// TruckTeleportHealAmount(50)だけ HP を回復する。上限(200)をこえないようにする
	HealthComponent -> Heal(TruckTeleportHealAmount);
	MulticastTruckTeleported(From, Destination);
}

void AFPSCharacterBase::CancelTruckTeleport()
{
	if (!HasAuthority() || !bTruckTeleportCharging)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(TruckTeleportTimerHandle);
	bTruckTeleportCharging = false;
	OnRep_TruckTeleportCharging();
}

bool AFPSCharacterBase::FindFreeTruckTeleportLocation(const ATruckTeleportSpot* Spot, FVector& OutLocation) const
{
	const UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Spot || !Capsule)
	{
		return false;
	}

	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Center = Spot->GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight + 5.0f);
	const FRotator SpotYaw(0.0f, Spot->GetActorRotation().Yaw, 0.0f);
	const FVector Forward = SpotYaw.Vector();
	const FVector Right = FRotationMatrix(SpotYaw).GetUnitAxis(EAxis::Y);
	const float Step = Radius * 2.0f + 10.0f;

	// ためす順番(前 = 出口のほう、右 = +)。最初は目印そのまま、人がいたら 1 人ぶんずつずらす
	static const FVector2D Offsets[] = {
		FVector2D(0.0f, 0.0f), FVector2D(1.0f, 0.0f), FVector2D(2.0f, 0.0f), FVector2D(-1.0f, 0.0f),
		FVector2D(0.0f, 1.0f), FVector2D(0.0f, -1.0f), FVector2D(1.0f, 1.0f), FVector2D(1.0f, -1.0f),
		FVector2D(3.0f, 0.0f), FVector2D(4.0f, 0.0f) };

	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TruckTeleport), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);

	for (const FVector2D& Offset : Offsets)
	{
		const FVector Candidate = Center + Forward * (Offset.X * Step) + Right * (Offset.Y * Step);

		// 目印からためす場所まで線を引いて、かべに当たったら、トラックの外なので使わない
		if (!Offset.IsZero() && World->LineTraceTestByObjectType(Center, Candidate, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			continue;
		}
		if (!World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			OutLocation = Candidate;
			return true;
		}
	}
	return false;
}

void AFPSCharacterBase::OnRep_TruckTeleportCharging()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	StopTruckTeleportChargeVisuals();
	if (!bTruckTeleportCharging)
	{
		return;
	}
	if (TruckTeleportEffect)
	{
		TruckTeleportChargeFX = UNiagaraFunctionLibrary::SpawnSystemAttached(TruckTeleportEffect, GetCapsuleComponent(), NAME_None,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
		FPS_RMEffectUtils::ApplyScale(TruckTeleportChargeFX, TruckTeleportEffectScale);
	}
	TruckTeleportChargeSound = FPSSound::PlayAttached(TruckTeleportSound, GetCapsuleComponent());
}

void AFPSCharacterBase::StopTruckTeleportChargeVisuals()
{
	if (IsValid(TruckTeleportChargeFX))
	{
		TruckTeleportChargeFX->DestroyComponent();
	}
	TruckTeleportChargeFX = nullptr;
	if (IsValid(TruckTeleportChargeSound))
	{
		TruckTeleportChargeSound->FadeOut(0.15f, 0.0f);
	}
	TruckTeleportChargeSound = nullptr;
}

void AFPSCharacterBase::MulticastTruckTeleported_Implementation(FVector From, FVector To)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	StopTruckTeleportChargeVisuals();
	SpawnTruckTeleportBurst(From);
	SpawnTruckTeleportBurst(To);
	// 飛んだ先で音を鳴らす。飛んだ先の音(TruckTeleportArriveSound)が入っていればそれ、なければ今までの音
	if (TruckTeleportArriveSound.HasSound()) {
		FPSSound::PlayAtLocation(this, TruckTeleportArriveSound, To);
	}
	else {
		FPSSound::PlayAtLocation(this, TruckTeleportSound, To);
	}
}

void AFPSCharacterBase::SpawnTruckTeleportBurst(const FVector& Location)
{
	if (!TruckTeleportEffect)
	{
		return;
	}
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TruckTeleportEffect, Location);
	FPS_RMEffectUtils::ApplyScale(Effect, TruckTeleportEffectScale);
	FPS_RMEffectUtils::StopAfter(GetWorld(), Effect, TruckTeleportEffectDuration);
}

AWeaponPickup* AFPSCharacterBase::FindNearbyPickup() const
{
	if (IsDead() || !GetWorld())
	{
		return nullptr;
	}

	// 拾い武器はマップに 1〜2 個しかないので、全部調べても軽い
	AWeaponPickup* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
	{
		AWeaponPickup* Pickup = *It;
		if (!Pickup || !Pickup->CanBePickedUpBy(this))
		{
			continue;
		}
		const float Distance = FVector::Dist(GetActorLocation(), Pickup->GetActorLocation());
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Pickup;
		}
	}
	return Nearest;
}

void AFPSCharacterBase::DropCurrentWeaponPickup()
{
	if (!HasAuthority() || !CurrentWeapon || !CurrentWeapon->DropPickupClass || !GetWorld())
	{
		return;
	}

	// 落とす場所:足もとから下に見えない線を飛ばして、床の 80cm 上にする
	// (ジャンプ中に倒されても、空中に浮かばないように)。床がなければ足もと
	// 高さは拾い武器ごとの Drop Height Above Floor にした(剣は地面に突き刺さるので 0)
	const float DropHeight = CurrentWeapon->DropPickupClass->GetDefaultObject<AWeaponPickup>()->DropHeightAboveFloor;
	const FVector Feet = GetFeetLocation();
	FVector DropLocation = Feet + FVector(0.0f, 0.0f, DropHeight);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DropWeaponPickup), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.0f, 0.0f, 50.0f), Feet - FVector(0.0f, 0.0f, 3000.0f),
		ECC_Visibility, Params))
	{
		DropLocation = Hit.ImpactPoint + FVector(0.0f, 0.0f, DropHeight);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWeaponPickup* Dropped = GetWorld()->SpawnActor<AWeaponPickup>(CurrentWeapon->DropPickupClass, DropLocation,
		FRotator(0.0f, GetActorRotation().Yaw, 0.0f), SpawnParams);

	// 剣なら、決闘の残りの回数も拾い武器に覚えさせる(拾い直しても、回数がもとにもどらないように)
	const ASwordWeapon* DroppedSword = Cast<ASwordWeapon>(CurrentWeapon);
	ASwordPickup* SwordPickup = Cast<ASwordPickup>(Dropped);
	if (DroppedSword && SwordPickup)
	{
		SwordPickup->DuelUsesLeft = DroppedSword->DuelUsesLeft;
	}

	// 持っていた武器は消す(倒れた体といっしょに残ると、2 本あるように見えるので)
	CurrentWeapon->Destroy();
	CurrentWeapon = nullptr;
}

void AFPSCharacterBase::CancelFire()
{
	// 全部やめるのはサーバーだけ(武器のほうでも確認している)
	if (CurrentWeapon && HasAuthority())
	{
		CurrentWeapon->CancelAllActions();
	}
}

// ======================================================================
// 状態
// ======================================================================

bool AFPSCharacterBase::IsDead() const
{
	return HealthComponent && HealthComponent->IsDead();
}

bool AFPSCharacterBase::IsMovementLocked() const
{
	// 決闘のアニメの役目(DuelIntroRole)が「引きずりこむ人」(EDuelIntroRole::Puller)なら、true を返す(動けない)
	if (DuelIntroRole == EDuelIntroRole::Puller) { return true; }
	// ラウンド制のときだけ。準備画面(開始待ち)と、ラウンド開始前のカウントダウン中は動けない。
	// GameState は全員に送られているので、LAN 対戦の相手の PC でも同じ判断になる
	if (const AFPSRoundGameState* RoundState = GetWorld()->GetGameState<AFPSRoundGameState>())
	{
		return RoundState->Phase == ERoundPhase::WaitingToStart
			|| RoundState->Phase == ERoundPhase::PreRound
			|| RoundState->Phase == ERoundPhase::AirstrikeSelect;
	}
	return false;
}

void AFPSCharacterBase::AddMovementInput(FVector WorldDirection, float ScaleValue, bool bForce)
{
	// 動けない時間は、移動の入力を捨てる(視点を動かすのは別の処理なので、見回すことはできる)
	if (IsMovementLocked())
	{
		return;
	}
	Super::AddMovementInput(WorldDirection, ScaleValue, bForce);
}

// ======================================================================
// スコープ
// ======================================================================

void AFPSCharacterBase::AimPressed()
{
	// 「切りかえ」の設定なら、押すたびに のぞく / やめる。「押しているあいだ」の設定なら、のぞく
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetController());
	const bool bToggle = PC && PC->IsToggleAim();
	SetAiming(bToggle ? !bIsAiming : true);
}

void AFPSCharacterBase::AimReleased()
{
	// 「押しているあいだ」の設定なら、はなしたらやめる
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetController());
	const bool bToggle = PC && PC->IsToggleAim();
	if (!bToggle)
	{
		SetAiming(false);
	}
}

void AFPSCharacterBase::SetAiming(bool bNewAiming)
{
	// スコープのない武器や、倒されているときは、のぞけない
	// (剣はスコープがないが、右クリックでガードするので、のぞく(IsAiming)のしくみを使う)
	const bool bCanAimOrGuard = CurrentWeapon && (CurrentWeapon->bHasScope || CurrentWeapon->IsA<ASwordWeapon>());
	if (bNewAiming && (!bCanAimOrGuard || IsDead()))
	{
		bNewAiming = false;
	}
	if (bNewAiming == bIsAiming)
	{
		return;
	}

	bIsAiming = bNewAiming;
	ApplyAimMoveSpeed();

	// クライアントなら、サーバーにも知らせる(サーバーはこれを見て、弾のブレを小さくする)
	if (!HasAuthority())
	{
		ServerSetAiming(bNewAiming);
	}
}

void AFPSCharacterBase::ServerSetAiming_Implementation(bool bNewAiming)
{
	// ここはサーバーで動く。サーバーでも「のぞけるか」を確かめる
	SetAiming(bNewAiming);
}

void AFPSCharacterBase::OnRep_IsAiming()
{
	ApplyAimMoveSpeed();
}

void AFPSCharacterBase::ApplyAimMoveSpeed()
{
	if (BaseMaxWalkSpeed <= 0.0f)
	{
		return;
	}
	// 歩く速さ = ふだんの速さ × キャラクターの速さ(プレイヤーもボットも 1.25 倍)× 武器の速さ(サブマシンガンなら少し速い)× のぞいているときの速さ
	float Multiplier = 1.0f;
	Multiplier *= MoveSpeedCharacter;
	if (CurrentWeapon)
	{
		Multiplier *= CurrentWeapon->MoveSpeedMultiplier;
		if (bIsAiming)
		{
			Multiplier *= CurrentWeapon->ScopeMoveSpeedMultiplier;
		}
	}
	GetCharacterMovement()->MaxWalkSpeed = BaseMaxWalkSpeed * Multiplier;
}

void AFPSCharacterBase::AddControllerYawInput(float Val)
{
	// 決闘のアニメの「引きずりこむ人」なら、マウスで横を向けないようにする(何もしないで終わる)
	if (DuelIntroRole == EDuelIntroRole::Puller) { return ; }

	// 自分の PC で操作しているプレイヤーなら、その人のマウス感度をかける(ボットはそのまま)
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetController());
	const float Scale = (PC && PC->IsLocalController()) ? PC->GetLookSensitivityScale() : 1.0f;
	Super::AddControllerYawInput(Val * Scale);
}

void AFPSCharacterBase::AddControllerPitchInput(float Val)
{
	// 上を向く・下を向くも、同じようにできないようにする
	if (DuelIntroRole == EDuelIntroRole::Puller) { return ; }

	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetController());
	const float Scale = (PC && PC->IsLocalController()) ? PC->GetLookSensitivityScale() : 1.0f;
	Super::AddControllerPitchInput(Val * Scale);
}

bool AFPSCharacterBase::CanJumpInternal_Implementation() const
{
	return !IsMovementLocked() && Super::CanJumpInternal_Implementation();
}

// ======================================================================
// 敵と味方の見分け(それぞれの PC で、その PC の「自分」から見て決める)
// ======================================================================

ETeamRelation AFPSCharacterBase::GetTeamRelationToLocalPlayer() const
{
	// この PC で操作している人(LAN 対戦のホストなら、ホスト自身)
	const APlayerController* LocalPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!LocalPC || !LocalPC->IsLocalController())
	{
		return ETeamRelation::Unknown;
	}

	// 自分が操作しているキャラクター
	if (LocalPC->GetPawn() == this)
	{
		return ETeamRelation::Self;
	}

	// 自分のチーム番号:PlayerState → 操作しているキャラクター の順に調べる
	int32 MyTeam = -1;
	if (const AFPSPlayerState* MyState = LocalPC->GetPlayerState<AFPSPlayerState>())
	{
		MyTeam = MyState->TeamId;
	}
	else if (const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(LocalPC->GetPawn()))
	{
		MyTeam = MyCharacter->TeamId;
	}
	if (MyTeam < 0)
	{
		return ETeamRelation::Unknown;
	}

	return (TeamId == MyTeam) ? ETeamRelation::Ally : ETeamRelation::Enemy;
}

FString AFPSCharacterBase::GetMarkerName() const
{
	// 人間のプレイヤーなら PlayerState の名前。ボット(PlayerState がない)なら、GameMode が付けた名前(BOT 1 など)
	if (const APlayerState* MyState = GetPlayerState())
	{
		if (!MyState->IsABot() && !MyState->GetPlayerName().IsEmpty())
		{
			return MyState->GetPlayerName();
		}
	}
	return BotDisplayName.IsEmpty() ? FString(TEXT("BOT")) : BotDisplayName;
}

void AFPSCharacterBase::UpdateTeamVisuals()
{
	const ETeamRelation Relation = GetTeamRelationToLocalPlayer();

	// --- 0. チームのスキン(チーム番号や GameState は少し遅れて届くことがあるので、何度も調べ直す)---
	UpdateBodySkin();

	// --- 1. 頭の上のマーク:生きている味方だけに出す ---
	if (TeamMarker)
	{
		const bool bShowMarker = (Relation == ETeamRelation::Ally) && !IsDead() && AllyMarkerWidgetClass;
		if (bShowMarker)
		{
			// はじめて出すときに、ウィジェットを作る
			if (TeamMarker->GetWidgetClass() != AllyMarkerWidgetClass)
			{
				TeamMarker->SetWidgetClass(AllyMarkerWidgetClass);
			}

			// 名前が変わっていたら入れ直す(PlayerState は少し遅れて届くことがあるため)
			if (UTeamMarkerWidget* Marker = Cast<UTeamMarkerWidget>(TeamMarker->GetUserWidgetObject()))
			{
				const FString MarkerName = GetMarkerName();
				if (MarkerName != CachedMarkerName)
				{
					Marker->SetMarkerText(FText::FromString(MarkerName));
					CachedMarkerName = MarkerName;
				}
			}
		}
		if (TeamMarker->IsVisible() != bShowMarker)
		{
			TeamMarker->SetVisibility(bShowMarker);
		}
	}

	// --- 2. 体の色:関係が変わったときだけ変える ---
	if (Relation != CachedTeamRelation)
	{
		CachedTeamRelation = Relation;
		ApplyTeamOverlay(Relation);
		OnTeamRelationChanged(Relation);
	}
}

void AFPSCharacterBase::ApplyTeamOverlay(ETeamRelation Relation)
{
	// 見えている体(Belica を使っていれば Belica)に色を重ねる
	USkeletalMeshComponent* Body = GetVisibleBody();
	if (!Body)
	{
		return;
	}

	// 自分 / わからない / マテリアルが設定されていない ときは、色を付けない
	const bool bColored = (Relation == ETeamRelation::Ally || Relation == ETeamRelation::Enemy);
	if (!bColored || !TeamOverlayMaterial)
	{
		Body->SetOverlayMaterial(nullptr);
		return;
	}

	// マテリアルのコピー(ダイナミックマテリアルインスタンス)を作ると、色を自由に変えられる
	if (!TeamOverlayMID)
	{
		TeamOverlayMID = UMaterialInstanceDynamic::Create(TeamOverlayMaterial, this);
	}
	TeamOverlayMID->SetVectorParameterValue(TeamColorParameterName,
		(Relation == ETeamRelation::Ally) ? AllyColor : EnemyColor);

	// オーバーレイマテリアル = 元の見た目の上に、もう 1 枚重ねて描くマテリアル
	Body->SetOverlayMaterial(TeamOverlayMID);
}

// ======================================================================
// ダメージを受けたとき(サーバーだけ)
// ======================================================================

void AFPSCharacterBase::HandleHealthChanged(UHealthComponent* ChangedHealth, float NewHealth, float Delta, AActor* DamageCauser)
{
	// HP が減ったとき(ダメージ)だけ。回復や、HP のリセットでは何もしない
	if (Delta >= 0.0f || !DamageCauser || DamageCauser == this)
	{
		return;
	}

	// 0. いつ・どこから撃たれたかを覚えておく(ボットが「撃たれたら気づく」のに使う)
	LastDamagedTime = GetWorld()->GetTimeSeconds();
	LastDamageSourceLocation = DamageCauser->GetActorLocation();

	// 0.5 戦績:だれが何ダメージ与えたかを GameMode に知らせる(与えたダメージの合計・アシストの判定)
	if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
	{
		RoundGameMode->RecordDamage(this, DamageCauser, -Delta);
	}

	// 1. 撃たれた人(プレイヤーなら)に「どこから撃たれたか」を知らせる → 画面に赤い矢印
	if (AFPSPlayerController* VictimPC = Cast<AFPSPlayerController>(GetController()))
	{
		VictimPC->ClientNotifyDamaged(DamageCauser->GetActorLocation());
	}

	// 2. 撃った人(プレイヤーなら)に「当たった」を知らせる → 照準のまわりに ×(倒したら赤い ×)
	if (const APawn* AttackerPawn = Cast<APawn>(DamageCauser))
	{
		if (AFPSPlayerController* AttackerPC = Cast<AFPSPlayerController>(AttackerPawn->GetController()))
		{
			AttackerPC->ClientNotifyHit(NewHealth <= 0.0f, bLastDamageWasHeadshot);
		}
	}
	else if (const AAirstrikeBomb* Bomb = Cast<AAirstrikeBomb>(DamageCauser))
	{
		if (AFPSPlayerController* CallerPC = Cast<AFPSPlayerController>(Bomb->CallerController.Get()))
		{
			CallerPC->ClientNotifyHit(NewHealth <= 0.0f, false);
		}
	}
}

// ======================================================================
// 倒されたとき(全員の PC で呼ばれる)
// ======================================================================

void AFPSCharacterBase::HandleDeath(AActor* DeadActor, AActor* Killer)
{
	if (bDeathHandled)
	{
		return;
	}
	bDeathHandled = true;

	// スコープはやめる(全員の PC で)
	bIsAiming = false;

	// 1. 撃とうとしていたら、やめる(サーバー)
	CancelFire();
	CancelTruckTeleport();

	// 1.5 拾い武器(レールガンなど)を持っていたら、その場に落とす(サーバー)
	DropCurrentWeaponPickup();

	// 2. 動けなくする
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	// 3. 操作できなくする
	if (AController* MyController = GetController())
	{
		if (APlayerController* PC = Cast<APlayerController>(MyController))
		{
			// プレイヤー:その人の PC で、入力を受け付けないようにする(カメラはそのまま)
			if (PC->IsLocalController())
			{
				DisableInput(PC);
			}
		}
		else if (HasAuthority())
		{
			// ボット:AI を切り離して止める(AI はサーバーにしかない)
			DetachFromControllerPendingDestroy();
		}
	}

	// 4. もう弾が当たらないように、カプセルの当たり判定を消す
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 5. 体をぐったりさせる(ラグドール)。それぞれの PC で物理を動かす
	if (bRagdollOnDeath && GetMesh())
	{
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetSimulatePhysics(true);
	}
	if (GetMesh())
	{
		GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
	}

	// 5.5 F のぶった切りで倒されたなら、真っ二つにする
	//     斬った向きが、倒れたあとに届いたときは、OnRep_CleaveSliceDirection のほうで真っ二つにする
	if (!CleaveSliceDirection.IsNearlyZero())
	{
		SliceInHalf();
	}

	// 6. 指定した秒数のあとに消える(消すのはサーバー。0 以下なら消えない)
	if (DestroyDelayAfterDeath > 0.0f && HasAuthority())
	{
		SetLifeSpan(DestroyDelayAfterDeath);
	}

	// 7. 頭の上のマークを、すぐに消す(倒れた味方にはマークを出さない)
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateTeamVisuals();
	}

	// 8. Blueprint に知らせる(「負け」「勝ち」の表示など)
	OnDied(Killer);

	// 9. ラウンド制の GameMode に知らせる(全滅したらラウンド終了)。
	//    GameMode はサーバーにしかないので、サーバーのときだけ
	if (HasAuthority())
	{
		if (AFPSRoundGameMode* RoundGameMode = GetWorld()->GetAuthGameMode<AFPSRoundGameMode>())
		{
			RoundGameMode->OnCharacterDied(this, Killer);
		}
	}
}

// ======================================================================
// 真っ二つ(F のぶった切りで倒されたとき)
// 流れ:
//   1. サーバー:剣の CleaveHitNow が、ダメージの前に SetCleaveSliceDirection で「斬った向き」を入れる
//   2. 全員の PC:倒れたとき(HandleDeath)に向きが入っていれば SliceInHalf
//      (向きが倒れたあとに届いたクライアントは、OnRep_CleaveSliceDirection で SliceInHalf)
//   3. SliceInHalf:見えないマネキンをもう 1 つ作って今の姿勢を写す → 上 / 下の物理を切る
//      → 見た目を上半身 / 下半身のモデルにする → 別々に飛ばす
// ======================================================================

void AFPSCharacterBase::SetCleaveSliceDirection(const FVector& Direction)
{
	if (!HasAuthority())
	{
		return;
	}
	CleaveSliceDirection = Direction.GetSafeNormal2D();
}

void AFPSCharacterBase::OnRep_CleaveSliceDirection()
{
	if (bDeathHandled && !CleaveSliceDirection.IsNearlyZero())
	{
		SliceInHalf();
	}
}

void AFPSCharacterBase::SliceInHalf()
{
	// --- 1. 真っ二つにできるかを調べる ---
	USkeletalMeshComponent* Mannequin = GetMesh();
	if (bSlicedInHalf || !bRagdollOnDeath || !Mannequin || !IsUsingBodyMesh() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 今の体のモデルが Team Body Skins の何番目かを調べて、同じ番号の上半身 / 下半身のモデルを使う
	const int32 SkinIndex = TeamBodySkins.Find(BodyMesh->GetSkeletalMeshAsset());
	if (SkinIndex == INDEX_NONE || !TeamBodyUpperSkins.IsValidIndex(SkinIndex) || !TeamBodyLowerSkins.IsValidIndex(SkinIndex))
	{
		return;
	}
	USkeletalMesh* UpperSkin = TeamBodyUpperSkins[SkinIndex];
	USkeletalMesh* LowerSkin = TeamBodyLowerSkins[SkinIndex];
	if (!UpperSkin || !LowerSkin)
	{
		return;
	}
	bSlicedInHalf = true;

	// --- 2. 下半身用の見えないマネキンを作る(今のマネキンと同じモデル・同じ物理の形・同じ場所)---
	USkeletalMeshComponent* LowerMannequin = NewObject<USkeletalMeshComponent>(this, TEXT("SliceLowerMannequin"));
	LowerMannequin->SetSkeletalMeshAsset(Mannequin->GetSkeletalMeshAsset());
	LowerMannequin->SetPhysicsAsset(Mannequin->GetPhysicsAsset());
	LowerMannequin->SetWorldTransform(Mannequin->GetComponentTransform());
	LowerMannequin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	LowerMannequin->SetVisibility(false, false);
	LowerMannequin->SetCastShadow(false);
	LowerMannequin->SetCollisionProfileName(TEXT("Ragdoll"));
	LowerMannequin->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
	LowerMannequin->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	LowerMannequin->RegisterComponent();
	SliceLowerMannequin = LowerMannequin;

	// --- 3. 今の姿勢を写して、ラグドールにする ---
	// 物理の体(骨ごとのカプセル)を、今のマネキンの骨の場所へ瞬間移動させてから、物理を動かす。
	// 2 つのマネキンは同じ場所・同じ骨なので、今のマネキンの「マネキンから見た骨の場所」をそのまま使える
	LowerMannequin->UpdateKinematicBonesToAnim(Mannequin->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics,
		true, EAllowKinematicDeferral::DisallowDeferral);
	LowerMannequin->SetSimulatePhysics(true);

	// --- 4. 物理を切る(上半身用は脚から先、下半身用は背骨から上)---
	CutPhysicsBelowBones(Mannequin, UpperHalfCutBones);
	CutPhysicsBelowBones(LowerMannequin, LowerHalfCutBones);

	// --- 5. 見た目:上半身 = Body Mesh を付けかえる・下半身 = 新しく作る ---
	BodyMesh->SetSkeletalMeshAsset(UpperSkin);

	USkeletalMeshComponent* LowerBody = NewObject<USkeletalMeshComponent>(this, TEXT("SliceLowerBodyMesh"));
	LowerBody->SetupAttachment(LowerMannequin);
	LowerBody->SetRelativeTransform(BodyMesh->GetRelativeTransform());
	LowerBody->SetSkeletalMeshAsset(LowerSkin);
	LowerBody->SetAnimInstanceClass(BodyMesh->GetAnimClass());
	LowerBody->SetDisablePostProcessBlueprint(BodyMesh->GetDisablePostProcessBlueprint());
	LowerBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LowerBody->SetGenerateOverlapEvents(false);
	LowerBody->SetFirstPersonPrimitiveType(BodyMesh->FirstPersonPrimitiveType);
	LowerBody->SetOwnerNoSee(BodyMesh->bOwnerNoSee);
	LowerBody->SetOnlyOwnerSee(BodyMesh->bOnlyOwnerSee);
	LowerBody->SetCastShadow(BodyMesh->CastShadow);
	LowerBody->SetOverlayMaterial(BodyMesh->GetOverlayMaterial());
	LowerBody->RegisterComponent();
	SliceLowerBodyMesh = LowerBody;

	// --- 5.5 切り口の光る円盤---
	const FTransform DiscTransform = GetSliceDiscTransform();

	// 円盤を 2 枚作る(SpawnSliceDisc を 2 回呼ぶ)
	//   1 枚目:上半身用のマネキン Mannequin の、骨 UpperDiscAttachBone にくっつける
	//   2 枚目:下半身用のマネキン LowerMannequin の、骨 LowerDiscAttachBone にくっつける
	//   円盤の場所は、2 枚とも DiscTransform
	SpawnSliceDisc(Mannequin, UpperDiscAttachBone, DiscTransform);
	SpawnSliceDisc(LowerMannequin, LowerDiscAttachBone, DiscTransform);

	// --- 6. 上と下を、別々に飛ばす ---
	Mannequin->SetAllPhysicsLinearVelocity(GetSliceLaunchVelocity(true), true);
	LowerMannequin->SetAllPhysicsLinearVelocity(GetSliceLaunchVelocity(false), true);
	SpinUpperHalf();
}

FTransform AFPSCharacterBase::GetSliceDiscTransform() const
{
	const USkeletalMeshComponent* Mannequin = GetMesh();
	if (!Mannequin)
	{
		return FTransform::Identity;
	}

	const FVector BoneLocation = Mannequin->GetSocketLocation(SliceDiscBone);
	const FVector UpBoneLocation = Mannequin->GetSocketLocation(SliceDiscUpBone);

	// 背骨の向き = 下の骨 → 上の骨 の向き(長さ 1)。円盤はこの向きに「直角」に置く
	FVector SpineUp = (UpBoneLocation - BoneLocation).GetSafeNormal();
	if (SpineUp.IsNearlyZero())
	{
		SpineUp = FVector::UpVector;
	}

	const FVector Center = BoneLocation + SpineUp * SliceDiscOffset;

	// 円柱の高さの向き(Z)を背骨の向きに、左右の向き(Y)をキャラの右に合わせる
	const FRotator Rotation = FRotationMatrix::MakeFromZY(SpineUp, GetActorRightVector()).Rotator();

	const FVector Scale = SliceDiscSize / 100.0f;

	return FTransform(Rotation, Center, Scale);
}

UStaticMeshComponent* AFPSCharacterBase::SpawnSliceDisc(USkeletalMeshComponent* AttachTo, FName AttachBone, const FTransform& DiscTransform)
{
	if (!AttachTo || !SliceDiscMesh || !GetMesh())
	{
		return nullptr;
	}

	// くっつける骨から見た、円盤の場所を計算する。
	// 下半身用のマネキンは、物理の体を動かしただけで、骨の場所はまだ新しくなっていない。
	// なので、同じ姿勢の今のマネキン(GetMesh)の、同じ名前の骨で計算する
	const FTransform BoneTransform = GetMesh()->GetSocketTransform(AttachBone, RTS_World);
	const FTransform RelativeTransform = DiscTransform.GetRelativeTransform(BoneTransform);

	UStaticMeshComponent* Disc = NewObject<UStaticMeshComponent>(this);
	Disc->SetupAttachment(AttachTo, AttachBone);
	Disc->SetRelativeTransform(RelativeTransform);
	Disc->SetStaticMesh(SliceDiscMesh);
	Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Disc->SetGenerateOverlapEvents(false);
	Disc->SetCastShadow(false);
	Disc->SetOwnerNoSee(BodyMesh->bOwnerNoSee);
	Disc->SetOnlyOwnerSee(BodyMesh->bOnlyOwnerSee);
	Disc->RegisterComponent();

	if (SliceDiscMaterial)
	{
		if (UMaterialInstanceDynamic* Material = Disc->CreateAndSetMaterialInstanceDynamicFromMaterial(0, SliceDiscMaterial))
		{
			// Material に、色(パラメーターの名前 "Color")= SliceGlowColor と、明るさ("Brightness")= SliceGlowBrightness を入れる
			Material->SetVectorParameterValue(TEXT("Color"), SliceGlowColor);
			Material->SetScalarParameterValue(TEXT("Brightness"), SliceGlowBrightness);
		}
	}

	SliceDiscs.Add(Disc);
	return Disc;
}

void AFPSCharacterBase::SpinUpperHalf()
{
	USkeletalMeshComponent* Mannequin = GetMesh();
	if (!Mannequin || FMath::IsNearlyZero(UpperHalfSpinSpeed))
	{
		return;
	}

	// 回す軸:「上」と「背中の向き」の両方に直角な向き(外積)。
	// この軸で回すと、頭が背中のほうへ倒れる → 落ちたときに顔が上を向く
	// (斬った向きではなく背中の向きを使うので、後ろから斬られても、上を向いて落ちる)
	const FVector BackDirection = -GetActorForwardVector().GetSafeNormal2D();
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, BackDirection).GetSafeNormal();
	const FVector AngularVelocity = Axis * FMath::DegreesToRadians(UpperHalfSpinSpeed);

	const FVector Center = Mannequin->GetSocketLocation(UpperHalfSpinCenterBone);

	// 上半身を「1 つのかたまり」として回すには、体ごとに
	//   ① 回る速さを足す ② まん中からはなれている分だけ、ぐるっと動く速度(回る速さ × まん中からの場所)を足す
	// (① だけだと、体ごとにその場でくるくる回るだけで、上半身全体は回らない)
	for (FBodyInstance* Body : Mannequin->Bodies)
	{
		// (「物理で動いているか」は調べない。調べる関数が別のモジュール PhysicsCore にあって、リンクのエラーになったため。
		//   このマネキンはラグドールになった直後なので、残っている体は全部、物理で動いている)
		if (!Body || !Body->IsValidBodyInstance())
		{
			continue;
		}
		const FVector Offset = Body->GetUnrealWorldTransform().GetLocation() - Center;
		Body->SetLinearVelocity(FVector::CrossProduct(AngularVelocity, Offset), true);
		Body->SetAngularVelocityInRadians(AngularVelocity, true);
	}
}

void AFPSCharacterBase::CutPhysicsBelowBones(USkeletalMeshComponent* Mannequin, const TArray<FName>& BoneNames)
{
	if (!Mannequin)
	{
		return;
	}

	// BoneNames の骨の名前を 1 本ずつ取り出して、その骨がマネキンにあれば、骨から先の物理を切る
	//   切る書き方:Mannequin->HideBoneByName(骨の名前, EPhysBodyOp::PBO_Term);
	//   (PBO_Term = その骨から先の物理の体をなくす。マネキンは見えないので、かくれても見た目は変わらない)
	for (const FName& BoneName : BoneNames)
	{
		if (Mannequin->GetBoneIndex(BoneName) != INDEX_NONE)
		{
			Mannequin->HideBoneByName(BoneName, EPhysBodyOp::PBO_Term);
		}
	}
}

FVector AFPSCharacterBase::GetSliceLaunchVelocity(bool bUpperHalf) const
{
	// 上半身(bUpperHalf が true)なら:斬った向き × 上半身の速さ + 上向き × 上へ飛ばす速さ
	// 下半身なら:斬った向き × 下半身の速さ
	if (bUpperHalf) {
		return CleaveSliceDirection* UpperHalfLaunchSpeed + FVector::UpVector * UpperHalfLaunchUpSpeed;
	}
	return CleaveSliceDirection * LowerHalfLaunchSpeed;
}
