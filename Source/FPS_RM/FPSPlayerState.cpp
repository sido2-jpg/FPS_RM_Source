// FPSPlayerState.cpp

#include "FPSPlayerState.h"
#include "WeaponBase.h"
#include "Net/UnrealNetwork.h"

void AFPSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFPSPlayerState, bIsReady);
	DOREPLIFETIME(AFPSPlayerState, TeamId);
	DOREPLIFETIME(AFPSPlayerState, SelectedWeaponClass);
	DOREPLIFETIME(AFPSPlayerState, bWantsToSkipCountdown);
	DOREPLIFETIME(AFPSPlayerState, bWantsCountdownPause);
	DOREPLIFETIME(AFPSPlayerState, bVotedPlayAgain);
	DOREPLIFETIME(AFPSPlayerState, AirstrikeSlots);
}
