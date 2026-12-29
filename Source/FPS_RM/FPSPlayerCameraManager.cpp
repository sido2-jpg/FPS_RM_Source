// FPSPlayerCameraManager.cpp

#include "FPSPlayerCameraManager.h"
#include "FPSCharacterBase.h"
#include "FPSPlayerController.h"
#include "WeaponBase.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

void AFPSPlayerCameraManager::UpdateScope(AFPSCharacterBase* MyCharacter, FTViewTarget& OutVT, float DeltaTime)
{
	// ふだんの視野(設定画面の「視野角」。なければカメラの設定の値)を決める。スコープ感度の計算にも使う
	if (const AFPSPlayerController* FPSController = Cast<AFPSPlayerController>(PCOwner))
	{
		BaseFOV = FPSController->GetFieldOfView();
	}
	else
	{
		BaseFOV = OutVT.POV.FOV;
	}
	OutVT.POV.FOV = BaseFOV;

	AWeaponBase* Weapon = MyCharacter ? MyCharacter->CurrentWeapon.Get() : nullptr;
	const bool bWantsScope = MyCharacter && MyCharacter->IsAiming() && Weapon && Weapon->bHasScope;

	// 武器が変わったら、前の武器の見た目を元に戻す(黒い丸のスコープで隠していたかもしれないので)
	if (ScopedWeapon.Get() != Weapon)
	{
		if (AWeaponBase* OldWeapon = ScopedWeapon.Get())
		{
			if (OldWeapon->WeaponMesh)
			{
				OldWeapon->WeaponMesh->SetHiddenInGame(false, true);
			}
		}
		ScopedWeapon = Weapon;
		ScopeAlpha = 0.0f;
	}

	// 0(のぞいていない)〜 1(のぞいている)を、ScopeTransitionTime 秒かけて動かす
	const float TransitionTime = Weapon ? Weapon->ScopeTransitionTime : 0.0f;
	const float Target = bWantsScope ? 1.0f : 0.0f;
	if (TransitionTime <= 0.0f)
	{
		ScopeAlpha = Target;
	}
	else
	{
		ScopeAlpha = FMath::FInterpConstantTo(ScopeAlpha, Target, DeltaTime, 1.0f / TransitionTime);
	}

	// 黒い丸のスコープの武器は、ほぼのぞききったら、画面をスコープにして銃と腕を隠す
	// (腕も隠すので、武器がないときの return より前で決める。武器がなければ false)
	bScopeOverlayActive = Weapon && Weapon->bUseScopeOverlay && ScopeAlpha >= 0.95f;

	// 一人称の腕(MyCharacter の FirstPersonArmsMesh)も、黒い丸のスコープのときは隠す
	// ⚠️ MyCharacter は空(nullptr)のこともある(観戦中など)→ if の最初に「MyCharacter があるか」も入れる
	if (MyCharacter && MyCharacter->FirstPersonArmsMesh)
	{
		MyCharacter->FirstPersonArmsMesh->SetHiddenInGame(bScopeOverlayActive);
	}

	if (!Weapon)
	{
		return;
	}

	// 視野をせまくする = ズーム
	OutVT.POV.FOV = FMath::Lerp(BaseFOV, Weapon->ScopeFOV, ScopeAlpha);

	// 銃を隠す(黒い丸のスコープのとき)
	// 2 つ目の材料 true = 子どもまでいっしょに隠す。銃口(Muzzle)にくっついているレールガンのチャージの光も隠れる。
	// 弾道(BP_RailgunTracer)は銃にくっついていない別の物なので、のぞいていても見える
	if (Weapon->WeaponMesh)
	{
		Weapon->WeaponMesh->SetHiddenInGame(bScopeOverlayActive, true);
	}
}

void AFPSPlayerCameraManager::UpdateSpectateHiddenActors(APawn* Target)
{
	if (!PCOwner)
	{
		return;
	}

	// 隠したいもの:味方の体(Pawn)と、くっついているもの(銃など)全部
	TArray<AActor*> Wanted;
	if (Target)
	{
		Target->GetAttachedActors(Wanted, true, true);   // true, true = 前の中身を消して、くっついているものの先まで全部
		Wanted.Add(Target);
	}

	// もう隠さなくてよいものを、リストから外す(= 見えるようにもどす)
	for (const TWeakObjectPtr<AActor>& Hidden : SpectateHiddenActors)
	{
		AActor* HiddenActor = Hidden.Get();
		if (HiddenActor && !Wanted.Contains(HiddenActor))
		{
			PCOwner->HiddenActors.Remove(HiddenActor);
		}
	}
	PCOwner->HiddenActors.RemoveAll([](const TObjectPtr<AActor>& Actor) { return Actor == nullptr; });

	// 隠したいものを、リストに入れる(銃を持ちかえたときは、新しい銃も入る)
	SpectateHiddenActors.Reset();
	for (AActor* Actor : Wanted)
	{
		PCOwner->HiddenActors.AddUnique(Actor);
		SpectateHiddenActors.Add(Actor);
	}
}

bool AFPSPlayerCameraManager::IsSpectatingOther() const
{
	const APawn* TargetPawn = GetViewTargetPawn();
	const APawn* MyPawn = PCOwner ? PCOwner->GetPawn() : nullptr;
	return TargetPawn && TargetPawn != MyPawn && TargetPawn->IsA<AFPSCharacterBase>();
}

void AFPSPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	// カメラの場所・向きを決める処理は UpdateViewTargetCamera に分けた(途中で return しても、明るさを必ずかけられるように)
	UpdateViewTargetCamera(OutVT, DeltaTime);

	UpdateScreenShake(OutVT, DeltaTime);

	ApplyBrightness(OutVT);
}

void AFPSPlayerCameraManager::ApplyBrightness(FTViewTarget& OutVT)
{
	const AFPSPlayerController* FPSController = Cast<AFPSPlayerController>(PCOwner);
	if (!FPSController)
	{
		return;
	}

	const float Brightness = FPSController->GetBrightness();
	if (FMath::IsNearlyEqual(Brightness, 1.0f))
	{
		return;
	}

	// カメラのポストプロセスは、マップのポストプロセスボリュームより「あと」にかかる(上書きできる)。
	// マップ側はガンマを使っていないので、ガンマだけを上書きすれば、マップの明るさの設定はそのまま残る
	OutVT.POV.PostProcessSettings.bOverride_ColorGamma = true;
	OutVT.POV.PostProcessSettings.ColorGamma = FVector4(1.0f, 1.0f, 1.0f, Brightness);
	OutVT.POV.PostProcessBlendWeight = 1.0f;
}

void AFPSPlayerCameraManager::UpdateViewTargetCamera(FTViewTarget& OutVT, float DeltaTime)
{
	// まずは、いつもどおりにカメラを決める(自分のキャラクターなら一人称のカメラ)
	Super::UpdateViewTarget(OutVT, DeltaTime);

	// 自分以外のキャラクター(観戦中の味方)を見ているときだけ、三人称のカメラにする
	APawn* TargetPawn = Cast<APawn>(OutVT.Target);
	const APawn* MyPawn = PCOwner ? PCOwner->GetPawn() : nullptr;
	if (!TargetPawn || TargetPawn == MyPawn || !TargetPawn->IsA<AFPSCharacterBase>())
	{
		LastSpectateTarget = nullptr;   // 観戦をやめた。次に観戦するときは、すぐに合わせる
		UpdateSpectateHiddenActors(nullptr);   // 観戦で隠していた味方の体と銃を、もとにもどす

		// 自分のキャラクターなら、スコープのズームをする
		UpdateScope(Cast<AFPSCharacterBase>(TargetPawn), OutVT, DeltaTime);
		return;
	}

	// 観戦中はスコープなし
	UpdateScope(nullptr, OutVT, DeltaTime);

	// 味方が見ている向き(上下の向きも、サーバーから送られてくる)と、味方の目の位置
	const FRotator TargetRotation = TargetPawn->GetViewRotation();
	const FVector TargetPivot = TargetPawn->GetPawnViewLocation();

	// ===== 一人称の観戦:味方の目の位置から、味方が見ている向きで見る =====
	if (bFirstPersonSpectate)
	{
		// 目の位置:キャラクターの位置(Actor の位置)は、ネットで届くたびに少しカクッと動くので、
		// なめらかに動いている「体(Mesh)」の位置から、目の位置を出す
		FVector EyeLocation = TargetPivot;
		if (const ACharacter* TargetCharacter = Cast<ACharacter>(TargetPawn))
		{
			if (const USkeletalMeshComponent* Body = TargetCharacter->GetMesh())
			{
				// 体のずれ(Base Translation Offset)を引くと、なめらかな「キャラクターの位置」になる
				const FVector SmoothActorLocation = Body->GetComponentLocation()
					- TargetCharacter->GetActorQuat().RotateVector(TargetCharacter->GetBaseTranslationOffset());
				EyeLocation = TargetPivot + (SmoothActorLocation - TargetCharacter->GetActorLocation());
			}
		}

		if (LastSpectateTarget.Get() != TargetPawn || FirstPersonSpectateSmoothSpeed <= 0.0f)
		{
			// 観戦する相手が変わった(またはなめらかにしない):すぐに合わせる
			LastSpectateTarget = TargetPawn;
			SmoothedRotation = TargetRotation;
		}
		else
		{
			// 向きは、ネットで届くたびに少しずつ変わるので、なめらかに追いかける
			SmoothedRotation = FMath::RInterpTo(SmoothedRotation, TargetRotation, DeltaTime, FirstPersonSpectateSmoothSpeed);
		}

		OutVT.POV.Location = EyeLocation;
		OutVT.POV.Rotation = SmoothedRotation;

		// 味方の体と銃が目の前をふさがないように、この人の画面だけで隠す
		UpdateSpectateHiddenActors(TargetPawn);
		return;
	}

	// ===== 三人称の観戦(bFirstPersonSpectate = false のとき):味方の肩のうしろから見る =====
	UpdateSpectateHiddenActors(nullptr);

	if (LastSpectateTarget.Get() != TargetPawn)
	{
		// 観戦する相手が変わった:なめらかにせず、すぐに合わせる
		LastSpectateTarget = TargetPawn;
		SmoothedRotation = TargetRotation;
		SmoothedPivot = TargetPivot;
		SmoothedDistanceRatio = 1.0f;
	}
	else
	{
		// 同じ相手:少しずつ追いかける(RInterpTo / VInterpTo = 今の値から目標の値へ、少しずつ近づける関数)。
		// これで、向きや位置が小刻みに変わっても、カメラはなめらかに動く
		SmoothedRotation = FMath::RInterpTo(SmoothedRotation, TargetRotation, DeltaTime, SpectateRotationSmoothSpeed);
		SmoothedPivot = FMath::VInterpTo(SmoothedPivot, TargetPivot, DeltaTime, SpectateLocationSmoothSpeed);
	}

	// 目の位置から、うしろ・右・上にずらした場所が、カメラを置きたい場所
	const FVector FullOffset = SmoothedRotation.RotateVector(FVector(-SpectateDistance, SpectateOffset.Y, SpectateOffset.Z));
	const FVector DesiredLocation = SmoothedPivot + FullOffset;

	// 目の位置からカメラまでの間に壁があるか調べる。あれば、どこまでなら置けるか(割合)を出す
	float AllowedRatio = 1.0f;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SpectateCamera), false, TargetPawn);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, SmoothedPivot, DesiredLocation, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(SpectateProbeRadius), QueryParams))
	{
		AllowedRatio = Hit.Time;   // Hit.Time = 線のどこで当たったか(0 = 始まり、1 = 終わり)
	}

	if (AllowedRatio < SmoothedDistanceRatio)
	{
		// 壁に近づいた:めりこまないように、すぐに寄せる
		SmoothedDistanceRatio = AllowedRatio;
	}
	else
	{
		// 壁が離れた:ゆっくり元の距離に戻す(ここで急に戻すと、カメラが行ったり来たりしてゆれる)
		SmoothedDistanceRatio = FMath::FInterpTo(SmoothedDistanceRatio, AllowedRatio, DeltaTime, SpectateDistanceReturnSpeed);
	}

	OutVT.POV.Location = SmoothedPivot + FullOffset * SmoothedDistanceRatio;
	OutVT.POV.Rotation = SmoothedRotation;
}

// 画面のゆれ
// しくみ:AddScreenShake でゆれをリストに足す → UpdateScreenShake が毎フレーム、リストのゆれを全部足して、画面の向きを少しずらす。
// ずらすのは見た目だけ(この PC のカメラ)。ほかの人の画面には関係ない
void AFPSPlayerCameraManager::AddScreenShake(const FFPSScreenShake& Shake) {
	if (Shake.Strength <= 0.0f || Shake.Duration <= 0.0f) {
		return;
	}
	FActiveScreenShake NewShake;
	
	NewShake.Shake = Shake;
	NewShake.Seed = FMath::FRandRange(0.0f, 1000.0f);
	ActiveScreenShakes.Add(NewShake);
	while (ActiveScreenShakes.Num() > MaxScreenShakes) {
		ActiveScreenShakes.RemoveAt(0);
	}
}

void AFPSPlayerCameraManager::FPSShake(float Strength, float Duration, float Frequency)
{
	FFPSScreenShake Shake;
	Shake.Strength = Strength;
	Shake.Duration = Duration;
	Shake.Frequency = Frequency;
	AddScreenShake(Shake);
}

void AFPSPlayerCameraManager::UpdateScreenShake(FTViewTarget& OutVT, float DeltaTime) {
	const AFPSPlayerController* FPSController = Cast<AFPSPlayerController>(PCOwner);
	const float Scale = FPSController ? FPSController->GetScreenShakeScale() : 1.0f;
	FRotator Offset = FRotator::ZeroRotator;
	for (int32 i = ActiveScreenShakes.Num() - 1; i >= 0; --i) {
		FActiveScreenShake& Active = ActiveScreenShakes[i];
		Active.Elapsed += DeltaTime;
		if (Active.Elapsed >= Active.Shake.Duration) {
			ActiveScreenShakes.RemoveAt(i);
			continue;
		}
		const float Remain = 1.0f - Active.Elapsed / Active.Shake.Duration;
		const float Power = Active.Shake.Strength * Remain * Remain;
		const float Time = Active.Elapsed * Active.Shake.Frequency + Active.Seed;
		Offset.Pitch += FMath::PerlinNoise1D(Time) * Power;
		Offset.Yaw += FMath::PerlinNoise1D(Time + 100.0f) * Power;
		Offset.Roll += FMath::PerlinNoise1D(Time + 200.0f) * Power * ScreenShakeRollScale;
	}
	if (Scale <= 0.0f) {
		return;
	}
	OutVT.POV.Rotation += Offset * Scale;
	// (ねらう方向 = 画面のまん中 なので、ゆれている短いあいだだけ、ねらう方向も少しずれる。UE の Camera Shake と同じ)
}
