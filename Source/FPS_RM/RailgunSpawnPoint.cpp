// RailgunSpawnPoint.cpp

#include "RailgunSpawnPoint.h"
#include "Components/BillboardComponent.h"

ARailgunSpawnPoint::ARailgunSpawnPoint()
{
	// 目印は動かないし、毎フレームの処理もいらない
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// ゲーム中は見えない(エディタでは下のアイコンが見える)
	SetHidden(true);

#if WITH_EDITORONLY_DATA
	// エディタだけで作られるアイコン。パッケージ化したゲームには入らない
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(Root);
		Sprite->SetRelativeLocation(FVector(0.0f, 0.0f, 50.0f));
	}
#endif
}
