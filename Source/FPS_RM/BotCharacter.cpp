// BotCharacter.cpp

#include "BotCharacter.h"
#include "BotAIController.h"
#include "GameFramework/CharacterMovementComponent.h"

ABotCharacter::ABotCharacter()
{
	// このキャラクターは BotAIController が操作する
	AIControllerClass = ABotAIController::StaticClass();

	// レベルに置いたときも、あとから出したときも、自動で AI が操作を始める
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// AI が向いている方向に、体も向ける
	bUseControllerRotationYaw = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;

	// ボットは歩きの速さを少しおさえる(プレイヤーより少し遅い)
	GetCharacterMovement()->MaxWalkSpeed = 450.0f;

	// 倒されたら 5 秒後に消える
	DestroyDelayAfterDeath = 5.0f;

	// 武器は右手(hand_r の骨)にくっつける
	WeaponAttachSocketName = TEXT("hand_r");

	// ボットは相手チーム(プレイヤーは 0、ボットは 1)
	TeamId = 1;
}
