// SwordWeapon.cpp

#include "SwordWeapon.h"
#include "SwordSlashProjectile.h"
#include "SwordPickup.h"
#include "FPSCharacterBase.h"
#include "BotCharacter.h"
#include "FPSRoundGameMode.h"
#include "FPSPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Engine/BlockingVolume.h"
#include "EngineUtils.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "FPS_RMEffectUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"

namespace
{
	/**
	 * 剣のモデル(Sketchfab「Sci fi greatsword」by KagurAru、CC BY 4.0)。
	 * L_Map1 に突き刺してある飾りの大剣(Blackthorn)は、そのまま使う(武器の剣だけを変えた)
	 * 元のモデルは刃がななめ(長い向きが X から約 16 度・刃の面が約 26 度回っている)だったので、
	 * Tools/Python/make_aligned_sword.py で「X = 長さ・Y = 厚み・Z = 幅」にまっすぐ回したコピーを使う
	 */
	const TCHAR* SwordMeshPath = TEXT("/Game/FPS_RM/Weapons/SM_SciFiGreatsword_Aligned.SM_SciFiGreatsword_Aligned");
}

ASwordWeapon::ASwordWeapon()
{
	PrimaryActorTick.bCanEverTick = true;

	WeaponName = FText::FromString(TEXT("剣"));
	WeaponDescription = FText::FromString(TEXT("左クリックで斬撃、右クリックでガード、F でぶった切り、Q でワープ"));
	MagazineSize = 0;
	bHasScope = false;
	ScopeMoveSpeedMultiplier = 0.6f;

	SlashProjectileClass = ASwordSlashProjectile::StaticClass();
	DropPickupClass = ASwordPickup::StaticClass();

	// 画面のゆれの最初の数字(速さ Frequency はどれも 15 のまま。BP_Sword の Sword → Screen Shake で変えられる)
	SlashScreenShake.Strength = 1.0f;       SlashScreenShake.Duration = 0.3f;
	CleaveScreenShake.Strength = 2.0f;      CleaveScreenShake.Duration = 0.5f;
	WarpStrikeScreenShake.Strength = 1.5f;  WarpStrikeScreenShake.Duration = 0.4f;
	GuardBlockScreenShake.Strength = 1.5f;  GuardBlockScreenShake.Duration = 0.4f;
	DuelPlantScreenShake.Strength = 1.5f;   DuelPlantScreenShake.Duration = 0.4f;

	BodySocketName = TEXT("SwordSocket");

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SwordMesh(SwordMeshPath);
	if (SwordMesh.Succeeded())
	{
		WeaponMesh->SetStaticMesh(SwordMesh.Object);
	}
	WeaponMesh->SetCastShadow(false);

	// 4 つの振り方の最初の数字(PIE で FPSwordSwing などで合わせて、Python で BP_Sword に入れる)
	// 構え(FPSwordStance 45 17 -15)の剣は、刃先が「真上から右へ 27 度」くらいを向いている。角度はそこから画面の上で回す
	FSwordSwingShape Shape;
	Shape.StartLocation = FVector(40.0f, 28.0f, 2.0f);
	Shape.StartAngle = 25.0f;
	Shape.EndLocation = FVector(48.0f, -12.0f, -22.0f);
	Shape.EndAngle = -150.0f;
	FirstPersonSwings.Add(Shape);

	Shape.StartLocation = FVector(48.0f, -12.0f, -22.0f);
	Shape.StartAngle = -150.0f;
	Shape.EndLocation = FVector(40.0f, 28.0f, 2.0f);
	Shape.EndAngle = 25.0f;
	FirstPersonSwings.Add(Shape);

	Shape.StartLocation = FVector(40.0f, -15.0f, 5.0f);
	Shape.StartAngle = -75.0f;
	Shape.EndLocation = FVector(48.0f, 25.0f, -22.0f);
	Shape.EndAngle = 100.0f;
	FirstPersonSwings.Add(Shape);

	Shape.StartLocation = FVector(48.0f, 25.0f, -22.0f);
	Shape.StartAngle = 100.0f;
	Shape.EndLocation = FVector(40.0f, -15.0f, 5.0f);
	Shape.EndAngle = -75.0f;
	FirstPersonSwings.Add(Shape);

	// 左クリックのななめの弧 2 本の最初の数字(PIE で FPSwordArcEdit と FPSwordCleave〜 で合わせて、Python で BP_Sword に入れる)
	// ② と ④ は、この 2 本の逆向き(MakeReversedArc で作る)
	FSwordCleaveArc SwingArc;
	SwingArc.Center = FVector(0.0f, 0.0f, -20.0f);
	SwingArc.StartYaw = 100.0f;
	SwingArc.EndYaw = -80.0f;
	SwingArc.StartReach = 25.0f;
	SwingArc.FullReach = 55.0f;
	SwingArc.FullReachYaw = 50.0f;
	SwingArc.BladeRotation = FRotator(17.0f, 10.0f, 90.0f);
	SwingArc.PlaneTilt = 40.0f;
	FirstPersonSwingArcs.Add(SwingArc);

	SwingArc.StartYaw = -100.0f;
	SwingArc.EndYaw = 80.0f;
	SwingArc.FullReachYaw = -50.0f;
	SwingArc.BladeRotation = FRotator(17.0f, -10.0f, -90.0f);
	SwingArc.PlaneTilt = -40.0f;
	FirstPersonSwingArcs.Add(SwingArc);

	// F の横振りの最初の数字は、SwordWeapon.h の FSwordCleaveArc の中に書いてある(ぐるっと回す形に変えた)

	// Q のワープ斬りの最初の数字(PIE で FPSwordWarp などで合わせて、Python で BP_Sword に入れる)
	// 構えの剣は刃先が「真上から右へ 27 度」くらいなので、角度 -25 で刃先がほぼ真上(振り上げた形)になる
	
	FirstPersonWarpStrike.StartLocation = FVector(40.0f, 9.0f, 20.0f);
	FirstPersonWarpStrike.StartAngle = -39.0f;
	FirstPersonWarpStrike.EndLocation = FVector(50.0f, 5.0f, -32.0f);
	FirstPersonWarpStrike.EndAngle = 120.0f;

	// ガードで防いだときの火花(レールガンの着弾にも使っている素材の NS_Hit_01。BP_Sword の Sword → Guard で変えられる)
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> GuardSparkAsset(TEXT("/Game/FreeStylizedLaserBeamVFX/VFX/Hit/NS_Hit_01.NS_Hit_01"));
	if (GuardSparkAsset.Succeeded())
	{
		GuardSparkEffect = GuardSparkAsset.Object;
	}
}

void ASwordWeapon::BeginPlay()
{
	Super::BeginPlay();

	// モデルの長い向きを、まっすぐ前(+X)に向けて、長さを HeldLength にする。にぎる所は手元から HeldGripRatio の割合の所
	// いちばん最後の数を、決め打ちの 0.12f から .h の HeldGripRatio にした
	FitSwordMesh(WeaponMesh, HeldLength, FVector::ForwardVector, bFlipSword, SwordRollDegrees, HeldGripRatio, BladeThicknessScale, BladeWidthScale);
	MeshBaseTransform = WeaponMesh->GetRelativeTransform();

	OnSwordAppeared();
}

void ASwordWeapon::ApplySwordSize(float NewThirdPersonScale, float NewThicknessScale, float NewWidthScale)
{
	ThirdPersonScale = FMath::Max(0.1f, NewThirdPersonScale);
	BladeThicknessScale = FMath::Max(0.1f, NewThicknessScale);
	BladeWidthScale = FMath::Max(0.1f, NewWidthScale);
	FitSwordMesh(WeaponMesh, HeldLength, FVector::ForwardVector, bFlipSword, SwordRollDegrees, HeldGripRatio, BladeThicknessScale, BladeWidthScale);
	MeshBaseTransform = WeaponMesh->GetRelativeTransform();
	// ※ 相手から見た大きさ(Third Person Scale)は、キャラクターが剣をくっつけ直すときにかかる(FPSwordSize が、このあとでくっつけ直す)
}

void ASwordWeapon::FitSwordMesh(UStaticMeshComponent* MeshComponent, float TargetLength, const FVector& TipDirection,
	bool bFlip, float RollDegrees, float GripRatio, float ThicknessScale, float WidthScale)
{
	UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}

	const FBox Box = Mesh->GetBoundingBox();
	const FVector Size = Box.GetSize();

	// いちばん長い向き(0 = X、1 = Y、2 = Z)を「剣の長さの向き」にする
	int32 Axis = 0;
	if (Size.Y > Size[Axis])
	{
		Axis = 1;
	}
	if (Size.Z > Size[Axis])
	{
		Axis = 2;
	}

	// 刃の厚みの向き:長い向き(Axis)ではない 2 つの向きのうち、短いほう。大剣は「長さ > 幅 > 厚み」なので、いちばん薄い向き = 厚み
	int32 ThinAxis = -1;
	// 長い向き(Axis)ではない 2 つの向きのうち、短いほうの番号(0 = X、1 = Y、2 = Z)を ThinAxis に入れる
	if (!Axis) {
		if (Size.Y > Size.Z) {
			ThinAxis = 2;
		}
		else {
			ThinAxis = 1;
		}
	}

	// 刃の幅の向き:長い向き(Axis)でも、厚みの向き(ThinAxis)でもない、のこりの向き
	int32 WideAxis = -1;
	// 長い向き(Axis)でも厚みの向き(ThinAxis)でもない、のこりの向きの番号(0 = X、1 = Y、2 = Z)を WideAxis に入れる
	for (int32 i = 0; WideAxis == -1; ++i) {
		if (i!=Axis && i!= ThinAxis) {
			WideAxis = i;
		}
	}

	FVector LocalTip = FVector::ZeroVector;
	LocalTip[Axis] = bFlip ? -1.0f : 1.0f;

	const float Scale = TargetLength / FMath::Max(static_cast<float>(Size[Axis]), 1.0f);

	const FQuat AlignRotation = FQuat::FindBetweenNormals(LocalTip, TipDirection.GetSafeNormal());
	const FQuat RollRotation(TipDirection.GetSafeNormal(), FMath::DegreesToRadians(RollDegrees));
	const FQuat Rotation = RollRotation * AlignRotation;

	// 手元のはしから GripRatio の所(にぎる所)を、部品の場所(0, 0, 0)にする
	FVector HandleEnd = Box.GetCenter();
	HandleEnd[Axis] = bFlip ? Box.Max[Axis] : Box.Min[Axis];
	const FVector GripPoint = HandleEnd + LocalTip * (Size[Axis] * GripRatio);

	FVector ScaleXYZ(Scale);
	if (ThinAxis >= 0 && ThinAxis <= 2 && ThinAxis != Axis)
	{
		ScaleXYZ[ThinAxis] *= ThicknessScale;
	}
	if (WideAxis >= 0 && WideAxis <= 2 && WideAxis != Axis && WideAxis != ThinAxis)
	{
		ScaleXYZ[WideAxis] *= WidthScale;
	}

	MeshComponent->SetRelativeScale3D(ScaleXYZ);
	MeshComponent->SetRelativeRotation(Rotation);
	MeshComponent->SetRelativeLocation(-Rotation.RotateVector(GripPoint * ScaleXYZ));
}

bool ASwordWeapon::IsGuardButtonHeld() const
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	return OwnerCharacter && !OwnerCharacter->IsDead() && (OwnerCharacter->IsAiming() || bDebugShowBodyGuard);
	//        (調整用の TPSwordGuardShow 1 のときも true。その画面の中だけ)
}

FVector ASwordWeapon::GetThirdPersonLeftHandLocation() const
{
	return FMath::Lerp(ThirdPersonLeftHandLocation, ThirdPersonGuardLeftHandLocation, GuardAlpha);
}

FQuat ASwordWeapon::GetThirdPersonLeftHandRotation() const
{
	return FQuat::Slerp(ThirdPersonLeftHandRotation.Quaternion(), ThirdPersonGuardLeftHandRotation.Quaternion(), GuardAlpha);
}

float ASwordWeapon::GetCurrentBodyAnimTime() const
{
	UAnimInstance* AnimInstance = LastBodyAnimInstance.Get();
	UAnimMontage* Montage = CurrentBodyMontage.Get();
	if (!bBodyAnimActive || !AnimInstance || !Montage || !AnimInstance->Montage_IsPlaying(Montage))
	{
		return -1.0f;
	}
	return AnimInstance->Montage_GetPosition(Montage);
}

float ASwordWeapon::GetThirdPersonLeftHandIKScale() const
{
	const float AnimTime = GetCurrentBodyAnimTime();
	const float StartTime = CurrentBodyAnimInfo.LeftHandIKStartTime;
	const float BlendTime = CurrentBodyAnimInfo.LeftHandIKBlendTime;

	if (StartTime <= 0.0f || AnimTime < 0.0f || AnimTime >= StartTime + BlendTime)
	{
		return 1.0f;
	}
	if (AnimTime < StartTime)
	{
		return 0.0f;
	}
	// ここまで来るのは「始める秒 ≦ 時計 < 始める + まぜる」の間だけ。このときまぜる秒は必ず 0 より大きいので、割っても大丈夫
	return (AnimTime - StartTime) / BlendTime;
}

bool ASwordWeapon::IsSwinging() const
{
	const UWorld* World = GetWorld();
	return World && CurrentPose != ESwordPose::Idle && World->GetTimeSeconds() - PoseStartTime < GetCurrentPoseDuration();
}

float ASwordWeapon::GetCurrentPoseDuration() const
{
	// 今の体勢(CurrentPose)が左クリックの振り(ESwordPose::Swing)なら、振る時間の合計を返す
	if (CurrentPose == ESwordPose::Swing)
	{
		return SwingWindUpTime + SwingTime;
	}

	// 今の体勢(CurrentPose)がぶった切り(ESwordPose::Cleave)なら、
	if (CurrentPose == ESwordPose::Cleave) {
		return CleaveWindUpTime + CleaveSwingTime;
	}

	// 今の体勢(CurrentPose)がワープ斬り(ESwordPose::WarpStrike)なら、ワープ斬りの振り方と時間を使う
	if (CurrentPose == ESwordPose::WarpStrike) {
		return WarpWindUpTime + WarpStrikeTime;
	}

	return PoseTime;
}

bool ASwordWeapon::IsGuarding() const
{
	// 「ガードのボタンを押している」かつ「振っている途中ではない」なら true にする(振っているあいだはダメージを食らう)
	return IsGuardButtonHeld()&&!IsSwinging();
}

void ASwordWeapon::StartFire()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !SlashProjectileClass || !IsOwnerAllowedToFire())
	{
		return;
	}
	// スイッチ(bCanUseSwordWhileGuarding)が OFF で、ガードのボタンを押していたら、何もしない
	if (!bCanUseSwordWhileGuarding && IsGuardButtonHeld())
	{
		return;
	}
	if (IsSwinging())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastSlashTime < FMath::Max(SlashCooldown, SwingWindUpTime + SwingTime))
	{
		return;
	}
	LastSlashTime = Now;
	LastFireTime = Now;

	// ===== 押した瞬間ではなく、刃が通った瞬間に斬撃を出す =====

	const int32 SwingCount = FMath::Max(1, FirstPersonSwings.Num());

	// 最後に振り終わった時刻(LastSwingEndTime)から、ComboResetTime 秒より長くたっていたら、
	if (Now - LastSwingEndTime > ComboResetTime)
	{
		NextSwingIndex = 0;
	}

	const int32 SwingIndex = NextSwingIndex;
	PendingSlashSwingIndex = SwingIndex;

	// 次の振り方の番号(NextSwingIndex)を 1 つ進める。振り方の数(SwingCount)まで来たら 0 にもどす(0→1→2→3→0)
	NextSwingIndex = NextSwingIndex + 1;
	if (NextSwingIndex >= SwingCount)
	{
		NextSwingIndex = 0;
	}

	LastSwingEndTime = Now + SwingWindUpTime + SwingTime;

	const float HitDelay = FMath::Max(0.001f, SwingWindUpTime + SwingTime * SwingHitRatio);
	GetWorldTimerManager().SetTimer(SlashHitTimer, this, &ASwordWeapon::SpawnSlashNow, HitDelay, false);

	MulticastPlaySwing(SwingIndex);
}

void ASwordWeapon::SpawnSlashNow()
{
	UWorld* World = GetWorld();
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());

	// 振りかぶっているあいだに、持ち主が倒された・剣を手放したかもしれない。
	// 持ち主がいない(!OwnerCharacter)、または、倒れている、または、今持っている武器(CurrentWeapon)がこの剣(this)ではない なら、何もしない(return)
	if (!OwnerCharacter || OwnerCharacter->IsDead() || OwnerCharacter->CurrentWeapon != this)
	{
		return;
	}

	if (!World || !SlashProjectileClass)
	{
		return;
	}

	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);
	FRotator SlashRotation = AimRotation;
	if (SlashRollBySwing.IsValidIndex(PendingSlashSwingIndex))
	{
		SlashRotation.Roll = SlashRollBySwing[PendingSlashSwingIndex];
	}
	const FTransform SpawnTransform(SlashRotation, AimLocation + AimRotation.Vector() * 60.0f);
	// (出てきたときの向きは、全員の PC に送られる。動きは送らないが、最初の場所と向きは届く)

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	ASwordSlashProjectile* Slash = World->SpawnActorDeferred<ASwordSlashProjectile>(SlashProjectileClass, SpawnTransform,
		GetOwner(), OwnerPawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Slash)
	{
		Slash->Damage = SlashDamage;
		Slash->Speed = SlashSpeed;
		Slash->MaxDistance = SlashRange;
		Slash->Radius = SlashRadius;
		Slash->FinishSpawning(SpawnTransform);
		PlayOwnerScreenShake(SlashScreenShake);
	}
	// 剣を振る見た目は、押したときに StartFire の MulticastPlaySwing で始めてある
}

void ASwordWeapon::StopFire()
{
	// 剣は、はなしても何もしない(連射しない)
}

void ASwordWeapon::CancelAllActions()
{
	Super::CancelAllActions();
	GetWorldTimerManager().ClearTimer(SlashHitTimer);
	GetWorldTimerManager().ClearTimer(CleaveHitTimer);
	GetWorldTimerManager().ClearTimer(WarpTeleportTimer);
	GetWorldTimerManager().ClearTimer(WarpStrikeHitTimer);

}

void ASwordWeapon::PerformCleave()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !IsOwnerAllowedToFire())
	{
		return;
	}
	// スイッチ(bCanUseSwordWhileGuarding)が OFF で、ガードのボタンを押していたら、何もしない
	if (!bCanUseSwordWhileGuarding && IsGuardButtonHeld())
	{
		return;
	}

	if (IsSwinging())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastCleaveTime < FMath::Max(CleaveCooldown, CleaveWindUpTime + CleaveSwingTime))
	{
		return;
	}
	LastCleaveTime = Now;
	LastFireTime = Now;
	MulticastPlayPose(ESwordPose::Cleave);

	// ===== 押した瞬間ではなく、刃が通った瞬間に当てる =====
	const float HitDelay = FMath::Max(0.001f, CleaveWindUpTime + CleaveSwingTime * CleaveHitRatio);

	// HitDelay 秒あとに、この剣の CleaveHitNow を 1 回だけ呼ぶ予約をする
	GetWorldTimerManager().SetTimer(CleaveHitTimer, this, &ASwordWeapon::CleaveHitNow, HitDelay, false);
}

void ASwordWeapon::CleaveHitNow()
{
	UWorld* World = GetWorld();
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!World || !OwnerCharacter || OwnerCharacter->IsDead() || OwnerCharacter->CurrentWeapon != this)
	{
		return;
	}
	PlayOwnerScreenShake(CleaveScreenShake);

	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);
	const FVector End = AimLocation + AimRotation.Vector() * CleaveRange;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordCleave), false, this);
	Params.AddIgnoredActor(GetOwner());
	if (!World->SweepSingleByChannel(Hit, AimLocation, End, FQuat::Identity, TraceChannel,
		FCollisionShape::MakeSphere(CleaveRadius), Params))
	{
		return;
	}
	AFPSCharacterBase* Victim = Cast<AFPSCharacterBase>(Hit.GetActor());
	if (!Victim || Victim->IsDead())
	{
		return;
	}
	APawn* OwnerPawn = Cast<APawn>(GetOwner());

	// 真っ二つ:ダメージの「前」に、斬った向きを入れておく。
	// 倒れると、ダメージの中ですぐに HandleDeath が呼ばれて、そこでこの向きを見て真っ二つにするため
	Victim->SetCleaveSliceDirection(AimRotation.Vector());

	// ダメージを与えた物 = 持ち主(ふつうの銃と同じ。キルログやキルの数え方がそのまま使える)
	UGameplayStatics::ApplyDamage(Victim, CleaveDamage, OwnerPawn ? OwnerPawn->GetController() : nullptr,
		OwnerPawn ? static_cast<AActor*>(OwnerPawn) : static_cast<AActor*>(this), UDamageType::StaticClass());

	if (!Victim->IsDead())
	{
		Victim->SetCleaveSliceDirection(FVector::ZeroVector);
	}
}

void ASwordWeapon::PerformWarp()
{
	UWorld* World = GetWorld();
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!HasAuthority() || !World || !OwnerCharacter || !IsOwnerAllowedToFire())
	{
		return;
	}
	// スイッチ(bCanUseSwordWhileGuarding)が OFF で、ガードのボタンを押していたら、何もしない
	if (!bCanUseSwordWhileGuarding && IsGuardButtonHeld())
	{
		return;
	}

	if (IsSwinging())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastWarpTime < WarpCooldown)
	{
		return;
	}

	// ワープ先を探す所は、照準の印でも使うので、FindWarpDestination に分けた
	FVector WarpNavLocation;
	if (!FindWarpDestination(WarpNavLocation))
	{
		return;
	}

	// ===== 押した瞬間にワープせず、振りかぶってからワープする =====
	// 行き先は「Q を押した瞬間」に決めて覚えておく
	const float HalfHeight = OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	PendingWarpDestination = WarpNavLocation + FVector(0.0f, 0.0f, HalfHeight + 2.0f);
	LastFireTime = Now;
	MulticastPlayPose(ESwordPose::WarpStrike);

	const float TeleportDelay = FMath::Max(0.001f, WarpWindUpTime);

	// TeleportDelay 秒あとに、この剣の WarpTeleportNow を 1 回だけ呼ぶ予約をする
	GetWorldTimerManager().SetTimer(WarpTeleportTimer, this, &ASwordWeapon::WarpTeleportNow, TeleportDelay, false);
}

void ASwordWeapon::WarpTeleportNow()
{
	UWorld* World = GetWorld();
	AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!World || !OwnerCharacter || OwnerCharacter->IsDead() || OwnerCharacter->CurrentWeapon != this)
	{
		return;
	}
	if (!IsOwnerAllowedToFire())
	{
		MulticastPlayPose(ESwordPose::Idle);
		return;
	}

	const FVector From = OwnerCharacter->GetActorLocation();
	if (!OwnerCharacter->TeleportTo(PendingWarpDestination, OwnerCharacter->GetActorRotation()))
	{
		MulticastPlayPose(ESwordPose::Idle);
		return;
	}
	MulticastWarpEffect(From, PendingWarpDestination, false);

	const float Now = World->GetTimeSeconds();
	const float HitDelay = FMath::Max(0.001f, WarpStrikeTime * WarpStrikeHitRatio);

	// ワープできたので、次の 2 つをする
	// 1. ワープした時刻(LastWarpTime)に、今の時刻(Now)を入れる(ここから待ち時間が始まる)
	// 2. HitDelay 秒あとに、この剣の WarpStrikeHitNow を 1 回だけ呼ぶ予約をする
	LastWarpTime = Now;
	GetWorldTimerManager().SetTimer(WarpStrikeHitTimer, this, &ASwordWeapon::WarpStrikeHitNow, HitDelay, false);
}

void ASwordWeapon::WarpStrikeHitNow()
{
	UWorld* World = GetWorld();
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!World || !OwnerCharacter || OwnerCharacter->IsDead() || OwnerCharacter->CurrentWeapon != this)
	{
		return;
	}
	PlayOwnerScreenShake(WarpStrikeScreenShake);

	// 前にいる相手だけ:照準の向きへ、球を WarpStrikeRange だけ動かして、最初に当たった物を調べる(CleaveHitNow と同じやり方)
	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);
	const FVector End = AimLocation + AimRotation.Vector() * WarpStrikeRange;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordWarpStrike), false, this);
	Params.AddIgnoredActor(GetOwner());
	if (!World->SweepSingleByChannel(Hit, AimLocation, End, FQuat::Identity, TraceChannel,
		FCollisionShape::MakeSphere(WarpStrikeRadius), Params))
	{
		return;
	}
	AFPSCharacterBase* Victim = Cast<AFPSCharacterBase>(Hit.GetActor());

	if (!Victim || Victim->IsDead()) {
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	// ダメージを与えた物 = 持ち主(ぶった切りと同じ。キルログやキルの数え方がそのまま使える)。倒れ方はふつうのラグドール
	UGameplayStatics::ApplyDamage(Victim, WarpStrikeDamage, OwnerPawn ? OwnerPawn->GetController() : nullptr,
		OwnerPawn ? static_cast<AActor*>(OwnerPawn) : static_cast<AActor*>(this), UDamageType::StaticClass());
}

int32 ASwordWeapon::AddWarpThroughIgnores(FCollisionQueryParams& Params) const
{
	const UWorld* World = GetWorld();
	if (!World) {
		return 0;
	}
	if (WarpThroughTag.IsNone()) {
		return 0;
	}
	int32 Count = 0;
	for (ABlockingVolume* Volume : TActorRange<ABlockingVolume>(World)) {
		if (!Volume) {
			continue;
		}
		if (!Volume->ActorHasTag(WarpThroughTag)) {
			continue;
		}
		Params.AddIgnoredActor(Volume);
		++Count;
	}
	return Count;
}

void ASwordWeapon::PlayOwnerScreenShake(const FFPSScreenShake& Shake) const
{
	if (!HasAuthority()) {
		return;
	}
	if (Shake.Strength <= 0 || Shake.Duration <= 0) {
		return;
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn) {
		return;
	}
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(OwnerPawn->GetController());
	if (!PC) {
		return;
	}
	PC->ClientPlayScreenShake(Shake);
}

bool ASwordWeapon::FindWarpDestination(FVector& OutNavLocation) const
{
	UWorld* World = GetWorld();
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!World || !OwnerCharacter)
	{
		return false;
	}

	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);
	const FVector End = AimLocation + AimRotation.Vector() * WarpRange;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordWarp), false, this);
	Params.AddIgnoredActor(OwnerCharacter);
	AddWarpThroughIgnores(Params);
	if (!World->LineTraceSingleByChannel(Hit, AimLocation, End, ECC_Visibility, Params))
	{
		return false;
	}

	if (!IsWarpSurfaceOK(Hit.ImpactNormal.Z, Hit.Distance))
	{
		return false;
	}

	// ボットの歩ける所(ナビメッシュ)の上か。ビルの屋上やマップの外は、ナビメッシュがないのでワープできない
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FNavLocation NavLocation;
	if (!NavSystem || !NavSystem->ProjectPointToNavigation(Hit.ImpactPoint, NavLocation, FVector(50.0f, 50.0f, 150.0f)))
	{
		return false;
	}

	// 今いる所から、歩いて行ける所か。透明な壁の外のナビメッシュは、壁で切れていて
	// つながっていないので、歩いて行けない → ワープできない
	if (bWarpRequiresWalkablePath)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World,
			OwnerCharacter->GetNavAgentLocation(), NavLocation.Location, OwnerCharacter);
		if (!Path || !Path->IsValid() || Path->IsPartial())
		{
			return false;
		}
	}

	OutNavLocation = NavLocation.Location;
	return true;
}

void ASwordWeapon::PerformDuel()
{
	UWorld* World = GetWorld();
	AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (!HasAuthority() || !World || !OwnerCharacter || !IsOwnerAllowedToFire())
	{
		return;
	}
	// スイッチ(bCanUseSwordWhileGuarding)が OFF で、ガードのボタンを押していたら、何もしない
	if (!bCanUseSwordWhileGuarding && IsGuardButtonHeld())
	{
		return;
	}

	if (IsSwinging()) {
		return;
	}

	if (DuelUsesLeft < 0)
	{
		DuelUsesLeft = MaxDuelUses;
	}
	if (DuelUsesLeft <= 0)
	{
		return;
	}
	AFPSRoundGameMode* RoundGameMode = World->GetAuthGameMode<AFPSRoundGameMode>();
	if (!RoundGameMode)
	{
		return;
	}

	FVector AimLocation;
	FRotator AimRotation;
	GetAimPoint(AimLocation, AimRotation);
	const FVector End = AimLocation + AimRotation.Vector() * DuelRange;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordDuel), false, this);
	Params.AddIgnoredActor(OwnerCharacter);
	if (!World->SweepSingleByChannel(Hit, AimLocation, End, FQuat::Identity, TraceChannel,
		FCollisionShape::MakeSphere(DuelAimRadius), Params))
	{
		return;
	}
	AFPSCharacterBase* Target = Cast<AFPSCharacterBase>(Hit.GetActor());
	if (!Target || Target->IsDead())
	{
		return;
	}

	const bool bSameTeam = Target->TeamId == OwnerCharacter->TeamId;
	if (!IsDuelTargetOK(Hit.Distance, bSameTeam))
	{
		return;
	}

	if (!RoundGameMode->BeginDuelIntro(OwnerCharacter, Target))
	
	{
		return;
	}
	DuelUsesLeft--;
	
}

// ========== 決闘のアニメ:剣を地面に突き立てる ==========

void ASwordWeapon::StartDuelPlant()
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	UWorld* World = GetWorld();
	if (!OwnerCharacter || !World || bDuelPlanted)
	{
		return;
	}

	PlayBodyAction(BodyDuelPlantAnim);
	PlayOwnerScreenShake(DuelPlantScreenShake);

	DuelPlantFrom = GetActorTransform();

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bFirstPersonStanceActive = false;
	CurrentPose = ESwordPose::Idle;
	GuardAlpha = 0.0f;
	WeaponMesh->SetRelativeTransform(MeshBaseTransform);
	CurrentGripTransform = FTransform::Identity;

	// 自分の画面の剣は「一人称用の描き方」になっているので、ふつうの描き方にもどす(地面に刺さった剣を、後ろのカメラから見るため)
	TInlineComponentArray<UPrimitiveComponent*> Parts;
	GetComponents(Parts);
	for (UPrimitiveComponent* Part : Parts)
	{
		if (Part)
		{
			Part->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
		}
	}

	UpdateDuelPlantTarget();

	bDuelPlanted = true;
	DuelPlantStartTime = World->GetTimeSeconds();
	bDuelPlantImpactPlayed = false;
}

void ASwordWeapon::UpdateDuelPlantTarget()
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	UWorld* World = GetWorld();
	if (!OwnerCharacter || !World)
	{
		return;
	}

	const FRotator Facing(0.0f, OwnerCharacter->GetActorRotation().Yaw, 0.0f);
	const float HalfHeight = OwnerCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = OwnerCharacter->GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);

	// 突き立てる所(上から見た場所):柄の場所で決めるか、もう 1 つの方法(体の前 DuelPlantForward)
	const FVector Front = bDuelPlantAtHand
		? OwnerCharacter->GetActorLocation() + Facing.RotateVector(FVector(DuelPlantGripOffset.X, DuelPlantGripOffset.Y, 0.0f))
		: OwnerCharacter->GetActorLocation() + Facing.Vector() * DuelPlantForward;

	// 突き立てる所の地面を探す:体のまん中の高さから、下へ線を引いて、最初に当たった所
	DuelPlantGround = Front - FVector(0.0f, 0.0f, HalfHeight);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordDuelPlant), false, this);
	Params.AddIgnoredActor(OwnerCharacter);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Front, Front - FVector(0.0f, 0.0f, HalfHeight + 150.0f), ECC_Visibility, Params))
	{
		DuelPlantGround = Hit.ImpactPoint;
	}

	// 刺さった形:剣先(+X)を真下に向けて、DuelPlantYaw だけ回す。大きさは相手から見た剣と同じ(Third Person Scale)
	const float Scale = ThirdPersonScale;
	const FRotator PlantRotation(-90.0f, Facing.Yaw + DuelPlantYaw, 0.0f);
	const float GripToTip = HeldLength * (1.0f - HeldGripRatio) * Scale;

	// にぎる所の場所:柄の場所で決めるなら「足元から DuelPlantGripOffset.Z の高さ」(深さは自動で決まる)、
	// もう 1 つの方法なら「地面から、剣先までの長さ - 刺さる深さ だけ上」
	const FVector GripLocation = bDuelPlantAtHand
		? FVector(Front.X, Front.Y, Feet.Z + DuelPlantGripOffset.Z)
		: DuelPlantGround + FVector(0.0f, 0.0f, GripToTip - DuelPlantDepth);
	DuelPlantTarget = FTransform(PlantRotation, GripLocation, FVector(Scale));
}

float ASwordWeapon::GetDuelPlantHandIKAlpha() const
{
	if (!bDuelPlanted || !bDuelPlantHandIK || bDebugDuelPlantHandIKOff) {
		return 0.0f;
	}
	const UWorld* World = GetWorld();
	if (!World) {
		return 0.0f;
	}
	const float Elapsed = World->GetTimeSeconds() - DuelPlantStartTime;
	return DuelPlantRaiseTime > 0.0f ? FMath::Clamp(Elapsed / DuelPlantRaiseTime, 0.0f, 1.0f) : 1.0f;
}

void ASwordWeapon::StopDuelPlant()
{
	bDuelPlanted = false;
	bDebugDuelPlantShow = false;
}

void ASwordWeapon::UpdateDuelPlant()
{
	const float Elapsed = GetWorld()->GetTimeSeconds() - DuelPlantStartTime;
	FTransform Raised = DuelPlantTarget;
	Raised.AddToTranslation(FVector(0.0f, 0.0f, DuelPlantRaiseHeight));

	FTransform Result = DuelPlantTarget;
	if (Elapsed < DuelPlantRaiseTime)
	{
		Result.Blend(DuelPlantFrom, Raised, FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / DuelPlantRaiseTime, 2.0f));
	}
	else if (Elapsed < DuelPlantRaiseTime + DuelPlantThrustTime)
	{
		Result.Blend(Raised, DuelPlantTarget, FMath::InterpEaseIn(0.0f, 1.0f, (Elapsed - DuelPlantRaiseTime) / DuelPlantThrustTime, 2.0f));
	}
	else if (!bDuelPlantImpactPlayed)
	{
		bDuelPlantImpactPlayed = true;
		if (GuardSparkEffect && DuelPlantSparkScale > 0.0f)
		{
			UNiagaraComponent* Spark = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, GuardSparkEffect,
				DuelPlantGround, FRotator(90.0f, 0.0f, 0.0f), FVector(1.0f), true, true, ENCPoolMethod::None, false);
			FPS_RMEffectUtils::ApplyScale(Spark, DuelPlantSparkScale);
			FPS_RMEffectUtils::StopAfter(GetWorld(), Spark, GuardSparkDuration);
		}
		FPSSound::PlayAtLocation(this, DuelPlantSound.HasSound() ? DuelPlantSound : GuardSparkSound, DuelPlantGround);
		OnSwordDuelPlantImpact(DuelPlantGround);
	}
	SetActorTransform(Result);
}

void ASwordWeapon::PlayDuelVanishEffect(const FVector& PullerLocation, const FVector& TargetLocation)
{
	MulticastWarpEffect(PullerLocation, TargetLocation, true);
}

bool ASwordWeapon::IsDuelTargetOK(float Distance, bool bSameTeam) const
{
	// 距離が DuelRange 以内で、味方でなければ true を返す
	if (Distance <= DuelRange && !bSameTeam) {
		return true;
	}
	else {
		return false;
	}
}

bool ASwordWeapon::IsAimingAtDuelTarget() const
{
	
	UWorld* World = GetWorld();

	AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());

	if (!World || !OwnerCharacter)
		
	{
		return false;
		
	}

	FVector AimLocation;
	FRotator AimRotation;

	GetAimPoint(AimLocation, AimRotation);

	const FVector End = AimLocation + AimRotation.Vector() * DuelRange;

	FHitResult Hit;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(SwordDuel), false, this);

	Params.AddIgnoredActor(OwnerCharacter);

	if (!World->SweepSingleByChannel(Hit, AimLocation, End, FQuat::Identity, TraceChannel,
		FCollisionShape::MakeSphere(DuelAimRadius), Params)) {
		return false;
	}

	AFPSCharacterBase* Target = Cast<AFPSCharacterBase>(Hit.GetActor());

	if (!Target || Target->IsDead())
		
	{
		return false;
		
	}

	const bool bSameTeam = Target->TeamId == OwnerCharacter->TeamId;

	if (IsDuelTargetOK(Hit.Distance, bSameTeam)) {

		return true;

	}

	else {
		return false;
	}
	
}

float ASwordWeapon::GetGuardMultiplierFor(const FVector& AttackFrom) const
{
	const AActor* OwnerActor = GetOwner();
	if (!IsGuarding() || !OwnerActor)
	{
		return 1.0f;
	}

	// 横から見た向き(高さは無視)で、正面と「攻撃してきた方向」が何度ずれているかを計算する
	const FVector ToAttack = (AttackFrom - OwnerActor->GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = OwnerActor->GetActorForwardVector().GetSafeNormal2D();
	if (ToAttack.IsNearlyZero() || Forward.IsNearlyZero())
	{
		return GetGuardDamageMultiplier(0.0f);
	}
	const float Cos = FVector::DotProduct(Forward, ToAttack);
	const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.0f, 1.0f)));
	return GetGuardDamageMultiplier(AngleDegrees);
}

float ASwordWeapon::GetGuardDamageMultiplier(float AttackAngleDegrees) const
{
	// 正面から GuardHalfAngle 度以内の攻撃だけ、ダメージに倍率をかける
	if (AttackAngleDegrees <= GuardHalfAngle) {
		return GuardDamageMultiplier;
	}
	else {
		return 1;
	}
		
}

bool ASwordWeapon::IsWarpSurfaceOK(float FloorNormalZ, float Distance) const
{
	// 届く距離の中で、床のように上を向いた面ならワープできる
	if (Distance <= WarpRange && FloorNormalZ >= WarpMinFloorNormalZ) {
		return true;
	}
	else {
		return false;
	}
	
}

void ASwordWeapon::MulticastPlayPose_Implementation(ESwordPose NewPose)
{
	SwingFromTransform = bFirstPersonStanceActive ? GetRootComponent()->GetRelativeTransform() : FirstPersonStanceOffset;
	CurrentPose = NewPose;
	PoseStartTime = GetWorld()->GetTimeSeconds();

	// 相手から見た体:体勢に合わせて、上半身のアニメを 1 回流す
	if (NewPose == ESwordPose::Cleave)
	{
		PlayBodyAction(BodyCleaveAnim, CleaveWindUpTime + CleaveSwingTime * CleaveHitRatio, 0.0f,
			&BodyCleaveWindUpAnim, CleaveWindUpTime);
		//        前半のアニメ(BodyCleaveWindUpAnim)が入っていれば、振りかぶりのあいだは前半を流す
		OnSwordCleaveStarted(CleaveWindUpTime + CleaveSwingTime * CleaveHitRatio);
	}
	else if (NewPose == ESwordPose::WarpStrike)
	{
		PlayBodyAction(BodyWarpStrikeAnim, WarpWindUpTime + WarpStrikeTime * WarpStrikeHitRatio, 0.0f,
			&BodyWarpWindUpAnim, WarpWindUpTime);
		OnSwordWarpStrikeStarted(WarpWindUpTime, WarpWindUpTime + WarpStrikeTime * WarpStrikeHitRatio);
	}
	else if (NewPose == ESwordPose::Idle)
	{
		PendingBodyAnim = nullptr;
		BodyActionEndTime = -1.0f;
	}
}

void ASwordWeapon::MulticastPlaySwing_Implementation(int32 SwingIndex)
{
	SwingFromTransform = bFirstPersonStanceActive ? GetRootComponent()->GetRelativeTransform() : FirstPersonStanceOffset;
	CurrentSwingIndex = SwingIndex;
	CurrentPose = ESwordPose::Swing;
	PoseStartTime = GetWorld()->GetTimeSeconds();

	if (BodySwingAnims.IsValidIndex(SwingIndex))
	{
		PlayBodyAction(BodySwingAnims[SwingIndex], SwingWindUpTime + SwingTime * SwingHitRatio,
			SwingWindUpTime + SwingTime + SwingHoldTime + SwingReturnTime);
	}

	OnSwordSwingStarted(SwingIndex, SwingWindUpTime + SwingTime * SwingHitRatio);
}

FTransform ASwordWeapon::MakeSwingTransform(const FVector& Location, float Angle, const FRotator& ExtraRotation) const
{
	const FQuat ScreenTurn(FVector::ForwardVector, FMath::DegreesToRadians(-Angle));
	FTransform Result(ScreenTurn * FirstPersonStanceOffset.GetRotation(), Location, FirstPersonStanceOffset.GetScale3D());

	// Result の向きに、さらに ExtraRotation(剣そのものを回す向き)を重ねる
	Result.SetRotation(Result.GetRotation() * ExtraRotation.Quaternion());

	return Result;
}

FTransform ASwordWeapon::GetFirstPersonSwordTransform() const
{
	// 【調整用】FPSwordSwingShow で番号が入っているときは、その形で止めて見せる
	if (FirstPersonSwings.IsValidIndex(DebugSwingIndex))
	{
		if (bUseSwingArcs)
		{
			const FSwordCleaveArc DebugArc = GetFirstPersonSwingArc(DebugSwingIndex);
			return MakeArcTransform(DebugArc, bDebugSwingEnd ? DebugArc.EndYaw : DebugArc.StartYaw);
		}
		const FSwordSwingShape& DebugShape = FirstPersonSwings[DebugSwingIndex];
		return bDebugSwingEnd ? MakeSwingTransform(DebugShape.EndLocation, DebugShape.EndAngle, DebugShape.EndRotation)
			: MakeSwingTransform(DebugShape.StartLocation, DebugShape.StartAngle, DebugShape.StartRotation);
	}
	// 【調整用】FPSwordCleaveShow・FPSwordCleaveAt で 0・1・2 が入っているときは、横振りの形で止めて見せる
	if (DebugCleaveShow == 2)
	{
		return MakeArcTransform(GetDebugArc(), DebugCleaveYaw);
	}
	if (DebugCleaveShow >= 0)
	{
		const FSwordCleaveArc DebugArc = GetDebugArc();
		return MakeArcTransform(DebugArc, DebugCleaveShow > 0 ? DebugArc.EndYaw : DebugArc.StartYaw);
	}
	// 【調整用】FPSwordWarpShow で 0・1 が入っているときは、ワープ斬りの形で止めて見せる
	if (DebugWarpShow >= 0)
	{
		const FSwordSwingShape& Warp = FirstPersonWarpStrike;
		return DebugWarpShow > 0 ? MakeSwingTransform(Warp.EndLocation, Warp.EndAngle, Warp.EndRotation)
			: MakeSwingTransform(Warp.StartLocation, Warp.StartAngle, Warp.StartRotation);
	}

	const float Elapsed = GetWorld()->GetTimeSeconds() - PoseStartTime;

	if (CurrentPose == ESwordPose::Cleave)
	{
		return EvaluateArcSwing(FirstPersonCleaveArc, Elapsed, CleaveWindUpTime, CleaveSwingTime, CleaveHoldTime, CleaveReturnTime);
	}

	// 今の体勢(CurrentPose)がワープ斬り(ESwordPose::WarpStrike)なら、ワープ斬りの振り方と時間を使う
	if (CurrentPose == ESwordPose::WarpStrike) {
		return EvaluateFirstPersonSwing(FirstPersonWarpStrike, Elapsed, WarpWindUpTime, WarpStrikeTime, WarpStrikeHoldTime, WarpStrikeReturnTime);
	}

	if (CurrentPose != ESwordPose::Swing || !FirstPersonSwings.IsValidIndex(CurrentSwingIndex))
	{
		return GetFirstPersonRestTransform();
	}

	if (bUseSwingArcs)
	{
		return EvaluateArcSwing(GetFirstPersonSwingArc(CurrentSwingIndex), Elapsed, SwingWindUpTime, SwingTime, SwingHoldTime, SwingReturnTime);
	}

	return EvaluateFirstPersonSwing(FirstPersonSwings[CurrentSwingIndex], Elapsed, SwingWindUpTime, SwingTime, SwingHoldTime, SwingReturnTime);
}

FTransform ASwordWeapon::EvaluateFirstPersonSwing(const FSwordSwingShape& Shape, float Elapsed,
	float WindUpTime, float SwingDuration, float HoldTime, float ReturnTime) const

{
	const FTransform StartTransform = MakeSwingTransform(Shape.StartLocation, Shape.StartAngle, Shape.StartRotation);
	const FTransform EndTransform = MakeSwingTransform(Shape.EndLocation, Shape.EndAngle, Shape.EndRotation);
	// (下で、1 つの段階が終わるたびに、Elapsed からその秒数を引いていく)

	// 1. 振りかぶり:出発点(前の振り方の終わりなど)から、振り始めへ
	if (Elapsed < WindUpTime)
	{
		const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / WindUpTime, 2.0f);
		FTransform Result;
		Result.Blend(SwingFromTransform, StartTransform, Alpha);
		return Result;
	}
	Elapsed -= WindUpTime;

	// 2. 振る:角度は数字のとおりに回す(180 度より大きく回すときも、決めた向きに回る)。まん中で少し前へ押し出して、弧にする
	if (Elapsed < SwingDuration)
	{
		const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / SwingDuration, 2.0f);
		const FVector Location = FMath::Lerp(Shape.StartLocation, Shape.EndLocation, Alpha)
			+ FVector(SwingArcPush * FMath::Sin(Alpha * PI), 0.0f, 0.0f);
		const float Angle = FMath::Lerp(Shape.StartAngle, Shape.EndAngle, Alpha);

		// 剣そのものを回す向き Rotation(種類は FRotator)を、始まり(Shape.StartRotation)と終わり(Shape.EndRotation)のあいだで、
		// 振るのがすすんだ割合(Alpha)だけすすんだ所にする
		const FRotator Rotation = FMath::Lerp(Shape.StartRotation, Shape.EndRotation, Alpha);

		return MakeSwingTransform(Location, Angle, Rotation);
	}
	Elapsed -= SwingDuration;

	// 3. 止まる:振り終わりのまま
	if (Elapsed < HoldTime)
	{
		return EndTransform;
	}
	Elapsed -= HoldTime;

	// 4. もどる:振り終わりから、構えへ
	// (もどる先を「構え」から「振っていないときの形」に変えた。もどっている途中に右クリックを押すと、ガードの形へもどる)
	if (ReturnTime <= 0.0f)
	{
		return GetFirstPersonRestTransform();
	}
	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(Elapsed / ReturnTime, 0.0f, 1.0f), 2.0f);
	FTransform Result;
	Result.Blend(EndTransform, GetFirstPersonRestTransform(), Alpha);
	return Result;
}

FSwordCleaveArc ASwordWeapon::GetFirstPersonSwingArc(int32 SwingIndex) const
{
	const int32 ArcIndex = SwingIndex / 2;
	if (!FirstPersonSwingArcs.IsValidIndex(ArcIndex))
	{
		return FirstPersonCleaveArc;
	}
	if (SwingIndex % 2 == 1)
	{
		return MakeReversedArc(FirstPersonSwingArcs[ArcIndex]);
	}
	return FirstPersonSwingArcs[ArcIndex];
}

FSwordCleaveArc ASwordWeapon::MakeReversedArc(const FSwordCleaveArc& Arc)
{
	FSwordCleaveArc Reversed = Arc;

	// Reversed を「Arc を逆向きに振る弧」に書きかえる
	// ヨーは上から見た左右の向き(プラス = 右・マイナス = 左)。FullReachYaw は「何度すすんだか」ではなく「どの向きか」
	Reversed.StartYaw = Arc.EndYaw;
	Reversed.EndYaw = Arc.StartYaw;
	Reversed.FullReachYaw = Arc.EndYaw + (Arc.StartYaw - Arc.FullReachYaw);
	Reversed.BladeRotation.Yaw = Arc.BladeRotation.Yaw * -1.0f;
	Reversed.BladeRotation.Roll = Arc.BladeRotation.Roll - 180.0f;

	return Reversed;
}

FSwordCleaveArc* ASwordWeapon::GetArcForTuning(int32 Target)
{
	if (Target == 0)
	{
		return &FirstPersonCleaveArc;
	}
	if (FirstPersonSwingArcs.IsValidIndex(Target - 1))
	{
		return &FirstPersonSwingArcs[Target - 1];
	}
	return nullptr;
}

FSwordCleaveArc ASwordWeapon::GetDebugArc() const
{
	if (DebugArcTarget >= 1 && FirstPersonSwingArcs.IsValidIndex(DebugArcTarget - 1))
	{
		return FirstPersonSwingArcs[DebugArcTarget - 1];
	}
	return FirstPersonCleaveArc;
}

FTransform ASwordWeapon::MakeArcTransform(const FSwordCleaveArc& Arc, float Yaw) const
{

	// 1. 腕をどれだけ伸ばしたか(0 = まげている・1 = 伸ばしきった)を、今の向きから決める
	const float ExtendRange = Arc.StartYaw - Arc.FullReachYaw;
	const float ExtendAlpha = FMath::Abs(ExtendRange) < 1.0f ? 1.0f
		: FMath::Clamp((Arc.StartYaw - Yaw) / ExtendRange, 0.0f, 1.0f);
	//        ちがえば「振り始めから何度すすんだか ÷ はば」を 0〜1 におさめる(110 度なら 0・85 度なら 0.5・60 度から先は 1)

	// 腕の長さ Reach を、まげている長さ(Arc.StartReach)と伸ばしきった長さ(Arc.FullReach)のあいだで、
	// 伸ばした割合(ExtendAlpha)だけすすんだ所にする
	const float Reach = FMath::Lerp(Arc.StartReach, Arc.FullReach, ExtendAlpha);

	// 2. 手(= 剣)の場所:回る中心から、今の向きへ、腕の長さだけ進んだ所
	const FQuat Tilt(FVector::ForwardVector, FMath::DegreesToRadians(Arc.PlaneTilt));
	const FQuat ArcTurn = Tilt * FRotator(0.0f, Yaw, 0.0f).Quaternion();
	const FVector Location = Arc.Center + ArcTurn.RotateVector(FVector(Reach, 0.0f, 0.0f));

	// 3. 剣の向き:腕の向きに、腕から見た剣の向き(BladeRotation)を重ねる。振っている間ずっと同じなので、手首は動かない
	const FQuat Rotation = ArcTurn * Arc.BladeRotation.Quaternion();

	return FTransform(Rotation, Location, FirstPersonStanceOffset.GetScale3D());
}

FTransform ASwordWeapon::EvaluateArcSwing(const FSwordCleaveArc& Arc, float Elapsed,
	float WindUpTime, float SwingDuration, float HoldTime, float ReturnTime) const
//        考え方は EvaluateFirstPersonSwing と同じ 4 つの段階。ちがうのは「2. 振る」で、まっすぐではなく、弧の上を回すところ
//        (弧と 4 つの時間を材料でもらう形にした。F の横振りにも、左クリックのななめの弧にも使う)
{
	const FTransform StartTransform = MakeArcTransform(Arc, Arc.StartYaw);
	const FTransform EndTransform = MakeArcTransform(Arc, Arc.EndYaw);

	// 1. 振りかぶり:出発点(構えなど)から、振り始めへ
	if (Elapsed < WindUpTime)
	{
		const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / WindUpTime, 2.0f);
		FTransform Result;
		Result.Blend(SwingFromTransform, StartTransform, Alpha);
		return Result;
	}
	Elapsed -= WindUpTime;

	// 2. 振る:向きを StartYaw から EndYaw へ回す(腕の長さと剣の向きは MakeArcTransform が決める)
	if (Elapsed < SwingDuration)
	{
		const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / SwingDuration, 2.0f);

		// 今の向き Yaw を、振り始めの向き(Arc.StartYaw)と振り終わりの向き(Arc.EndYaw)のあいだで、
		// 振るのがすすんだ割合(Alpha)だけすすんだ所にする
		const float Yaw = FMath::Lerp(Arc.StartYaw, Arc.EndYaw, Alpha);

		return MakeArcTransform(Arc, Yaw);
	}
	Elapsed -= SwingDuration;

	// 3. 止まる:振り終わりのまま
	if (Elapsed < HoldTime)
	{
		return EndTransform;
	}
	Elapsed -= HoldTime;

	// 4. もどる:振り終わりから、振っていないときの形へ
	if (ReturnTime <= 0.0f)
	{
		return GetFirstPersonRestTransform();
	}
	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(Elapsed / ReturnTime, 0.0f, 1.0f), 2.0f);
	FTransform Result;
	Result.Blend(EndTransform, GetFirstPersonRestTransform(), Alpha);
	return Result;
}

FTransform ASwordWeapon::GetFirstPersonGuardTransform() const
{
	FTransform Result = MakeSwingTransform(FirstPersonGuardLocation, FirstPersonGuardAngle);
	Result.SetRotation(Result.GetRotation() * FirstPersonGuardRotation.Quaternion());
	return Result;
}

FTransform ASwordWeapon::GetFirstPersonRestTransform() const
{
	// 構え(FirstPersonStanceOffset)とガードの形(GetFirstPersonGuardTransform で作る)を、
	// ガードの割合(GuardAlpha)だけまぜて答える
	FTransform Result;
	Result.Blend(FirstPersonStanceOffset, GetFirstPersonGuardTransform(), GuardAlpha);
	return Result;
	
}

FTransform ASwordWeapon::GetFirstPersonLeftHandGrip() const
{
	// ふだんの左手(FirstPersonLeftHandGrip)とガードの左手(FirstPersonGuardLeftHandGrip)を、
	// ガードの割合(GuardAlpha)だけまぜて答える
	FTransform Result;
	Result.Blend(FirstPersonLeftHandGrip, FirstPersonGuardLeftHandGrip, GuardAlpha);
	return Result;
}

float ASwordWeapon::GetWarpPoseAlpha() const
{
	// この関数は、自分の画面で剣を持っているあいだ、キャラクターの Tick(UpdateFirstPersonSwordArms)から毎フレーム呼ばれる。
	// 「今、ワープ斬りの形に何割なっているか」を 0〜1 で答える(1 = 腕がワープ斬り用の場所に行ききっている)。
	if (DebugWarpShow >= 0) {
		return 1.0f;
	}
	const UWorld* World = GetWorld();
	if (!World || CurrentPose != ESwordPose::WarpStrike) {
		return 0.0f;
	}
	float Elapsed = World->GetTimeSeconds() - PoseStartTime;
	if (Elapsed <= WarpWindUpTime) {
		return FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / WarpWindUpTime, 2.0f);
	}
	Elapsed -= WarpWindUpTime;
	if (Elapsed < WarpStrikeTime + WarpStrikeHoldTime) {
		return 1.0f;
	}
	Elapsed -= WarpStrikeTime + WarpStrikeHoldTime;
	if (WarpStrikeReturnTime <= 0) {
		return 0.0f;
	}
	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(Elapsed / WarpStrikeReturnTime, 0.0f, 1.0f), 2.0f);
	return 1.0f - Alpha;
}

float ASwordWeapon::GetFirstPersonCameraDip() const
{
	if (DebugWarpShow >= 0)
	{
		return WarpCrouchDepth;
	}
	const UWorld* World = GetWorld();
	if (!World || CurrentPose != ESwordPose::WarpStrike)
	{
		return 0.0f;
	}

	float Elapsed = World->GetTimeSeconds() - PoseStartTime;

	// 1. 振りかぶり:だんだん下げる
	if (Elapsed < WarpWindUpTime)
	{
		return WarpCrouchDepth * FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / WarpWindUpTime, 2.0f);
	}
	Elapsed -= WarpWindUpTime;

	// 2. 振り下ろす・止まる:下げたまま(低い姿勢で着いて、そのまま斬る)
	if (Elapsed < WarpStrikeTime + WarpStrikeHoldTime)
	{
		return WarpCrouchDepth;
	}
	Elapsed -= WarpStrikeTime + WarpStrikeHoldTime;

	// 3. もどる:だんだん元の高さへ
	if (WarpStrikeReturnTime <= 0.0f)
	{
		return 0.0f;
	}
	const float Alpha = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(Elapsed / WarpStrikeReturnTime, 0.0f, 1.0f), 2.0f);
	return WarpCrouchDepth * (1.0f - Alpha);
}

void ASwordWeapon::MulticastGuardBlocked_Implementation(FVector_NetQuantize AttackFrom)
{
	PlayGuardBlockedEffects(AttackFrom);
	PlayOwnerScreenShake(GuardBlockScreenShake);
}

void ASwordWeapon::PlayGuardBlockedEffects(const FVector& AttackFrom)
{
	// 1. 刃の上の、火花を出す場所を決める(にぎる所から剣の先のほうへ GuardSparkDistance cm)
	const FTransform Grip = GetGripWorldTransform();
	FVector SparkLocation = Grip.GetLocation() + Grip.GetUnitAxis(EAxis::X) * GuardSparkDistance;
	const FVector ToAttack = (AttackFrom - SparkLocation).GetSafeNormal();
	SparkLocation += ToAttack * 3.0f;

	// 2. 自分の画面では、剣は「一人称用の描き方」なので、画面で刃が見えている所に直す(銃口と同じ考え方。WeaponBase.cpp を参照)
	if (WeaponMesh && WeaponMesh->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson)
	{
		const APawn* OwnerPawn = Cast<APawn>(GetOwner());
		const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			SparkLocation = PC->PlayerCameraManager->GetCameraCacheView().TransformWorldToFirstPerson(SparkLocation, false);
		}
	}

	// 3. 火花を出す
	if (GuardSparkEffect)
	{
		UNiagaraComponent* Spark = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, GuardSparkEffect,
			SparkLocation, ToAttack.Rotation(), FVector(1.0f), true, true, ENCPoolMethod::None, false);
		FPS_RMEffectUtils::ApplyScale(Spark, GuardSparkScale);
		FPS_RMEffectUtils::StopAfter(GetWorld(), Spark, GuardSparkDuration);
	}

	// 4. 金属の音を鳴らす(音が入っていなければ鳴らない)
	FPSSound::PlayAtLocation(this, GuardSparkSound, SparkLocation);

	// 5. BP_Sword のノードに合図を出す
	OnSwordGuardBlocked(SparkLocation);
}

void ASwordWeapon::MulticastWarpEffect_Implementation(FVector From, FVector To, bool bIsDuel)
{
	OnSwordWarped(From, To, bIsDuel);

	if (WarpEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, WarpEffect, From);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, WarpEffect, To);
	}
}

void ASwordWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 剣の照準の印用:照準の先がワープできる場所かを、サーバーが少しずつ間をあけて調べる
	if (HasAuthority())
	{
		const float Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextWarpAimCheckTime)
		{
			NextWarpAimCheckTime = Now + WarpAimCheckInterval;
			const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
			const bool bShouldCheck = OwnerCharacter && OwnerCharacter->CurrentWeapon == this
				&& !OwnerCharacter->IsDead() && !OwnerCharacter->IsA<ABotCharacter>();
			FVector UnusedLocation;
			bWarpAimValid = bShouldCheck && FindWarpDestination(UnusedLocation);
		}
	}

	// 【調整用】TPSwordDuelPlantShow 1 のあいだは、突き立てるポーズが終わったら、もう一度流す(ポーズを止めておくため)
	if (bDebugDuelPlantShow && bDuelPlanted && !IsBodyActionPlaying())
	{
		PlayBodyAction(BodyDuelPlantAnim);
	}

	// 相手から見た体の上半身のアニメ。突き立てている途中も動かすので、下の return より前
	UpdatePendingBodyAction();
	UpdateGuardBodyTransition();
	UpdateBodyAnim();

	// 決闘のアニメで地面に突き立てているあいだは、そちらだけ動かす(振る・ガード・カメラの構えは使わない)
	if (bDuelPlanted)
	{
		UpdateDuelPlant();
		return;
	}

	// ガードの構え:右クリック中は 0.12 秒で構えきる、はなすと 0.12 秒でもどる
	GuardAlpha = FMath::FInterpConstantTo(GuardAlpha, (IsGuarding() || bDebugShowGuard) ? 1.0f : 0.0f, DeltaSeconds, 1.0f / 0.12f);

	FRotator PoseRotation = FRotator::ZeroRotator;
	FVector PoseOffset = FVector::ZeroVector;

	if (CurrentPose == ESwordPose::Swing)
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - PoseStartTime;
		const float SwingTotal = SwingWindUpTime + SwingTime + SwingHoldTime + SwingReturnTime;
		if (Elapsed >= SwingTotal)
		{
			CurrentPose = ESwordPose::Idle;
		}
		else if (!bFirstPersonStanceActive)
		//         (自分の画面では、下の GetFirstPersonSwordTransform で剣ごと動かすので、ここでは回さない。相手から見た体は、あとで Mixamo のモンタージュにする)
		{
			// ② 左下→右上 と ③ 左上→右下 は、左から右へ振る
			const bool bLeftToRight = (CurrentSwingIndex == 1 || CurrentSwingIndex == 2);
			const float FromYaw = bLeftToRight ? -SwingAngle : SwingAngle;
			if (Elapsed < SwingWindUpTime)
			{
				PoseRotation.Yaw = FMath::Lerp(0.0f, FromYaw, FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / SwingWindUpTime, 2.0f));
			}
			else if (Elapsed < SwingWindUpTime + SwingTime)
			{
				const float T = (Elapsed - SwingWindUpTime) / SwingTime;
				PoseRotation.Yaw = FMath::Lerp(FromYaw, -FromYaw, FMath::InterpEaseInOut(0.0f, 1.0f, T, 2.0f));
				PoseRotation.Roll = -40.0f * FMath::Sin(T * PI);
			}
			else if (Elapsed < SwingWindUpTime + SwingTime + SwingHoldTime)
			{
				PoseRotation.Yaw = -FromYaw;
			}
			else
			{
				const float T = (Elapsed - SwingWindUpTime - SwingTime - SwingHoldTime) / FMath::Max(0.01f, SwingReturnTime);
				PoseRotation.Yaw = FMath::Lerp(-FromYaw, 0.0f, FMath::Clamp(T, 0.0f, 1.0f));
			}
		}
	}
	else if (CurrentPose == ESwordPose::Cleave)
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - PoseStartTime;
		const float CleaveTotal = CleaveWindUpTime + CleaveSwingTime + CleaveHoldTime + CleaveReturnTime;
		if (Elapsed >= CleaveTotal)
		{
			CurrentPose = ESwordPose::Idle;
		}
		else if (!bFirstPersonStanceActive)
		//         (自分の画面では GetFirstPersonSwordTransform で剣ごと動かす。相手から見た体は、7 番で Mixamo のモンタージュにする)
		{
			if (Elapsed < CleaveWindUpTime)
			{
				PoseRotation.Yaw = FMath::Lerp(0.0f, CleaveAngle, FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / CleaveWindUpTime, 2.0f));
			}
			else if (Elapsed < CleaveWindUpTime + CleaveSwingTime)
			{
				const float T = (Elapsed - CleaveWindUpTime) / CleaveSwingTime;
				PoseRotation.Yaw = FMath::Lerp(CleaveAngle, -CleaveAngle, FMath::InterpEaseInOut(0.0f, 1.0f, T, 2.0f));
				PoseRotation.Roll = -80.0f;
				PoseOffset.X = 30.0f * FMath::Sin(T * PI);
			}
			else if (Elapsed < CleaveWindUpTime + CleaveSwingTime + CleaveHoldTime)
			{
				PoseRotation.Yaw = -CleaveAngle;
			}
			else
			{
				const float T = (Elapsed - CleaveWindUpTime - CleaveSwingTime - CleaveHoldTime) / FMath::Max(0.01f, CleaveReturnTime);
				PoseRotation.Yaw = FMath::Lerp(-CleaveAngle, 0.0f, FMath::Clamp(T, 0.0f, 1.0f));
			}
		}
	}
	else if (CurrentPose == ESwordPose::WarpStrike)
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - PoseStartTime;
		const float WarpTotal = WarpWindUpTime + WarpStrikeTime + WarpStrikeHoldTime + WarpStrikeReturnTime;
		if (Elapsed >= WarpTotal)
		{
			CurrentPose = ESwordPose::Idle;
		}
		else if (!bFirstPersonStanceActive)
		{
			const float DownAngle = -WarpSlashAngle * 0.5f;
			if (Elapsed < WarpWindUpTime)
			{
				PoseRotation.Pitch = FMath::Lerp(0.0f, WarpSlashAngle, FMath::InterpEaseInOut(0.0f, 1.0f, Elapsed / WarpWindUpTime, 2.0f));
			}
			else if (Elapsed < WarpWindUpTime + WarpStrikeTime)
			{
				const float T = (Elapsed - WarpWindUpTime) / WarpStrikeTime;
				PoseRotation.Pitch = FMath::Lerp(WarpSlashAngle, DownAngle, FMath::InterpEaseOut(0.0f, 1.0f, T, 3.0f));
				PoseOffset.X = 40.0f * FMath::Sin(T * PI);
			}
			else if (Elapsed < WarpWindUpTime + WarpStrikeTime + WarpStrikeHoldTime)
			{
				PoseRotation.Pitch = DownAngle;
			}
			else
			{
				const float T = (Elapsed - WarpWindUpTime - WarpStrikeTime - WarpStrikeHoldTime) / FMath::Max(0.01f, WarpStrikeReturnTime);
				PoseRotation.Pitch = FMath::Lerp(DownAngle, 0.0f, FMath::Clamp(T, 0.0f, 1.0f));
			}
		}
	}
	else if (CurrentPose != ESwordPose::Idle)
	{
		const float T = (GetWorld()->GetTimeSeconds() - PoseStartTime) / PoseTime;
		if (T >= 1.0f)
		{
			CurrentPose = ESwordPose::Idle;
		}
		else if (CurrentPose == ESwordPose::WarpSlash)
		{
			const float Ease = FMath::InterpEaseOut(0.0f, 1.0f, T, 3.0f);
			PoseRotation.Pitch = FMath::Lerp(WarpSlashAngle, -WarpSlashAngle * 0.5f, Ease);
			PoseOffset.X = 40.0f * FMath::Sin(T * PI);
		}
		
	}

	// ガードの構え:剣を横にして、体の前に出す(GuardAlpha の割合だけ)
	// 自分の画面では、ガードの形は GetFirstPersonSwordTransform で剣ごと動かすので、ここでは回さない
	// 相手から見た体に剣のアニメを流しているときは、手が動くので、剣だけを回すのはやめる
	const bool bBodyDrivesSword = !bFirstPersonStanceActive && bBodyAnimActive;
	if (bBodyDrivesSword)
	{
		PoseRotation = FRotator::ZeroRotator;
		PoseOffset = FVector::ZeroVector;
	}

	const float MeshGuardAlpha = (bFirstPersonStanceActive || bBodyDrivesSword) ? 0.0f : GuardAlpha;
	const FRotator GuardRotation(20.0f * MeshGuardAlpha, -60.0f * MeshGuardAlpha, 80.0f * MeshGuardAlpha);

	const FTransform PoseTransform((PoseRotation + GuardRotation).Quaternion(), PoseOffset);
	WeaponMesh->SetRelativeTransform(MeshBaseTransform * PoseTransform);
	CurrentGripTransform = PoseTransform;

	// 自分の画面:カメラから見た剣の場所と向きを、毎フレーム決める(構え・左クリックの 4 つの振り方)
	// 剣ごと動かすので、両手(IK)もいっしょについてくる
	if (bFirstPersonStanceActive)
	{
		FTransform FirstPersonTransform = GetFirstPersonSwordTransform();
		FirstPersonTransform.SetScale3D(FVector(FirstPersonScale));
		SetActorRelativeTransform(FirstPersonTransform);
	}
}

FTransform ASwordWeapon::GetGripWorldTransform() const
{
	return CurrentGripTransform * GetActorTransform();
}

// ========== 操作の表示用 ==========

void ASwordWeapon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ASwordWeapon, LastCleaveTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ASwordWeapon, LastWarpTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ASwordWeapon, DuelUsesLeft, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ASwordWeapon, bWarpAimValid, COND_OwnerOnly);
}

float ASwordWeapon::GetServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return World ? World->GetTimeSeconds() : 0.0f;
	}
	return static_cast<float>(GameState->GetServerWorldTimeSeconds());
}

float ASwordWeapon::GetCleaveCooldownRemaining() const
{
	return FMath::Max(0.0f, LastCleaveTime + CleaveCooldown - GetServerNow());
}

float ASwordWeapon::GetWarpCooldownRemaining() const
{
	return FMath::Max(0.0f, LastWarpTime + WarpCooldown - GetServerNow());
}

int32 ASwordWeapon::GetDuelUsesLeft() const
{
	return DuelUsesLeft < 0 ? MaxDuelUses : DuelUsesLeft;
}

// ========== 相手から見た体の上半身のアニメ ==========
// しくみ:体(見えないマネキン)のアニメーション BP(ABP_TP_Rifle)に置いた Slot ノード(口)へ、
//         Mixamo の大剣のアニメを C++ からその場でモンタージュにして流す(PlaySlotAnimationAsDynamicMontage)。
//         Slot は上半身(spine_01 から上)だけに効くので、足は歩く・走る。
//         みみの体はマネキンをまねするので、相手から見たみみも剣を振る。全部、全員の PC で動く(見た目だけ)

UAnimInstance* ASwordWeapon::GetBodyAnimInstance() const
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	return (OwnerCharacter && OwnerCharacter->GetMesh()) ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr;
}

bool ASwordWeapon::ShouldDriveBody() const
{
	const AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	return bUseBodyAnims && OwnerCharacter && OwnerCharacter->CurrentWeapon == this && !OwnerCharacter->IsDead();
}

bool ASwordWeapon::PlayBodyAnim(const FSwordBodyAnim& Anim, bool bLoop)
{
	UAnimInstance* AnimInstance = GetBodyAnimInstance();
	if (!AnimInstance || !Anim.Animation || !ShouldDriveBody())
	{
		return false;
	}

	const int32 LoopCount = bLoop ? 100000 : 1;

	UAnimMontage* Montage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		Anim.Animation, BodyAnimSlotName, Anim.BlendInTime, Anim.BlendOutTime, Anim.PlayRate, LoopCount, -1.0f, Anim.StartTime);
	if (!Montage)
	{
		return false;
	}

	bBodyAnimActive = true;
	LastBodyAnimInstance = AnimInstance;
	CurrentBodyAnimInfo = Anim;
	CurrentBodyMontage = Montage;
	SetBodySocketOverride(Anim.SocketName);
	return true;
}

FSwordBodyAnim ASwordWeapon::MakeSyncedBodyAnim(const FSwordBodyAnim& Anim, float GameHitTime) const
{
	FSwordBodyAnim Result = Anim;

	if (GameHitTime > 0.0f && Result.StartTime < Result.AnimHitTime)
	//   (AnimHitTime が 0 =「使わない」のときも、ここで計算しないことになる)
	{
		Result.PlayRate = (Result.AnimHitTime - Result.StartTime) / GameHitTime;

		if (Result.AnimEndTime <= 0.0f)
		{
			return Result;
		}

		Result.Duration = (Result.AnimEndTime - Result.StartTime) / Result.PlayRate;
	}

	return Result;
}

void ASwordWeapon::PlayBodyAction(const FSwordBodyAnim& SourceAnim, float GameHitTime, float GameTotalTime,
	const FSwordBodyAnim* WindUpAnim, float GameWindUpTime)
// (前半のアニメ(振りかぶり)を足せるようにした。前半 → 後半 を 2 本のアニメのリレーで流す)
{
	PendingBodyAnim = nullptr;

	if (WindUpAnim && WindUpAnim->Animation && GameWindUpTime > 0.0f)
	{
		FSwordBodyAnim WindUp = *WindUpAnim;
		const float WindUpEnd = WindUp.AnimEndTime > 0.0f ? WindUp.AnimEndTime : WindUp.Animation->GetPlayLength();
		if (WindUpEnd > WindUp.StartTime)
		{
			// 前半を、ゲームの振りかぶりより 0.05 秒だけ長くかかる速さにする。
			// アニメはゲームの時計より 1 フレームくらい先に進むので、ぴったりだと後半に切りかわる前に前半が終わって、
			// 一瞬だけ銃の構えにもどってしまう。少し長くしておけば、前半のとちゅうで後半に切りかわる(ずれは 1 コマくらい)
			const float SafetyMargin = 0.05f;
			WindUp.PlayRate = (WindUpEnd - WindUp.StartTime) / (GameWindUpTime + SafetyMargin);
			WindUp.Duration = 0.0f;

			if (PlayBodyAnim(WindUp, false))
			{
				CurrentBodyLoop = nullptr;
				bBodyActionIsGuard = false;
				PendingBodyAnim = &SourceAnim;
				PendingBodyStartTime = GetWorld()->GetTimeSeconds() + GameWindUpTime;
				PendingGameHitTime = FMath::Max(0.0f, GameHitTime - GameWindUpTime);
				PendingGameTotalTime = GameTotalTime > 0.0f ? FMath::Max(0.01f, GameTotalTime - GameWindUpTime) : 0.0f;
				BodyActionEndTime = PendingBodyStartTime;
				return;
			}
		}
	}

	StartBodyActionNow(SourceAnim, GameHitTime, GameTotalTime);
}

void ASwordWeapon::UpdatePendingBodyAction()
{
	if (!PendingBodyAnim)
	{
		return;
	}
	if (!ShouldDriveBody())
	{
		PendingBodyAnim = nullptr;
		return;
	}
	if (GetWorld()->GetTimeSeconds() < PendingBodyStartTime)
	{
		return;
	}

	const FSwordBodyAnim* Next = PendingBodyAnim;
	PendingBodyAnim = nullptr;
	StartBodyActionNow(*Next, PendingGameHitTime, PendingGameTotalTime);
}

void ASwordWeapon::StartBodyActionNow(const FSwordBodyAnim& SourceAnim, float GameHitTime, float GameTotalTime)
{
	FSwordBodyAnim Anim = MakeSyncedBodyAnim(SourceAnim, GameHitTime);
	if (GameTotalTime > 0.0f && Anim.AnimEndTime <= 0.0f)
	{
		Anim.Duration = GameTotalTime;
	}

	if (!PlayBodyAnim(Anim, false))
	{
		return;
	}

	CurrentBodyLoop = nullptr;
	bBodyActionIsGuard = false;

	const float AnimSeconds = (Anim.Animation->GetPlayLength() - Anim.StartTime) / Anim.PlayRate;
	const float PlaySeconds = Anim.Duration > 0.0f ? FMath::Min(Anim.Duration, AnimSeconds) : AnimSeconds;
	// 構えにもどり始めるのを、どれだけ早めるか
	// ・左クリックの振り方(終わりの秒なし):ゲームの「もどる」に合わせてあるので、終わる少し前からまぜる
	// ・F・Q(終わりの秒あり):終わりのコマ(いちばん左・いちばん深い所)まで見せてから、まぜはじめる
	
	const float BlendOutEarly = Anim.AnimEndTime > 0.0f ? 0.0f : Anim.BlendOutTime;
	BodyActionEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, PlaySeconds - BlendOutEarly);
}

void ASwordWeapon::PlayBodyLoop(const FSwordBodyAnim& Anim)
{
	if (CurrentBodyLoop == &Anim)
	{
		return;
	}

	if (PlayBodyAnim(Anim, true))
	{
		CurrentBodyLoop = &Anim;
	}
}

void ASwordWeapon::StopBodyAnims()
{
	if (UAnimInstance* AnimInstance = LastBodyAnimInstance.Get())
	{
		AnimInstance->StopSlotAnimation(0.2f, BodyAnimSlotName);
	}
	bBodyAnimActive = false;
	CurrentBodyMontage = nullptr;
	CurrentBodyLoop = nullptr;
	BodyActionEndTime = -1.0f;
	PendingBodyAnim = nullptr;
	bBodyGuardShown = false;
	bBodyActionIsGuard = false;
	SetBodySocketOverride(NAME_None);
}

void ASwordWeapon::SetBodySocketOverride(FName NewSocket)
{
	if (BodySocketOverride == NewSocket)
	{
		return;
	}
	BodySocketOverride = NewSocket;

	if (bFirstPersonStanceActive)
	{
		return;
	}

	AFPSCharacterBase* OwnerCharacter = Cast<AFPSCharacterBase>(GetOwner());
	if (OwnerCharacter && OwnerCharacter->CurrentWeapon == this)
	{
		OwnerCharacter->RefreshWeaponAttachment();
	}
}

bool ASwordWeapon::IsBodyActionPlaying() const
{
	const UWorld* World = GetWorld();
	return World && (PendingBodyAnim != nullptr || World->GetTimeSeconds() < BodyActionEndTime);
}

void ASwordWeapon::UpdateGuardBodyTransition()
{
	if (!ShouldDriveBody())
	{
		return;
	}

	const bool bWantGuard = IsGuardButtonHeld();
	if (bWantGuard == bBodyGuardShown)
	{
		return;
	}
	bBodyGuardShown = bWantGuard;

	if (!IsBodyActionPlaying() || bBodyActionIsGuard)
	{
		PlayBodyAction(bWantGuard ? BodyGuardStartAnim : BodyGuardEndAnim);
		bBodyActionIsGuard = true;
	}
}

void ASwordWeapon::UpdateBodyAnim()
{
	if (!ShouldDriveBody()) {
		if (bBodyAnimActive) {
			return StopBodyAnims();
		}
		return;

	}
	if (IsBodyActionPlaying()) {
		return;
	}
	if (IsGuardButtonHeld()) {
		return PlayBodyLoop(BodyGuardHoldAnim);
	}
	return PlayBodyLoop(BodyIdleAnim);
}

void ASwordWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBodyAnims();
	Super::EndPlay(EndPlayReason);
}
