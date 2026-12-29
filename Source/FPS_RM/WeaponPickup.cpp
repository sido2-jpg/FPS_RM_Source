// WeaponPickup.cpp

#include "WeaponPickup.h"
#include "WeaponBase.h"
#include "FPSCharacterBase.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"

AWeaponPickup::AWeaponPickup()
{
	// ふわふわ・くるくる動かすので、毎フレーム Tick を呼ぶ
	PrimaryActorTick.bCanEverTick = true;

	// サーバーで出したら、全員の PC にも出る
	bReplicates = true;

	// 遠く(150m より先)にいる人の PC にも送る。1 個しかないので重くならない。
	// (これがないと、遠くの人には見えなかったり、拾ったあとも残って見えたりする)
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// 武器の見た目(メッシュは Blueprint で入れる)。当たり判定なし(弾も人も通りぬける)
	DisplayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DisplayMesh"));
	DisplayMesh->SetupAttachment(Root);
	DisplayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 赤い光(Apex の赤武器のイメージ)
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Root);
	Glow->SetMobility(EComponentMobility::Movable);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(300.0f);
	Glow->SetAttenuationRadius(500.0f);
	Glow->SetLightColor(FLinearColor(1.0f, 0.15f, 0.1f));
	Glow->SetCastShadows(false);

	// 光の柱(最初はメッシュが空なので出ない)。細く高く(直径 10cm・高さ 20m)
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Root);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	Beam->SetRelativeLocation(FVector(0.0f, 0.0f, 1000.0f));
	Beam->SetRelativeScale3D(FVector(0.1f, 0.1f, 20.0f));
}

void AWeaponPickup::BeginPlay()
{
	Super::BeginPlay();

	// 上下にゆらすときの「まん中」を覚えておく(Blueprint で DisplayMesh を動かしていれば、その位置)
	DisplayBaseLocation = DisplayMesh->GetRelativeLocation();
}

void AWeaponPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// DisplayMesh を、くるくる回して、ふわふわ上下させる

	DisplayMesh->AddLocalRotation(FRotator(0.0f, RotationSpeed*DeltaSeconds, 0.0f));
	RunningTime += DeltaSeconds;
	const float Offset = (FMath::Sin(RunningTime/BobPeriod*UE_TWO_PI)*BobHeight);
	DisplayMesh->SetRelativeLocation(DisplayBaseLocation + FVector(0.0f, 0.0f, Offset));
}

bool AWeaponPickup::CanBePickedUpBy(const AFPSCharacterBase* Character) const
{
	// もう拾われて消えるところ / 武器が入っていない / キャラクターがいない・倒れている → 拾えない
	if (!IsValid(this) || IsActorBeingDestroyed() || !WeaponClass || !IsValid(Character) || Character->IsDead())
	{
		return false;
	}

	// 近いか(高さもふくめた、まっすぐの距離)
	return FVector::Dist(Character->GetActorLocation(), GetActorLocation()) <= PickupRange;
}

bool AWeaponPickup::GiveTo(AFPSCharacterBase* Character)
{
	// 拾わせるのはサーバーだけ(クライアントが勝手に武器を持てないように)
	if (!HasAuthority() || !CanBePickedUpBy(Character))
	{
		return false;
	}

	// 今の武器を消して、この武器を持たせる(EquipWeapon の中でサーバーが武器を作り直す)
	Character->EquipWeapon(WeaponClass);
	OnGivenTo(Character);

	// 拾われたので消える(全員の PC からも消える)
	Destroy();
	return true;
}

FText AWeaponPickup::GetPromptText() const
{
	if (!PromptText.IsEmpty())
	{
		return PromptText;
	}
	// 例:「[E] レールガンを拾う」
	const FText WeaponDisplayName = AWeaponBase::GetDisplayNameOfClass(WeaponClass);
	return FText::FromString(FString::Printf(TEXT("[E] %sを拾う"), *WeaponDisplayName.ToString()));
}
