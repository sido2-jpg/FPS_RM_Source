// SwordSpawnPoint.cpp

#include "SwordSpawnPoint.h"
#include "Components/BillboardComponent.h"

ASwordSpawnPoint::ASwordSpawnPoint()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SetHidden(true);

#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(Root);
		Sprite->SetRelativeLocation(FVector(0.0f, 0.0f, 50.0f));
	}
#endif
}
