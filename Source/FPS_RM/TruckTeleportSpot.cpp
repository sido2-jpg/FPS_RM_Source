// TruckTeleportSpot.cpp

#include "TruckTeleportSpot.h"
#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"

ATruckTeleportSpot::ATruckTeleportSpot()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(Root);
	Arrow->ArrowColor = FColor(170, 60, 255);
	Arrow->ArrowSize = 1.5f;
	Arrow->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	Arrow->bHiddenInGame = true;
}
