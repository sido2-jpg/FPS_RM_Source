// AirstrikeArea.cpp

#include "AirstrikeArea.h"
#include "AirstrikeBomb.h"
#include "WeaponBase.h"
#include "Components/BoxComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"
#include "Engine/World.h"

AAirstrikeArea::AAirstrikeArea()
{
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	SetRootComponent(Area);
	Area->SetBoxExtent(FVector(5000.0f, 5000.0f, 3000.0f));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetHiddenInGame(true);
	Area->SetLineThickness(30.0f);
	Area->ShapeColor = FColor(255, 80, 40);
}

float AAirstrikeArea::GetMapSideLength() const
{
	const FVector Extent = Area->GetScaledBoxExtent();
	return 2.0f * FMath::Max(Extent.X, Extent.Y);
}

float AAirstrikeArea::GetTopZ() const
{
	return Area->GetComponentLocation().Z + Area->GetScaledBoxExtent().Z;
}

float AAirstrikeArea::GetBottomZ() const
{
	return Area->GetComponentLocation().Z - Area->GetScaledBoxExtent().Z;
}

FVector AAirstrikeArea::MapToWorld(const FVector2D& MapPoint) const
{
	const FVector Center = Area->GetComponentLocation();
	const float Side = GetMapSideLength();
	// 地図は「上が +X・右が +Y」。地図の右へ行くほど Y が大きく、下へ行くほど X が小さい
	const float X = Center.X + (0.5f - MapPoint.Y) * Side;
	const float Y = Center.Y + (MapPoint.X - 0.5f) * Side;
	return FVector(X, Y, GetTopZ());
}

FVector2D AAirstrikeArea::WorldToMap(const FVector& WorldLocation) const
{
	const FVector Center = Area->GetComponentLocation();
	const float Side = FMath::Max(GetMapSideLength(), 1.0f);
	const float U = (WorldLocation.Y - Center.Y) / Side + 0.5f;
	const float V = 0.5f - (WorldLocation.X - Center.X) / Side;
	return FVector2D(U, V);
}

bool AAirstrikeArea::IsInsideXY(const FVector& WorldLocation) const
{
	const FVector Center = Area->GetComponentLocation();
	const FVector Extent = Area->GetScaledBoxExtent();
	return FMath::Abs(WorldLocation.X - Center.X) <= Extent.X
		&& FMath::Abs(WorldLocation.Y - Center.Y) <= Extent.Y;
}

FVector2D AAirstrikeArea::GetRandomMapPoint() const
{
	const FVector Center = Area->GetComponentLocation();
	const FVector Extent = Area->GetScaledBoxExtent();
	const FVector Random(Center.X + FMath::FRandRange(-Extent.X, Extent.X),
		Center.Y + FMath::FRandRange(-Extent.Y, Extent.Y), Center.Z);
	return WorldToMap(Random);
}

bool AAirstrikeArea::FindGround(const FVector2D& MapPoint, FVector& OutGround) const
{
	const FVector Top = MapToWorld(MapPoint);
	if (!IsInsideXY(Top))
	{
		return false;
	}

	const FVector Start = Top + FVector(0.0f, 0.0f, 100.0f);
	const FVector End(Top.X, Top.Y, GetBottomZ() - 100.0f);

	FHitResult Hit;
	// 「動かない物」(地面・山・壁・屋根)にだけ当てる。キャラクター・武器・剣などには当たらない
	const FCollisionObjectQueryParams ObjectTypes(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AirstrikeGround), true, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, ObjectTypes, Params))
	{
		OutGround = Hit.ImpactPoint;
		return true;
	}
	return false;
}

UTextureRenderTarget2D* AAirstrikeArea::CaptureMapImage()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// 絵を入れる入れ物(まだなければ作る)
	if (!MapImage)
	{
		MapImage = UKismetRenderingLibrary::CreateRenderTarget2D(this, MapImageSize, MapImageSize,
			ETextureRenderTargetFormat::RTF_RGBA8, FLinearColor::Black, false);
	}

	// 地図を撮るカメラ(まだなければ作る)
	if (!MapCapture)
	{
		MapCapture = NewObject<USceneCaptureComponent2D>(this, TEXT("MapCapture"));
		MapCapture->RegisterComponent();
	}

	MapCapture->ProjectionType = ECameraProjectionMode::Orthographic;
	MapCapture->OrthoWidth = GetMapSideLength();
	MapCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	MapCapture->TextureTarget = MapImage;
	MapCapture->bAlwaysPersistRenderingState = true;
	MapCapture->bCaptureEveryFrame = true;
	MapCapture->bCaptureOnMovement = false;

	const FVector Center = Area->GetComponentLocation();
	MapCapture->SetWorldLocationAndRotation(FVector(Center.X, Center.Y, GetTopZ() + CaptureHeightAboveTop),
		FRotator(-90.0f, 0.0f, 0.0f));

	if (bHideFogInMap)
	{
		MapCapture->ShowFlags.SetFog(false);
		MapCapture->ShowFlags.SetVolumetricFog(false);
	}

	// キャラクター・武器・爆弾は写さない(相手の場所がわからないように)
	MapCapture->HiddenActors.Reset();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		MapCapture->HiddenActors.Add(*It);
	}
	for (TActorIterator<AWeaponBase> It(World); It; ++It)
	{
		MapCapture->HiddenActors.Add(*It);
	}
	for (TActorIterator<AAirstrikeBomb> It(World); It; ++It)
	{
		MapCapture->HiddenActors.Add(*It);
	}

	MapCapture->CaptureScene();
	return MapImage;
}

void AAirstrikeArea::StopMapCapture()
{
	if (MapCapture)
	{
		MapCapture->bCaptureEveryFrame = false;
	}
}
