// SwordPickup.cpp

#include "SwordPickup.h"
#include "SwordWeapon.h"
#include "FPSCharacterBase.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ASwordPickup::ASwordPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	WeaponClass = ASwordWeapon::StaticClass();
	PickupRange = 250.0f;
	DropHeightAboveFloor = 0.0f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SwordMesh(
		TEXT("/Game/FPS_RM/Weapons/SM_SciFiGreatsword_Aligned.SM_SciFiGreatsword_Aligned"));
	if (SwordMesh.Succeeded())
	{
		DisplayMesh->SetStaticMesh(SwordMesh.Object);
	}

	Glow->SetLightColor(FLinearColor(0.3f, 0.8f, 1.0f));
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
}

void ASwordPickup::BeginPlay()
{
	Super::BeginPlay();

	// 刃の厚み・幅は、拾うと持てる剣(BP_Sword)と同じ数字を使う(数字を 1 か所で決めるため)
	float ThicknessScale = 1.0f;
	float WidthScale = 1.0f;
	if (const ASwordWeapon* SwordDefaults = Cast<ASwordWeapon>(WeaponClass ? WeaponClass->GetDefaultObject() : nullptr))
	{
		ThicknessScale = SwordDefaults->BladeThicknessScale;
		WidthScale = SwordDefaults->BladeWidthScale;
	}
	FitStuckSword(ThicknessScale, WidthScale);
}

void ASwordPickup::FitStuckSword(float ThicknessScale, float WidthScale)
{
	// 剣の先を、少しかたむけた「下」に向ける(この拾い武器の場所 = 地面)
	const FVector TipDirection = FVector::DownVector.RotateAngleAxis(TiltDegrees, FVector::RightVector);
	// にぎる所の割合を「1 - うめる割合」にすると、その点が地面(この拾い武器の場所)に来て、先の BuryRatio がうまる
	ASwordWeapon::FitSwordMesh(DisplayMesh, StuckLength, TipDirection, bFlipSword, SwordRollDegrees, 1.0f - BuryRatio, ThicknessScale, WidthScale);
}

void ASwordPickup::OnGivenTo(AFPSCharacterBase* Character)
{
	if (DuelUsesLeft < 0 || !Character)
	{
		return;
	}
	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(Character->CurrentWeapon))
	{
		Sword->DuelUsesLeft = DuelUsesLeft;
	}
}
