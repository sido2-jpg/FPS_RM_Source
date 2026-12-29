// BotCharacter.h
// ボットの体。FPSCharacterBase(HP・武器・撃つ)に、
// 「AI(BotAIController)が自動で操作する」という設定を足しただけのクラス。

#pragma once

#include "CoreMinimal.h"
#include "FPSCharacterBase.h"
#include "BotCharacter.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API ABotCharacter : public AFPSCharacterBase
{
	GENERATED_BODY()

public:
	ABotCharacter();
};
