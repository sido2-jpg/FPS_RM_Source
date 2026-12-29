// RailgunTracer.cpp

#include "RailgunTracer.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "FPS_RMEffectUtils.h"

ARailgunTracer::ARailgunTracer()
{
	// ビームの終点を毎フレーム更新するために Tick を使う。
	// ただしビームを使うときだけ動かす(最初はオフ)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// 見た目だけの弾なので、当たり判定(コリジョン)は持たせない。
	// Blueprint でメッシュやエフェクトを追加するときの「親」になる部品。
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->SetUpdatedComponent(Root);
	ProjectileMovement->ProjectileGravityScale = 0.0f;     // 重力の影響なし → まっすぐ飛ぶ
	ProjectileMovement->bRotationFollowsVelocity = true;   // 進む向きに弾の向きを合わせる
	ProjectileMovement->bShouldBounce = false;

	InitialLifeSpan = MaxLifeTime;
}

void ARailgunTracer::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Blueprint で変更した Speed を、実際の動きに反映する。
	// 弾が向いている方向(前方向)に、Speed の速さで飛ばす。
	ProjectileMovement->MaxSpeed = Speed;
	ProjectileMovement->Velocity = GetActorForwardVector() * Speed;
	SetLifeSpan(MaxLifeTime);
}

void ARailgunTracer::BeginPlay()
{
	Super::BeginPlay();

	BeamStartLocation = GetActorLocation();

	FindStreak();

	// --- 弾にくっついて飛ぶエフェクト ---
	if (TrailEffect)
	{
		// エフェクトは「レベル」に出してから、弾にくっつける。
		// 弾に直接持たせると、弾が消えた瞬間にエフェクトも一緒に消えてしまうため。
		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, TrailEffect, GetActorLocation(), GetActorRotation(), FVector(1.0f),
			true,                   // 終わったら自動で消える
			true,                   // すぐに再生する
			ENCPoolMethod::None,
			false);                 // 画面外でも出す(カリングしない)

		if (TrailComponent)
		{
			FPS_RMEffectUtils::ApplyScale(TrailComponent, TrailEffectScale);
			TrailComponent->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		}
	}

	// --- 銃口から弾まで線を引くエフェクト(ビーム) ---
	if (BeamEffect)
	{
		// ビームは銃口の位置に置いたまま(弾にはくっつけない)。終点だけを弾に合わせて動かす。
		// 回転は 0 にしておく(終点を相対位置で渡すときに、計算がずれないように)
		BeamComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			this, BeamEffect, BeamStartLocation, FRotator::ZeroRotator, FVector(1.0f),
			true, true, ENCPoolMethod::None, false);

		if (BeamComponent)
		{
			FPS_RMEffectUtils::ApplyScale(BeamComponent, BeamEffectScale);
			UpdateBeamEnd();
			SetActorTickEnabled(true);   // 毎フレーム終点を更新する
		}
	}
}

void ARailgunTracer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateBeamEnd();

	StreakAge += DeltaSeconds;
	++StreakTickCount;

	UpdateStreak();
}

void ARailgunTracer::FindStreak()
{
	StreakMesh = nullptr;
	if (!bClipStreakToMuzzle)
	{
		return;
	}

	// BP には、昔の弾の見た目(灰色の Sphere)が「かくした」まま残っている。
	// それを光の棒とまちがえると、UpdateStreak が表示してしまい、灰色の線がまざって 2 色に見える
	// → 「見えている部品」だけから選ぶ
	TArray<UStaticMeshComponent*> Meshes;
	GetComponents(Meshes);
	for (UStaticMeshComponent* Candidate : Meshes)
	{
		if (Candidate->GetStaticMesh() && Candidate->GetVisibleFlag() && !Candidate->bHiddenInGame)
		{
			StreakMesh = Candidate;
			break;
		}
	}
	if (!StreakMesh)
	{
		return;
	}

	StreakBaseLocation = StreakMesh->GetRelativeLocation();
	StreakBaseScale = StreakMesh->GetRelativeScale3D();

	const FBoxSphereBounds Box = StreakMesh->CalcBounds(StreakMesh->GetRelativeTransform());
	StreakBack = Box.Origin.X - Box.BoxExtent.X;
	StreakFront = Box.Origin.X + Box.BoxExtent.X;

	// 棒の X・Y・Z のどれが「弾の進む向き」かを調べる(その向きの大きさだけを変えるため)
	const FVector ForwardInMesh = StreakMesh->GetRelativeRotation().UnrotateVector(FVector::ForwardVector).GetAbs();
	StreakAxis = (ForwardInMesh.X >= ForwardInMesh.Y && ForwardInMesh.X >= ForwardInMesh.Z) ? 0 : (ForwardInMesh.Y >= ForwardInMesh.Z ? 1 : 2);

	AddTickPrerequisiteComponent(ProjectileMovement);
	SetActorTickEnabled(true);
	UpdateStreak();
}

void ARailgunTracer::UpdateStreak()
{
	const float FullLength = StreakFront - StreakBack;
	if (!StreakMesh || FullLength <= 0.0f)
	{
		return;
	}

	const float Traveled = FVector::Dist(BeamStartLocation, GetActorLocation());

	// ここからは「銃口から何 cm の所か」で考える。例:長さ 10m(後ろ -250・前 750)で、出た瞬間(進んだ距離 0)
	//   後ろのはし = 大きいほう(0, 0 − 250) = 0 → 銃口より後ろには出ない
	float Back = FMath::Max(0.0f, Traveled + StreakBack);

	// 弾は速いので、最初に描かれるときには、後ろのはしがもう銃口の 2.5m 先(60fps)〜 7.5m 先(30fps)にある。
	// → 出てすぐのあいだは、後ろのはしを銃口に置いたままにして「銃口から出た」ように見せる
	if (StreakTickCount <= 1 || StreakAge <= StreakMuzzleHoldTime)
	{
		Back = 0.0f;
	}

	float Front = Traveled + StreakFront;
	if (TravelDistance > 0.0f)
	{
		Front = FMath::Min(Front, TravelDistance);
	}

	const float VisibleLength = Front - Back;
	StreakMesh->SetVisibility(VisibleLength > 1.0f);
	if (VisibleLength <= 1.0f)
	{
		return;
	}

	FVector NewScale = StreakBaseScale;
	NewScale[StreakAxis] = StreakBaseScale[StreakAxis] * (VisibleLength / FullLength);
	StreakMesh->SetRelativeScale3D(NewScale);

	// 棒のまん中を、見せる部分のまん中へ動かす(弾の場所から見た数字に直す)
	const float BaseCenter = (StreakBack + StreakFront) * 0.5f;
	const float NewCenter = (Back + Front) * 0.5f - Traveled;
	StreakMesh->SetRelativeLocation(StreakBaseLocation + FVector(NewCenter - BaseCenter, 0.0f, 0.0f));
}

void ARailgunTracer::UpdateBeamEnd()
{
	if (!BeamComponent)
	{
		return;
	}

	const FVector End = GetActorLocation();
	const FVector Value = bBeamEndIsRelative ? (End - BeamStartLocation) : End;

	// エフェクトによって「位置」の型が違うことがあるので、両方の型で渡しておく
	// (合わないほうは無視されるだけ)
	BeamComponent->SetVariablePosition(BeamEndParameterName, Value);
	BeamComponent->SetVariableVec3(BeamEndParameterName, Value);
}

void ARailgunTracer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TrailComponent)
	{
		// 弾から切り離して、その場に残す。
		// Deactivate で新しい粒を出すのをやめるので、残ったエフェクトは自然にフェードして消える
		TrailComponent->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		TrailComponent->Deactivate();
		TrailComponent = nullptr;
	}

	if (BeamComponent)
	{
		// 最後にもう一度、終点を弾の最後の位置に合わせる
		UpdateBeamEnd();

		UWorld* World = GetWorld();
		if (World && BeamLingerTime > 0.0f && EndPlayReason == EEndPlayReason::Destroyed)
		{
			// BeamLingerTime 秒だけ残してから止める
			FPS_RMEffectUtils::StopAfter(World, BeamComponent, BeamLingerTime);

			// 念のため:ずっと残るタイプのエフェクトでも、少したったら確実に消す
			UNiagaraComponent* Beam = BeamComponent;
			FTimerDelegate KillDelegate = FTimerDelegate::CreateWeakLambda(Beam, [Beam]()
			{
				Beam->DestroyComponent();
			});
			FTimerHandle KillHandle;
			World->GetTimerManager().SetTimer(KillHandle, KillDelegate, BeamLingerTime + 1.0f, false);
		}
		else
		{
			BeamComponent->DestroyComponent();
		}
		BeamComponent = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ARailgunTracer::SetTravelDistance(float Distance)
{
	// 時間 = 距離 ÷ 速さ。目標に着くころに消える。
	// SetLifeSpan(0) は「消えない」という意味になってしまうので、最小でも 0.01 秒にする。
	const float TravelTime = FMath::Clamp(Distance / Speed, 0.01f, MaxLifeTime);
	SetLifeSpan(TravelTime);

	TravelDistance = Distance;
	UpdateStreak();
}
