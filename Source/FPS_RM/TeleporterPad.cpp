// TeleporterPad.cpp

#include "TeleporterPad.h"
#include "FPSCharacterBase.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ArrowComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ATeleporterPad::ATeleporterPad()
{
	PrimaryActorTick.bCanEverTick = false;

	// 待ち時間(光る / 消える)を全員の PC で合わせるため、ネットで送る
	bReplicates = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// 乗ったかを調べる箱(幅 2m・高さ 2m くらい)。キャラクターが入ると HandleBeginOverlap が呼ばれる
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetBoxExtent(FVector(90.0f, 90.0f, 100.0f));
	Trigger->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));

	// 台の見た目:エンジンの円柱をうすくのばす(直径 2m・厚さ 5cm)。当たり判定なし
	PadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PadMesh"));
	PadMesh->SetupAttachment(Root);
	PadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PadMesh->SetRelativeScale3D(FVector(1.8f, 1.8f, 0.05f));
	PadMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 2.5f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		PadMesh->SetStaticMesh(CylinderMesh.Object);
	}

	// 台の光
	PadLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PadLight"));
	PadLight->SetupAttachment(Root);
	PadLight->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));
	PadLight->SetIntensity(3000.0f);
	PadLight->SetAttenuationRadius(500.0f);
	PadLight->SetCastShadows(false);
	PadLight->SetMobility(EComponentMobility::Movable);

	// 着いたときに立つ場所(初期設定は、台の前 2m・高さ 1m)。エディタで動かして決める
	ExitPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("ExitPoint"));
	ExitPoint->SetupAttachment(Root);
	ExitPoint->SetRelativeLocation(FVector(200.0f, 0.0f, 100.0f));
	ExitPoint->ArrowSize = 1.5f;
}

void ATeleporterPad::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATeleporterPad, bOnCooldown);
}

void ATeleporterPad::BeginPlay()
{
	Super::BeginPlay();

	// 片方だけつないであったら、もう片方も自動でつなぐ(行き来できるように)
	if (LinkedPad && !LinkedPad->LinkedPad)
	{
		LinkedPad->LinkedPad = this;
	}

	// 乗ったかどうかは、サーバーだけが調べる
	if (HasAuthority())
	{
		Trigger->OnComponentBeginOverlap.AddDynamic(this, &ATeleporterPad::HandleBeginOverlap);
	}

	RefreshVisuals();
}

FTransform ATeleporterPad::GetExitTransform() const
{
	return ExitPoint ? ExitPoint->GetComponentTransform() : GetActorTransform();
}

// ======================================================================
// 乗ったとき(サーバーだけ)
// ======================================================================

void ATeleporterPad::HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	TryTeleport(OtherActor);
}

bool ATeleporterPad::TryTeleport(AActor* OtherActor)
{
	// 飛ばすのはサーバーだけ。待ち時間中・つながっていない・自分自身につながっている・相手も待ち時間中なら飛ばない
	if (!HasAuthority() || bOnCooldown || !LinkedPad || LinkedPad == this || LinkedPad->bOnCooldown)
	{
		return false;
	}

	// 飛ぶのは、生きているキャラクターだけ
	AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(OtherActor);
	if (!Character || Character->IsDead())
	{
		return false;
	}

	// 念のための安全装置:今だれかを飛ばしている最中なら、ほかのワープ台は飛ばさない
	// (待ち時間を 0 秒にしても、飛んだ先ですぐまた飛ぶ … がくり返されないように)
	static bool bIsTeleportingNow = false;
	if (bIsTeleportingNow)
	{
		return false;
	}
	TGuardValue<bool> TeleportGuard(bIsTeleportingNow, true);   // この関数を出るときに、自動で false に戻る

	// 【大事】飛ばす「前」に、2 つとも待ち時間にする。
	// 飛んだ先がワープ台の箱の中だと、着いた瞬間に「乗った」と判定されて、また飛ぶ → また飛ぶ … と
	// 止まらなくなり、エディタが落ちてしまう(スタックオーバーフロー)。先に待ち時間にしておけば、着いた先では飛ばない
	StartCooldown();
	LinkedPad->StartCooldown();

	// つながっているワープ台の矢印の場所へ飛ばす。
	// TeleportTo は「その場所に物があっても、少しずらして入れる」移動(壁の中に入らないように)
	const FTransform Exit = LinkedPad->GetExitTransform();
	const FRotator ExitRotation(0.0f, Exit.Rotator().Yaw, 0.0f);
	if (!Character->TeleportTo(Exit.GetLocation(), ExitRotation))
	{
		// 場所がふさがっていて飛べなかった:待ち時間を取り消して、元に戻す
		for (ATeleporterPad* Pad : { this, LinkedPad.Get() })
		{
			Pad->GetWorldTimerManager().ClearTimer(Pad->CooldownTimerHandle);
			Pad->bOnCooldown = false;
			Pad->RefreshVisuals();
			Pad->OnReadyChanged(true);
		}
		return false;
	}

	// 向いている方向も、矢印の向きにする(サーバーで変えて、本人の PC にも送る)
	if (AController* Controller = Character->GetController())
	{
		Controller->SetControlRotation(ExitRotation);
		if (APlayerController* PC = Cast<APlayerController>(Controller))
		{
			PC->ClientSetRotation(ExitRotation);
		}
	}

	MulticastTeleported(Character);
	return true;
}

void ATeleporterPad::StartCooldown()
{
	if (!HasAuthority() || CooldownTime <= 0.0f)
	{
		return;
	}

	bOnCooldown = true;
	RefreshVisuals();   // サーバーでは OnRep が呼ばれないので、自分で見た目を変える
	OnReadyChanged(false);
	GetWorldTimerManager().SetTimer(CooldownTimerHandle, this, &ATeleporterPad::EndCooldown, CooldownTime, false);
}

void ATeleporterPad::EndCooldown()
{
	bOnCooldown = false;
	RefreshVisuals();
	OnReadyChanged(true);

	// 待ち時間のあいだに台の上に立っていた人がいたら、その人を飛ばす
	// (もう箱の中にいるので、「入った」ときの呼び出しは来ないため)
	TArray<AActor*> Overlapping;
	Trigger->GetOverlappingActors(Overlapping, AFPSCharacterBase::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		if (TryTeleport(Actor))
		{
			break;   // 1 人飛ばしたら、また待ち時間になる
		}
	}
}

void ATeleporterPad::OnRep_OnCooldown()
{
	RefreshVisuals();
	OnReadyChanged(!bOnCooldown);
}

void ATeleporterPad::MulticastTeleported_Implementation(AActor* TeleportedActor)
{
	OnTeleported(TeleportedActor);
}

void ATeleporterPad::RefreshVisuals()
{
	// 使えるときは光る。待ち時間中は光を消す
	if (PadLight)
	{
		PadLight->SetLightColor(ReadyColor);
		PadLight->SetVisibility(!bOnCooldown);
	}
}
