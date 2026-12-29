
// FPSRoundGameMode.cpp

#include "FPSRoundGameMode.h"
#include "FPSRoundGameState.h"
#include "FPSPlayerState.h"
#include "FPSCharacterBase.h"
#include "BotCharacter.h"
#include "WeaponBase.h"
#include "WeaponPickup.h"
#include "RailgunSpawnPoint.h"
#include "AirstrikeBomb.h"
#include "AirstrikeArea.h"
#include "SwordPickup.h"
#include "SwordWeapon.h"
#include "SwordSpawnPoint.h"
#include "TruckTeleportSpot.h"
#include "HealthComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/NetConnection.h"
#include "Engine/LatentActionManager.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// チームの数(チーム0 と チーム1)。GameState のスコアも 2 チームぶん
	constexpr int32 NumTeams = 2;

	// マップの読みこみが終わったかを調べる間隔(秒)
	constexpr float MapLoadCheckInterval = 0.2f;

	/** 「マップ(レベル)のパス」と「画面に出す名前」から、マップのリストの 1 行を作る */
	FRoundMapInfo MakeMapInfo(const TCHAR* LevelPath, const TCHAR* DisplayName)
	{
		FRoundMapInfo Info;
		Info.Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(LevelPath));
		Info.DisplayName = FText::FromString(DisplayName);
		return Info;
	}
}

AFPSRoundGameMode::AFPSRoundGameMode()
{
	// この GameMode では、状態の入れ物として FPSRoundGameState と FPSPlayerState を使う
	GameStateClass = AFPSRoundGameState::StaticClass();
	PlayerStateClass = AFPSPlayerState::StaticClass();

	// マップのリストの初期値(BP_FirstPersonGameMode の詳細パネルで、増やしたり名前を変えたりできる)
	// (本物のリストは BP に入っている)
	MapRotation.Add(MakeMapInfo(TEXT("/Game/FPS_RM/Maps/L_Map1.L_Map1"), TEXT("火星")));
	MapRotation.Add(MakeMapInfo(TEXT("/Game/FPS_RM/Maps/L_Map3.L_Map3"), TEXT("NEO新宿")));
	MapRotation.Add(MakeMapInfo(TEXT("/Game/FPS_RM/Maps/L_Map4.L_Map4"), TEXT("NEO西新宿")));

	// 空爆の爆弾の初期値(BP の詳細パネルで、BP の爆弾に差しかえられる)
	AirstrikeBombClass = AAirstrikeBomb::StaticClass();

	SwordPickupClass = ASwordPickup::StaticClass();
}

AFPSRoundGameState* AFPSRoundGameMode::GetRoundGameState() const
{
	return GetGameState<AFPSRoundGameState>();
}

void AFPSRoundGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// 起動オプションに「?TeamSize=2」があれば、その数を使う(なければ詳細パネルで決めた数のまま)
	TeamSize = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("TeamSize"), TeamSize), 1, 8);
	UE_LOG(LogTemp, Log, TEXT("FPSRoundGameMode: %d対%d で始めます"), TeamSize, TeamSize);
}

void AFPSRoundGameMode::StartPlay()
{
	Super::StartPlay();

	// 最初は準備画面(全員が準備OK を押すまで待つ)
	ApplyRulesToGameState();
	if (AFPSRoundGameState* RoundState = GetRoundGameState())
	{
		RoundState->SetPhase(ERoundPhase::WaitingToStart, 0.0f);
	}

	// マップの切りかえを使うなら、今どのマップが読みこまれているかを調べる
	if (IsMapRotationEnabled())
	{
		CurrentMapIndex = FindInitiallyLoadedMapIndex();
		if (CurrentMapIndex != INDEX_NONE)
		{
			UpdateMapNameOnGameState(CurrentMapIndex);

			// パッケージ版では、マップが見える前にプレイヤーが出てしまう。
			// 立つ場所(Player Start)がまだないので、何もない所(0, 0, 0)に出て、準備画面のあいだずっと落ちてしまう。
			// エディタの PIE では、マップが先に読みこまれているので起きない
			const ULevelStreaming* StartLevel = GetMapStreamingLevel(CurrentMapIndex);
			if (StartLevel && !StartLevel->IsLevelVisible())
			{
				BeginMapChange(CurrentMapIndex, true);
			}
		}
		else
		{
			// 最初から読みこむマップが 1 つもない → リストの最初のマップを読みこんでから、準備画面にする
			UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: 最初から読みこむマップがないので、リストの最初のマップを読みこみます"));
			for (int32 i = 0; i < MapRotation.Num(); ++i)
			{
				if (GetMapStreamingLevel(i))
				{
					BeginMapChange(i, true);
					break;
				}
			}
		}
	}
}

void AFPSRoundGameMode::ApplyRulesToGameState()
{
	if (AFPSRoundGameState* RoundState = GetRoundGameState())
	{
		RoundState->RoundsToWin = RoundsToWin;
		RoundState->bOvertimeWinByTwo = bOvertimeWinByTwo;
		RoundState->SuddenDeathScore = SuddenDeathScore;
		RoundState->TeamSize = TeamSize;
		RoundState->AirstrikeDelayRange = AirstrikeDelayRange;

		// 選べる武器のリストも書き写す(空の欄は入れない)
		RoundState->SelectableWeapons.Reset();
		for (const TSubclassOf<AWeaponBase>& Weapon : SelectableWeapons)
		{
			if (Weapon)
			{
				RoundState->SelectableWeapons.Add(Weapon);
			}
		}
	}
}

// ========== プレイヤーの出入り ==========

int32 AFPSRoundGameMode::GetMaxPlayerCount() const
{
	// 例:2対2 → 2 × 2 = 4 人、5対5 → 10 人
	return TeamSize * NumTeams;
}

void AFPSRoundGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);

	// ほかの理由で、もう断ることが決まっていれば、そのまま
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	// 満員なら断る(ErrorMessage に何か入れると、その人は入れない)
	if (IsServerFull(ErrorMessage))
	{
		UE_LOG(LogTemp, Log, TEXT("FPSRoundGameMode: %s から入ろうとしましたが、%s"), *Address, *ErrorMessage);
	}
}

APlayerController* AFPSRoundGameMode::Login(UPlayer* NewPlayer, ENetRole InRemoteRole, const FString& Portal,
	const FString& Options, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	// 本当に入る直前に、もう一度だけ調べる(このときは、先に入った人がちゃんと数に入っている)。
	// nullptr を返すと、その人は入れない
	if (IsServerFull(ErrorMessage))
	{
		UE_LOG(LogTemp, Log, TEXT("FPSRoundGameMode: 入る直前に満員になっていたので断りました:%s"), *ErrorMessage);
		return nullptr;
	}
	return Super::Login(NewPlayer, InRemoteRole, Portal, Options, UniqueId, ErrorMessage);
}

bool AFPSRoundGameMode::IsServerFull(FString& OutMessage)
{
	if (bLimitPlayersToTeamSize && GetNumPlayers() >= GetMaxPlayerCount())
	{
		OutMessage = FString::Printf(TEXT("満員です(%d対%d、%d 人まで)"), TeamSize, TeamSize, GetMaxPlayerCount());
		return true;
	}
	return false;
}

void AFPSRoundGameMode::PostLogin(APlayerController* NewPlayer)
{
	// 人数が少ないほうのチームに入れる(Super::PostLogin の中でキャラクターが出現するので、その前に決める)
	int32 Team0Count = 0;
	int32 Team1Count = 0;
	for (const TPair<TWeakObjectPtr<AController>, int32>& Pair : PlayerTeams)
	{
		if (Pair.Key.IsValid())
		{
			(Pair.Value == 0 ? Team0Count : Team1Count)++;
		}
	}
	const int32 NewTeam = (Team0Count <= Team1Count) ? 0 : 1;
	PlayerTeams.Add(NewPlayer, NewTeam);

	// PlayerState にもチーム番号を入れる(全員の PC に送られる。HUD の勝ち負け表示に使う)
	if (AFPSPlayerState* FPSState = NewPlayer->GetPlayerState<AFPSPlayerState>())
	{
		FPSState->TeamId = NewTeam;
	}

	Super::PostLogin(NewPlayer);

	// 試合の途中で入ってきたら、準備画面からやり直す
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (RoundState && RoundState->Phase != ERoundPhase::WaitingToStart)
	{
		ReturnToLobby();
	}
}

void AFPSRoundGameMode::Logout(AController* Exiting)
{
	PlayerTeams.Remove(Exiting);
	Super::Logout(Exiting);

	// リザルト画面の途中で誰かが「やめる」を押して抜けたときは、すぐ準備画面にしない。
	// 残っている人が全員「もう一度遊ぶ」を押していれば準備画面へ(抜けた処理が終わってから調べる)
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (RoundState && RoundState->Phase == ERoundPhase::MatchOver)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AFPSRoundGameMode::CheckPlayAgainVotes);
		return;
	}

	// 誰かが抜けたら、準備画面からやり直す(抜けた処理が終わってから)
	GetWorldTimerManager().SetTimerForNextTick(this, &AFPSRoundGameMode::ReturnToLobby);
}

int32 AFPSRoundGameMode::GetTeamForController(const AController* Controller) const
{
	const int32* Team = PlayerTeams.Find(const_cast<AController*>(Controller));
	return Team ? *Team : 0;
}

int32 AFPSRoundGameMode::CountPlayersInTeam(int32 TeamId) const
{
	int32 Count = 0;
	for (const TPair<TWeakObjectPtr<AController>, int32>& Pair : PlayerTeams)
	{
		if (Pair.Key.IsValid() && Pair.Value == TeamId)
		{
			Count++;
		}
	}
	return Count;
}

// ========== プレイヤーの名前 ==========

FString AFPSRoundGameMode::SanitizePlayerName(const FString& InName)
{
	// 改行・タブなどの「見えない文字」はスペースにする(キルログの行がくずれないように)
	FString Clean;
	Clean.Reserve(InName.Len());
	for (const TCHAR Ch : InName)
	{
		Clean.AppendChar(FChar::IsControl(Ch) ? TEXT(' ') : Ch);
	}

	// 前後の空白を消して、長すぎたらうしろを切る
	Clean.TrimStartAndEndInline();
	if (Clean.Len() > MaxPlayerNameLength)
	{
		Clean = Clean.Left(MaxPlayerNameLength);
		Clean.TrimEndInline();
	}
	return Clean;
}

void AFPSRoundGameMode::ChangeName(AController* Controller, const FString& NewName, bool bNameChange)
{
	// ここはサーバーで動く(クライアントから届いた名前は、ここで必ず整える。ズルや変な文字を防ぐ)
	FString BaseName = SanitizePlayerName(NewName);
	if (!Controller || BaseName.IsEmpty())
	{
		return;   // 空の名前には変えない(今の名前のまま)
	}

	// ほかの人と同じ名前なら、うしろに「2」「3」…を付ける(大文字・小文字はちがっても同じとみなす)
	auto IsUsedByOther = [this, Controller](const FString& Candidate)
	{
		if (const AGameStateBase* State = GameState)
		{
			for (const APlayerState* Other : State->PlayerArray)
			{
				if (Other && Other != Controller->PlayerState && Other->GetPlayerName().Equals(Candidate, ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}
		return false;
	};

	FString FinalName = BaseName;
	for (int32 Number = 2; IsUsedByOther(FinalName) && Number < 100; ++Number)
	{
		const FString Suffix = FString::Printf(TEXT(" %d"), Number);
		// 数字を付けても上限をこえないように、名前の方を短くする
		FString Shortened = BaseName.Left(MaxPlayerNameLength - Suffix.Len());
		Shortened.TrimEndInline();
		FinalName = Shortened + Suffix;
	}

	// 親クラス(AGameModeBase)が PlayerState の名前を変える → 全員の PC に送られる
	Super::ChangeName(Controller, FinalName, bNameChange);
}

// ========== 味方への攻撃 ==========

int32 AFPSRoundGameMode::GetTeamOfActor(const AActor* Actor)
{
	if (!Actor)
	{
		return -1;
	}

	// キャラクターなら、そのチーム番号
	if (const AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(Actor))
	{
		return Character->TeamId;
	}

	// コントローラーなら、操作しているキャラクター → PlayerState の順に調べる
	if (const AController* Controller = Cast<AController>(Actor))
	{
		if (const AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(Controller->GetPawn()))
		{
			return Character->TeamId;
		}
		if (const AFPSPlayerState* FPSState = Controller->GetPlayerState<AFPSPlayerState>())
		{
			return FPSState->TeamId;
		}
		return -1;
	}

	// 空爆の爆弾なら、落とした人のチーム
	if (const AAirstrikeBomb* Bomb = Cast<AAirstrikeBomb>(Actor))
	{
		return Bomb->CallerTeamId;
	}

	// 武器や弾なら、持ち主(Owner)のチーム
	const AActor* Owner = Actor->GetOwner();
	if (Owner && Owner != Actor)
	{
		return GetTeamOfActor(Owner);
	}
	return -1;   // 的(BP_Target)など、チームのないもの
}

bool AFPSRoundGameMode::CanDamage(const AActor* Attacker, const AActor* Victim) const
{
	// 決闘:無敵の人にはダメージなし。決闘の舞台の中と外では、おたがいにダメージなし
	if (const AFPSCharacterBase* VictimCharacter = Cast<AFPSCharacterBase>(Victim))
	{
		if (VictimCharacter->IsInvulnerable())
		{
			return false;
		}
		const AFPSCharacterBase* AttackerCharacter = FindCharacterOfActor(Attacker);
		const bool bAttackerInDuel = AttackerCharacter && AttackerCharacter->IsInDuel();
		if (bAttackerInDuel != VictimCharacter->IsInDuel())
		{
			return false;
		}
	}

	// 空爆は、Friendly Fire が ON でも、落とした人の味方と自分にはダメージなし
	if (const AAirstrikeBomb* Bomb = Cast<AAirstrikeBomb>(Attacker))
	{
		const int32 VictimTeam = GetTeamOfActor(Victim);
		return Bomb->CallerTeamId < 0 || VictimTeam < 0 || VictimTeam != Bomb->CallerTeamId;
	}

	// 味方への攻撃あり / 攻撃した人が分からない / 自分で自分 のときは、いつもどおりダメージあり
	if (bFriendlyFire || !Attacker || !Victim || Attacker == Victim)
	{
		return true;
	}

	const int32 AttackerTeam = GetTeamOfActor(Attacker);
	const int32 VictimTeam = GetTeamOfActor(Victim);

	// どちらかにチームがなければダメージあり。同じチームならダメージなし
	return AttackerTeam < 0 || VictimTeam < 0 || AttackerTeam != VictimTeam;
}

// ========== 出現地点 ==========

void AFPSRoundGameMode::FindPlayerStartsWithTag(FName Tag, TArray<AActor*>& OutStarts) const
{
	// マップの切りかえを使っているときは、「今のマップ」の中の Player Start だけを使う
	// (ほかのマップがまだ読みこまれたままでも、そっちに出てしまわないように)
	const ULevel* MapLevel = GetCurrentMapLevel();

	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag == Tag && (!MapLevel || It->GetLevel() == MapLevel))
		{
			OutStarts.Add(*It);
		}
	}
}

bool AFPSRoundGameMode::IsStartOccupied(const AActor* Start) const
{
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		// 消えている途中のキャラクターは数えない(出し直しのときに、古いキャラクターを消してから選ぶため)
		if (!IsValid(*It) || It->IsActorBeingDestroyed())
		{
			continue;
		}
		if (FVector::Dist(It->GetActorLocation(), Start->GetActorLocation()) < StartOccupiedRadius)
		{
			return true;
		}
	}
	return false;
}

AActor* AFPSRoundGameMode::ChooseStartForTeam(int32 TeamId) const
{
	// チーム0 は PlayerStartTag、チーム1 は Team1PlayerStartTag と BotStartTag の Player Start から出る。
	// マップの後半(bSidesSwapped)は、チーム0 と チーム1 の出る側を入れかえる(攻守交代)
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	const bool bSwapped = RoundState && RoundState->bSidesSwapped;
	const int32 SideTeam = bSwapped ? (TeamId == 0 ? 1 : 0) : TeamId;

	TArray<AActor*> Starts;
	if (SideTeam == 1)
	{
		FindPlayerStartsWithTag(Team1PlayerStartTag, Starts);
		FindPlayerStartsWithTag(BotStartTag, Starts);
	}
	if (Starts.Num() == 0)
	{
		FindPlayerStartsWithTag(PlayerStartTag, Starts);
	}
	if (Starts.Num() == 0)
	{
		return nullptr;
	}

	// まだ誰もいない Player Start を集める
	TArray<AActor*> FreeStarts;
	for (AActor* Start : Starts)
	{
		if (!IsStartOccupied(Start))
		{
			FreeStarts.Add(Start);
		}
	}

	// 空いている場所があればそこから、全部うまっていれば(Player Start が足りない)どこかから選ぶ
	const TArray<AActor*>& Candidates = (FreeStarts.Num() > 0) ? FreeStarts : Starts;
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}

AActor* AFPSRoundGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (AActor* Start = ChooseStartForTeam(GetTeamForController(Player)))
	{
		return Start;
	}

	// タグの付いた Player Start がなければ、いつもの選び方にまかせる
	return Super::ChoosePlayerStart_Implementation(Player);
}

void AFPSRoundGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);

	// 出現したキャラクターに、そのプレイヤーのチーム番号を入れる
	if (NewPlayer)
	{
		if (AFPSCharacterBase* NewCharacter = Cast<AFPSCharacterBase>(NewPlayer->GetPawn()))
		{
			NewCharacter->TeamId = GetTeamForController(NewPlayer);

			// 前のラウンドで選んだ武器があれば、それを持たせる(選んでいなければ、キャラクターの Weapon Class のまま)
			const AFPSPlayerState* FPSState = NewPlayer->GetPlayerState<AFPSPlayerState>();
			if (FPSState && IsSelectableWeapon(FPSState->SelectedWeaponClass))
			{
				NewCharacter->EquipWeapon(FPSState->SelectedWeaponClass);
			}
		}
	}
}

// ========== もう行けます! ==========

void AFPSRoundGameMode::RequestSkipCountdown(APlayerController* Player)
{
	// 押せるのは「ラウンド開始前のカウントダウン中」だけ
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Player || !RoundState || RoundState->Phase != ERoundPhase::PreRound)
	{
		return;
	}

	AFPSPlayerState* FPSState = Player->GetPlayerState<AFPSPlayerState>();
	if (!FPSState || FPSState->bWantsToSkipCountdown)
	{
		return;   // もう押している
	}
	FPSState->bWantsToSkipCountdown = true;

	// 人間のプレイヤー全員が押したか(ボットは数えない)
	int32 Pressed = 0;
	int32 Total = 0;
	RoundState->GetSkipCountdownCount(Pressed, Total);
	if (Total <= 0 || Pressed < Total)
	{
		return;
	}

	// 全員押した → 残りが Skip Countdown Time 秒より長ければ、その秒数まで縮める
	FTimerManager& TimerManager = GetWorldTimerManager();
	const float Remaining = TimerManager.GetTimerRemaining(PhaseTimerHandle);
	if (Remaining > SkipCountdownTime)
	{
		TimerManager.SetTimer(PhaseTimerHandle, this, &AFPSRoundGameMode::OnPreRoundFinished, FMath::Max(SkipCountdownTime, 0.01f), false);

		// 画面のカウントダウンの表示も合わせる(フェーズはそのまま。終わる時刻だけ変える)
		RoundState->PhaseEndServerTime = RoundState->GetServerWorldTimeSeconds() + SkipCountdownTime;

		// 一時停止中なら、縮めた時間のまま止めておく(SetTimer で動き出してしまうので、もう一度止める)
		if (RoundState->bCountdownPaused)
		{
			TimerManager.PauseTimer(PhaseTimerHandle);
			RoundState->PausedTimeRemaining = SkipCountdownTime;
		}
	}
}

// ========== カウントダウンの停止(「感度変更を開くと止まる」から「停止ボタン」に変更) ==========

void AFPSRoundGameMode::SetPlayerCountdownPause(APlayerController* Player, bool bPause)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Player || !RoundState)
	{
		return;
	}

	// 止められるのはラウンド開始前だけ(解除は、いつでも受け付ける)
	if (bPause && RoundState->Phase != ERoundPhase::PreRound)
	{
		return;
	}

	// その人の分だけ変える(ほかの人が止めた分は、その人しか解除できない)
	if (AFPSPlayerState* FPSState = Player->GetPlayerState<AFPSPlayerState>())
	{
		FPSState->bWantsCountdownPause = bPause;
	}
	UpdateCountdownPause();
}

void AFPSRoundGameMode::UpdateCountdownPause()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || RoundState->Phase != ERoundPhase::PreRound)
	{
		return;
	}

	// 「カウントダウン停止」を押している人がいるか
	bool bAnyoneAdjusting = false;
	for (const APlayerState* State : RoundState->PlayerArray)
	{
		const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State);
		if (FPSState && FPSState->bWantsCountdownPause)
		{
			bAnyoneAdjusting = true;
			break;
		}
	}

	FTimerManager& TimerManager = GetWorldTimerManager();
	if (bAnyoneAdjusting && !RoundState->bCountdownPaused && TimerManager.IsTimerActive(PhaseTimerHandle))
	{
		// --- 一時停止:タイマーを止めて、残り時間を覚えておく ---
		RoundState->PausedTimeRemaining = TimerManager.GetTimerRemaining(PhaseTimerHandle);
		TimerManager.PauseTimer(PhaseTimerHandle);
		RoundState->bCountdownPaused = true;
	}
	else if (!bAnyoneAdjusting && RoundState->bCountdownPaused)
	{
		// --- 再開:止めたときの残り時間から、また数え始める ---
		TimerManager.UnPauseTimer(PhaseTimerHandle);
		RoundState->PhaseEndServerTime = RoundState->GetServerWorldTimeSeconds() + RoundState->PausedTimeRemaining;
		RoundState->bCountdownPaused = false;
	}
}

// ========== 武器を選ぶ ==========

bool AFPSRoundGameMode::IsSelectableWeapon(TSubclassOf<AWeaponBase> WeaponClass) const
{
	return WeaponClass && SelectableWeapons.Contains(WeaponClass);
}

void AFPSRoundGameMode::SelectWeapon(APlayerController* Player, int32 WeaponIndex)
{
	// 選べるのは「ラウンド開始前のカウントダウン中」だけ。
	// クライアントから届いたお願いなので、番号がリストの中かどうかも、サーバーで必ず確かめる(ズル防止)
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Player || !RoundState || RoundState->Phase != ERoundPhase::PreRound)
	{
		return;
	}
	if (!SelectableWeapons.IsValidIndex(WeaponIndex) || !SelectableWeapons[WeaponIndex])
	{
		return;
	}

	const TSubclassOf<AWeaponBase> NewWeaponClass = SelectableWeapons[WeaponIndex];

	// 選んだ武器を覚えておく(次のラウンドもこの武器になる。全員の PC にも送られる)
	if (AFPSPlayerState* FPSState = Player->GetPlayerState<AFPSPlayerState>())
	{
		FPSState->SelectedWeaponClass = NewWeaponClass;
	}

	// 今のキャラクターの武器を、その場で持ちかえる
	if (AFPSCharacterBase* PlayerCharacter = Cast<AFPSCharacterBase>(Player->GetPawn()))
	{
		if (!PlayerCharacter->IsDead())
		{
			PlayerCharacter->EquipWeapon(NewWeaponClass);
		}
	}
}

// ========== 準備画面 ==========

void AFPSRoundGameMode::SetPlayerReady(APlayerController* Player, bool bReady)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Player || !RoundState || RoundState->Phase != ERoundPhase::WaitingToStart)
	{
		return;
	}

	if (AFPSPlayerState* FPSState = Player->GetPlayerState<AFPSPlayerState>())
	{
		FPSState->bIsReady = bReady;
	}
	CheckAllPlayersReady();
}

void AFPSRoundGameMode::CheckAllPlayersReady()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || RoundState->Phase != ERoundPhase::WaitingToStart)
	{
		return;
	}

	// 全員(人間のプレイヤー)が準備OK か調べる
	int32 PlayerCount = 0;
	for (APlayerState* State : RoundState->PlayerArray)
	{
		const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State);
		if (!FPSState || FPSState->IsABot())
		{
			continue;
		}
		PlayerCount++;
		if (!FPSState->bIsReady)
		{
			return;   // まだ押していない人がいる
		}
	}

	if (PlayerCount > 0)
	{
		StartMatch();
	}
}

void AFPSRoundGameMode::ReturnToLobby()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	ResetDuel();

	// マップの切りかえ中なら、読みこみが終わってから準備画面にする
	// (途中でやめると、立つ場所がない状態で出現してしまうため)
	if (bChangingMap)
	{
		bLobbyAfterMapChange = true;
		return;
	}

	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	ClearAirstrikes();

	// 全員の準備OK・カウントダウン停止・「もう一度遊ぶ」をリセット
	for (APlayerState* State : RoundState->PlayerArray)
	{
		if (AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
		{
			FPSState->bIsReady = false;
			FPSState->bWantsCountdownPause = false;
			FPSState->bVotedPlayAgain = false;
			FPSState->AirstrikeSlots = 0;
		}
	}

	ApplyRulesToGameState();
	RoundState->ResetScores();
	RoundState->SetPhase(ERoundPhase::WaitingToStart, 0.0f);

	// 倒れている人も含めて、全員を元気な状態で出し直す(準備画面ではボットは出さない)
	RespawnEveryone(false);
}

// ========== 試合とラウンドの流れ ==========

void AFPSRoundGameMode::StartMatch()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: GameState が FPSRoundGameState ではありません"));
		return;
	}

	ApplyRulesToGameState();
	RoundState->ResetScores();

	// どちらのチームがどちらのスキン(見た目)になるかを、試合ごとにランダムに決める
	RoundState->TeamSkinOffset = FMath::RandRange(0, 1);

	// 戦績(キル・デス・アシスト・ダメージ)を 0 にする
	ResetScoreboard();

	SwordEligibleRoundCount = 0;

	// この試合のマップの順番をランダムに決める
	if (IsMapRotationEnabled())
	{
		ShuffleMapOrder();
	}

	StartNextRound();
}

void AFPSRoundGameMode::StartNextRound()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	// 次のラウンドで使うマップが、今のマップとちがえば、先にマップを切りかえる
	// (切りかえが終わったら、FinishMapChange が StartRound を呼ぶ)
	if (IsMapRotationEnabled())
	{
		const int32 NextMapIndex = GetMapIndexForRound(RoundState->CurrentRound + 1);
		if (NextMapIndex != INDEX_NONE && NextMapIndex != CurrentMapIndex)
		{
			BeginMapChange(NextMapIndex, false);
			return;
		}
	}

	StartRound();
}

void AFPSRoundGameMode::StartRound()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	RoundState->CurrentRound++;

	// マップの後半なら、チームの出る側を入れかえる(全員を出し直す前に決める)
	RoundState->bSidesSwapped = IsSecondHalfRound(RoundState->CurrentRound);
	UpdateMapNameOnGameState(CurrentMapIndex);
	RoundState->bTruckTeleportMap = HasTruckTeleportSpots();

	// 「もう行けます!」と「カウントダウン停止」をリセット(毎ラウンド押し直す)
	for (APlayerState* State : RoundState->PlayerArray)
	{
		if (AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
		{
			FPSState->bWantsToSkipCountdown = false;
			FPSState->bWantsCountdownPause = false;
			FPSState->AirstrikeSlots = 0;
		}
	}

	// アシストの判定用の「受けたダメージ」の記録は、ラウンドごとに新しくする
	DamageTakenThisLife.Reset();

	ClearAirstrikes();
	ResetDuel();

	// 全員をスタート地点に出し直す(前のラウンドの拾い武器も、ここで消える)
	RespawnEveryone(true);

	// 11 ラウンド目からは、35% の確率でレールガンを出す
	RailgunPointUsedThisRound.Reset();
	TrySpawnRailgunPickup();

	// 延長戦では、剣を出す
	TrySpawnSwordPickup();

	// カウントダウン開始。PreRoundTime 秒後に OnPreRoundFinished(空爆のラウンドなら地点を選ぶ時間、ちがえばラウンド中)
	RoundState->SetPhase(ERoundPhase::PreRound, PreRoundTime);
	if (PreRoundTime > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AFPSRoundGameMode::OnPreRoundFinished, PreRoundTime, false);
	}
	else
	{
		OnPreRoundFinished();
	}
}

void AFPSRoundGameMode::OnPreRoundFinished()
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (RoundState && IsAirstrikeRound(RoundState->CurrentRound))
	{
		if (FindAirstrikeArea() && AirstrikeBombClass)
		{
			BeginAirstrikeSelect();
			return;
		}
		UE_LOG(LogTemp, Warning, TEXT("空爆:今のマップに Airstrike Area(空爆の範囲)がないので、空爆はなしにします"));
	}
	BeginRoundPlay();
}

void AFPSRoundGameMode::BeginRoundPlay()
{
	if (AFPSRoundGameState* RoundState = GetRoundGameState())
	{
		RoundState->SetPhase(ERoundPhase::InProgress, 0.0f);
	}

	// 空爆の予約があれば、それぞれ「決めた秒数後」に爆弾を落とすタイマーをかける
	for (const FAirstrikeRequest& Request : AirstrikeRequests)
	{
		FTimerHandle TimerHandle;
		const FTimerDelegate Delegate = FTimerDelegate::CreateWeakLambda(this, [this, Request]() { SpawnAirstrikeBomb(Request); });
		GetWorldTimerManager().SetTimer(TimerHandle, Delegate, FMath::Max(Request.Delay, 0.01f), false);
		AirstrikeTimers.Add(TimerHandle);
		UE_LOG(LogTemp, Log, TEXT("空爆:%s の空爆を %.1f 秒後に落とします(地図 %.2f, %.2f)"),
			*Request.CallerName, Request.Delay, Request.MapPoint.X, Request.MapPoint.Y);
	}
	AirstrikeRequests.Reset();
}

// ========== 予約爆撃(空爆) ==========

int32 AFPSRoundGameMode::GetRoundInMap(int32 Round) const
{
	// 例:6 ラウンドごとなら、ラウンド 1〜6 → 1〜6、7 → 1、9 → 3
	const int32 PerMap = FMath::Max(RoundsPerMap, 1);

	const int32 RoundInMap =(Round-1) % PerMap;

	return RoundInMap + 1;
}

bool AFPSRoundGameMode::IsAirstrikeRound(int32 Round) const
{
	if (!MapRotation.IsValidIndex(CurrentMapIndex) || !MapRotation[CurrentMapIndex].bAirstrike)
	{
		return false;
	}
	return AirstrikeRoundsInMap.Contains(GetRoundInMap(Round));
}

AAirstrikeArea* AFPSRoundGameMode::FindAirstrikeArea() const
{
	const ULevel* MapLevel = GetCurrentMapLevel();
	for (TActorIterator<AAirstrikeArea> It(GetWorld()); It; ++It)
	{
		if (!MapLevel || It->GetLevel() == MapLevel)
		{
			return *It;
		}
	}
	return nullptr;
}

void AFPSRoundGameMode::BeginAirstrikeSelect()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	AAirstrikeArea* Area = FindAirstrikeArea();
	if (!RoundState || !Area)
	{
		BeginRoundPlay();
		return;
	}
	ActiveAirstrikeArea = Area;
	AirstrikeRequests.Reset();

	// チームごとに、だれが何か所決めるかを決める
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		// そのチームの人間のプレイヤー
		TArray<AFPSPlayerState*> Humans;
		for (APlayerState* State : RoundState->PlayerArray)
		{
			AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State);
			if (FPSState && FPSState->TeamId == Team)
			{
				Humans.Add(FPSState);
			}
		}

		// そのチームのボット
		TArray<ABotCharacter*> Bots;
		for (TActorIterator<ABotCharacter> It(GetWorld()); It; ++It)
		{
			if (It->TeamId == Team && !It->IsActorBeingDestroyed())
			{
				Bots.Add(*It);
			}
		}

		if (Humans.Num() > 0)
		{
			// 人間は 1 人 1 か所。ボットの分は、人間が代わりに決める(人間 1 人 + ボット 1 体なら 2 か所)
			for (AFPSPlayerState* Human : Humans)
			{
				Human->AirstrikeSlots = 1;
			}
			for (int32 i = 0; i < Bots.Num(); ++i)
			{
				Humans[i % Humans.Num()]->AirstrikeSlots++;
			}
		}
		else
		{
			// ボットだけのチームは、ランダムに決める
			for (ABotCharacter* Bot : Bots)
			{
				FAirstrikeRequest Request;
				// 地面がある場所が見つかるまで、10 回まで選び直す
				FVector Ground;
				for (int32 Try = 0; Try < 10; ++Try)
				{
					Request.MapPoint = Area->GetRandomMapPoint();
					if (Area->FindGround(Request.MapPoint, Ground))
					{
						break;
					}
				}
				Request.Delay = FMath::FRandRange(AirstrikeDelayRange.X, AirstrikeDelayRange.Y);
				Request.CallerTeamId = Team;
				Request.CallerScoreKey = Bot->BotScoreKey;
				Request.CallerName = Bot->GetPlayerDisplayName();
				Request.CallerController = Bot->GetController();
				AirstrikeRequests.Add(Request);
			}
		}
	}

	RoundState->SetPhase(ERoundPhase::AirstrikeSelect, AirstrikeSelectTime);
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AFPSRoundGameMode::BeginRoundPlay, AirstrikeSelectTime, false);
	UE_LOG(LogTemp, Log, TEXT("空爆:ラウンド %d は空爆のラウンドです。%.0f 秒で地点を選びます"), RoundState->CurrentRound, AirstrikeSelectTime);
}

void AFPSRoundGameMode::SetAirstrikeTargets(APlayerController* Player, const TArray<FVector2D>& MapPoints, const TArray<float>& Delays)
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	const AAirstrikeArea* Area = ActiveAirstrikeArea.Get();
	const AFPSPlayerState* FPSState = Player ? Player->GetPlayerState<AFPSPlayerState>() : nullptr;
	if (!RoundState || RoundState->Phase != ERoundPhase::AirstrikeSelect || !Area || !FPSState)
	{
		return;
	}

	// その人が前に送った分は、全部消す(新しい内容に入れかえる)
	AirstrikeRequests.RemoveAll([Player](const FAirstrikeRequest& Old) { return Old.CallerController.Get() == Player; });

	const int32 Count = FMath::Min3(MapPoints.Num(), Delays.Num(), FPSState->AirstrikeSlots);
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector2D& Point = MapPoints[i];
		if (!(Point.X >= 0.0f && Point.X <= 1.0f && Point.Y >= 0.0f && Point.Y <= 1.0f)
			|| !Area->IsInsideXY(Area->MapToWorld(Point)))
		{
			continue;
		}
		FAirstrikeRequest Request;
		Request.MapPoint = Point;
		Request.Delay = FMath::Clamp(Delays[i], AirstrikeDelayRange.X, AirstrikeDelayRange.Y);
		Request.CallerTeamId = FPSState->TeamId;
		Request.CallerScoreKey = AFPSRoundGameState::GetScoreKeyOfPlayerState(FPSState);
		Request.CallerName = FPSState->GetPlayerName();
		Request.CallerController = Player;
		AirstrikeRequests.Add(Request);
	}
}

void AFPSRoundGameMode::SpawnAirstrikeBomb(const FAirstrikeRequest& Request)
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	const AAirstrikeArea* Area = ActiveAirstrikeArea.Get();
	if (!RoundState || RoundState->Phase != ERoundPhase::InProgress || !Area || !AirstrikeBombClass)
	{
		return;
	}

	FVector Ground;
	if (!Area->FindGround(Request.MapPoint, Ground))
	{
		UE_LOG(LogTemp, Warning, TEXT("空爆:%s が選んだ地点の下に地面がないので、落とせません"), *Request.CallerName);
		return;
	}

	const FTransform SpawnTransform(FRotator::ZeroRotator, Ground);
	AAirstrikeBomb* Bomb = GetWorld()->SpawnActorDeferred<AAirstrikeBomb>(AirstrikeBombClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Bomb)
	{
		return;
	}
	Bomb->CallerTeamId = Request.CallerTeamId;
	Bomb->CallerScoreKey = Request.CallerScoreKey;
	Bomb->CallerName = Request.CallerName;
	Bomb->CallerController = Request.CallerController;
	Bomb->FinishSpawning(SpawnTransform);
	Bomb->StartFall(Ground, RoundState->GetServerWorldTimeSeconds());
	UE_LOG(LogTemp, Log, TEXT("空爆:%s の空爆を落としました(%.0f, %.0f, %.0f)"), *Request.CallerName, Ground.X, Ground.Y, Ground.Z);
}

void AFPSRoundGameMode::ClearAirstrikes()
{
	for (FTimerHandle& TimerHandle : AirstrikeTimers)
	{
		GetWorldTimerManager().ClearTimer(TimerHandle);
	}
	AirstrikeTimers.Reset();
	AirstrikeRequests.Reset();
}

void AFPSRoundGameMode::DestroyAllCharacters()
{
	// 先にリストに集めてから消す(数えながら消すと、数え方がおかしくなるため)
	TArray<AFPSCharacterBase*> OldCharacters;
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		OldCharacters.Add(*It);
	}
	for (AFPSCharacterBase* OldCharacter : OldCharacters)
	{
		OldCharacter->Destroy();
	}
}

void AFPSRoundGameMode::DestroyAllPickups()
{
	// 先にリストに集めてから消す(DestroyAllCharacters と同じ理由)
	TArray<AWeaponPickup*> OldPickups;
	for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
	{
		OldPickups.Add(*It);
	}
	for (AWeaponPickup* OldPickup : OldPickups)
	{
		OldPickup->Destroy();
	}
}

void AFPSRoundGameMode::TrySpawnRailgunPickup()
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RailgunPickupClass || !RoundState || RoundState->CurrentRound < RailgunStartRound)
	{
		return;
	}

	// 確率で決める(FRand は 0 〜 1 のランダムな数。0.35 より小さければ「出る」= 35%)
	const float Roll = FMath::FRand();
	if (Roll >= RailgunSpawnChance)
	{
		UE_LOG(LogTemp, Log, TEXT("レールガン:ラウンド %d は出ない(%.2f >= %.2f)"), RoundState->CurrentRound, Roll, RailgunSpawnChance);
		return;
	}

	// 今のマップの中の目印だけを集める(Player Start と同じ。ほかのマップが読みこまれたままでも、そっちに出ないように)
	const ULevel* MapLevel = GetCurrentMapLevel();
	TArray<ARailgunSpawnPoint*> Points;
	for (TActorIterator<ARailgunSpawnPoint> It(GetWorld()); It; ++It)
	{
		if (!MapLevel || It->GetLevel() == MapLevel)
		{
			Points.Add(*It);
		}
	}
	if (Points.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("レールガン:今のマップに Railgun Spawn Point がないので、出せません"));
		return;
	}

	// 候補からランダムに 1 か所選んで、その少し上に出す
	const ARailgunSpawnPoint* Point = Points[FMath::RandRange(0, Points.Num() - 1)];
	RailgunPointUsedThisRound = const_cast<ARailgunSpawnPoint*>(Point);
	const FVector Location = Point->GetActorLocation() + FVector(0.0f, 0.0f, RailgunSpawnHeight);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetWorld()->SpawnActor<AWeaponPickup>(RailgunPickupClass, Location, Point->GetActorRotation(), SpawnParams);
	UE_LOG(LogTemp, Log, TEXT("レールガン:ラウンド %d に %s に出しました(候補 %d か所)"),
		RoundState->CurrentRound, *Point->GetName(), Points.Num());
}

void AFPSRoundGameMode::TrySpawnSwordPickup()
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!SwordPickupClass || !RoundState)
	{
		return;
	}

	if (!bSwordTestEveryRound)
	{
		const bool bCondition = bSwordOnlyInOvertime
			? (RoundState->IsOvertime() || RoundState->IsSuddenDeath())
			: (RoundState->CurrentRound >= SwordStartRound);
		if (!bCondition)
		{
			return;
		}
		SwordEligibleRoundCount++;
		if ((SwordEligibleRoundCount - 1) % FMath::Max(SwordRoundInterval, 1) != 0)
		{
			UE_LOG(LogTemp, Log, TEXT("剣:ラウンド %d は出す番ではない(条件のラウンドの %d 回目)"), RoundState->CurrentRound, SwordEligibleRoundCount);
			return;
		}
		if (FMath::FRand() >= SwordSpawnChance)
		{
			UE_LOG(LogTemp, Log, TEXT("剣:ラウンド %d は確率で出ない"), RoundState->CurrentRound);
			return;
		}
		if (!bAllowSwordWithRailgun && RailgunPointUsedThisRound.IsValid())
		{
			UE_LOG(LogTemp, Log, TEXT("剣:ラウンド %d はレールガンが出たので、剣は出さない"), RoundState->CurrentRound);
			return;
		}
	}

	// 今のマップの中の、剣の目印を集める(なければ、レールガンの目印を代わりに使う)
	const ULevel* MapLevel = GetCurrentMapLevel();
	TArray<AActor*> Points;
	for (TActorIterator<ASwordSpawnPoint> It(GetWorld()); It; ++It)
	{
		if (!MapLevel || It->GetLevel() == MapLevel)
		{
			Points.Add(*It);
		}
	}
	if (Points.Num() == 0)
	{
		for (TActorIterator<ARailgunSpawnPoint> It(GetWorld()); It; ++It)
		{
			if ((!MapLevel || It->GetLevel() == MapLevel) && *It != RailgunPointUsedThisRound.Get())
			{
				Points.Add(*It);
			}
		}
	}
	if (Points.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("剣:今のマップに Sword Spawn Point(か、ほかの Railgun Spawn Point)がないので、出せません"));
		return;
	}

	const AActor* Point = Points[FMath::RandRange(0, Points.Num() - 1)];
	FVector Ground = Point->GetActorLocation();
	FHitResult Hit;
	const FCollisionObjectQueryParams ObjectTypes(ECC_WorldStatic);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0.0f, 0.0f, 100.0f), Ground - FVector(0.0f, 0.0f, 1000.0f), ObjectTypes))
	{
		Ground = Hit.ImpactPoint;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetWorld()->SpawnActor<AWeaponPickup>(SwordPickupClass, Ground, FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f), SpawnParams);
	UE_LOG(LogTemp, Log, TEXT("剣:ラウンド %d に %s に出しました(候補 %d か所)"), RoundState->CurrentRound, *Point->GetName(), Points.Num());
}

void AFPSRoundGameMode::RespawnEveryone(bool bSpawnBots)
{
	UWorld* World = GetWorld();

	// 1. 今いるキャラクター(倒れているものも含む)と、拾い武器を全部消す
	DestroyAllCharacters();
	DestroyAllPickups();

	// 2. プレイヤーを出し直す(チームに合った Player Start に出てくる。チーム番号は FinishRestartPlayer で入る)
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			RestartPlayer(PC);
		}
	}

	// 3. 人数が足りないチームを、ボットで埋める
	if (!bSpawnBots || !bFillWithBots || !BotClass)
	{
		return;
	}

	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		// 例:2対2 で、このチームの人間が 1 人 → ボットは 1 体
		const int32 MissingCount = TeamSize - CountPlayersInTeam(Team);
		for (int32 i = 0; i < MissingCount; ++i)
		{
			SpawnBotForTeam(Team, i);
		}
	}
}

void AFPSRoundGameMode::SpawnBotForTeam(int32 TeamId, int32 SlotIndex)
{
	const AActor* Start = ChooseStartForTeam(TeamId);
	if (!Start)
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: チーム%d の Player Start がないので、ボットを出せません"), TeamId);
		return;
	}

	const FTransform SpawnTransform(Start->GetActorRotation(), Start->GetActorLocation());

	// SpawnActorDeferred = 「出す準備だけして、まだ動かさない」出し方。
	// 動き始める(BeginPlay)前にチーム番号を入れておけるので、最初から正しい相手を狙える。
	// ほかのキャラクターと重なっていたら、少しずらして出す
	ABotCharacter* Bot = GetWorld()->SpawnActorDeferred<ABotCharacter>(BotClass, SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Bot)
	{
		Bot->TeamId = TeamId;

		// ボットの名前と戦績の Key(毎ラウンド出し直しても、同じチーム・同じ番号なら同じボットとして数える)。
		// 名前の番号は チーム0 のボットから順に BOT 1、BOT 2 …
		const int32 Team0BotCount = FMath::Max(0, TeamSize - CountPlayersInTeam(0));
		const int32 BotNumber = SlotIndex + 1 + (TeamId == 1 ? Team0BotCount : 0);
		Bot->BotDisplayName = FString::Printf(TEXT("BOT %d"), BotNumber);
		Bot->BotScoreKey = -(TeamId * 100 + SlotIndex + 1);
		FindOrAddScoreEntry(Bot->BotScoreKey, Bot->BotDisplayName, TeamId, true);

		// 選べる武器があれば、ボットはその中からランダムに 1 つ選ぶ(出現する前に決めるので、最初からその武器を持つ)
		TArray<TSubclassOf<AWeaponBase>> ValidWeapons;
		for (const TSubclassOf<AWeaponBase>& Weapon : SelectableWeapons)
		{
			if (Weapon)
			{
				ValidWeapons.Add(Weapon);
			}
		}
		if (ValidWeapons.Num() > 0)
		{
			Bot->WeaponClass = ValidWeapons[FMath::RandRange(0, ValidWeapons.Num() - 1)];
		}

		Bot->FinishSpawning(SpawnTransform);   // ここで本当に出現する
	}
}

void AFPSRoundGameMode::OnCharacterDied(AFPSCharacterBase* DeadCharacter, AActor* Killer)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || RoundState->Phase != ERoundPhase::InProgress)
	{
		return;
	}

	CheckDuelFinished(DeadCharacter);

	// 戦績:倒された人に デス +1、倒した人に キル +1、それ以外で 3 割以上ダメージを与えていた人に アシスト +1
	if (DeadCharacter)
	{
		if (FScoreboardEntry* VictimEntry = FindOrAddScoreEntryForCharacter(DeadCharacter))
		{
			VictimEntry->Deaths++;
		}

		const AFPSCharacterBase* KillerCharacter = Cast<AFPSCharacterBase>(Killer);
		const AAirstrikeBomb* KillerBomb = Cast<AAirstrikeBomb>(Killer);
		const int32 KillerKey = GetScoreKeyOfActor(Killer);
		if (KillerCharacter && KillerCharacter != DeadCharacter && KillerCharacter->TeamId != DeadCharacter->TeamId)
		{
			if (FScoreboardEntry* KillerEntry = FindOrAddScoreEntryForCharacter(KillerCharacter))
			{
				KillerEntry->Kills++;
			}
		}
		else if (KillerBomb && KillerBomb->CallerTeamId != DeadCharacter->TeamId)
		{
			if (FScoreboardEntry* KillerEntry = FindOrAddScoreEntry(KillerKey, KillerBomb->CallerName, KillerBomb->CallerTeamId, KillerKey < 0))
			{
				KillerEntry->Kills++;
			}
		}

		const float MaxHealth = DeadCharacter->HealthComponent ? DeadCharacter->HealthComponent->MaxHealth : 200.0f;
		const float AssistDamage = MaxHealth * AssistDamageRatio;
		if (const TMap<int32, float>* DamageBy = DamageTakenThisLife.Find(DeadCharacter))
		{
			for (const TPair<int32, float>& Pair : *DamageBy)
			{
				if (Pair.Key != 0 && Pair.Key != KillerKey && Pair.Value >= AssistDamage)
				{
					if (FScoreboardEntry* AssistEntry = RoundState->Scoreboard.FindByPredicate(
						[&Pair](const FScoreboardEntry& Entry) { return Entry.Key == Pair.Key; }))
					{
						AssistEntry->Assists++;
					}
				}
			}
		}
		DamageTakenThisLife.Remove(DeadCharacter);
	}

	// キルログを全員の画面に出す(誰が・何の武器で・誰を倒したか)
	if (DeadCharacter)
	{
		FKillFeedEntry Entry;
		Entry.VictimName = DeadCharacter->GetPlayerDisplayName();
		Entry.VictimTeam = DeadCharacter->TeamId;
		if (const AFPSCharacterBase* KillerCharacter = Cast<AFPSCharacterBase>(Killer))
		{
			Entry.KillerName = KillerCharacter->GetPlayerDisplayName();
			Entry.KillerTeam = KillerCharacter->TeamId;
			if (KillerCharacter->CurrentWeapon)
			{
				Entry.WeaponName = KillerCharacter->CurrentWeapon->GetDisplayName();
			}
			Entry.bHeadshot = DeadCharacter->WasLastDamageHeadshot();
		}
		else if (const AAirstrikeBomb* KillerBomb = Cast<AAirstrikeBomb>(Killer))
		{
			Entry.KillerName = KillerBomb->CallerName;
			Entry.KillerTeam = KillerBomb->CallerTeamId;
			Entry.WeaponName = AirstrikeKillFeedName;
		}
		RoundState->MulticastKillFeed(Entry);
	}

	// SpectateDelay 秒後に、倒された人のカメラを生きている味方に切りかえる
	// (すぐに切りかえないのは、自分が倒されたことが分かるようにするため)
	FTimerHandle SpectateTimerHandle;
	GetWorldTimerManager().SetTimer(SpectateTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]() { UpdateSpectators(); }),
		FMath::Max(SpectateDelay, 0.01f), false);

	// チームごとの「生き残っている人数」を数える
	TMap<int32, int32> AliveCount;
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		int32& Count = AliveCount.FindOrAdd(It->TeamId);
		if (!It->IsDead())
		{
			Count++;
		}
	}

	// 生き残っているチームを調べる
	int32 TeamsAlive = 0;
	int32 LastAliveTeam = -1;
	for (const TPair<int32, int32>& Pair : AliveCount)
	{
		if (Pair.Value > 0)
		{
			TeamsAlive++;
			LastAliveTeam = Pair.Key;
		}
	}

	if (TeamsAlive == 1)
	{
		// 生き残っているチームが 1 つだけ → そのチームの勝ち
		EndRound(LastAliveTeam);
	}
	else if (TeamsAlive == 0)
	{
		// 全員倒れた → 引き分け
		EndRound(-1);
	}
	// 2 チーム以上残っていれば、ラウンド続行
}

// ========== 観戦 ==========

AFPSCharacterBase* AFPSRoundGameMode::FindAliveTeammate(int32 TeamId, const AActor* Exclude, bool bOutsideDuelOnly) const
{
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		AFPSCharacterBase* Candidate = *It;
		if (Candidate != Exclude && IsValid(Candidate) && !Candidate->IsActorBeingDestroyed()
			&& Candidate->TeamId == TeamId && !Candidate->IsDead())
		{
			if (bOutsideDuelOnly && Candidate->IsInDuel())
			{
				continue;
			}
			// bOutsideDuelOnly が本当で、しかも Candidate が決闘中なら、この人は飛ばして次の人を見る

			return Candidate;
		}
	}
	return nullptr;
}

void AFPSRoundGameMode::SetSpectateTarget(APlayerController* PC, AFPSCharacterBase* NewTarget)
{
	if (!PC || !NewTarget || PC->GetViewTarget() == NewTarget)
	{
		return;
	}
	const AFPSCharacterBase* OldTarget = Cast<AFPSCharacterBase>(PC->GetViewTarget());
	// 決闘の舞台(35km 先)と外のステージをまたぐときは、なめらかに動かすと空を飛んで見えるので、すぐ切りかえる
	const bool bCrossDuel = OldTarget && OldTarget->IsInDuel() != NewTarget->IsInDuel();
	const float BlendTime = bCrossDuel ? 0.0f : SpectateSwitchBlendTime;
	// サーバーで SetViewTarget を呼ぶと、その人の PC にも自動で伝わる
	PC->SetViewTargetWithBlend(NewTarget, BlendTime);
}

void AFPSRoundGameMode::SpectateNextTeammate(APlayerController* PC)
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!PC || !RoundState || (RoundState->Phase != ERoundPhase::InProgress && RoundState->Phase != ERoundPhase::RoundOver))
	{
		return;
	}
	const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(PC->GetPawn());
	if (!MyCharacter || !MyCharacter->IsDead())
	{
		return;
	}
	const int32 MyTeam = GetTeamForController(PC);

	// 生きている味方を全員集める(決闘中の味方もふくむ)
	TArray<AFPSCharacterBase*> Teammates;
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		AFPSCharacterBase* Candidate = *It;
		if (Candidate != MyCharacter && IsValid(Candidate) && !Candidate->IsActorBeingDestroyed()
			&& Candidate->TeamId == MyTeam && !Candidate->IsDead())
		{
			Teammates.Add(Candidate);
		}
	}
	if (Teammates.Num() == 0)
	{
		return;
	}

	// 今見ている味方が、リストの何番目かを調べる(見ていなければ -1)
	const int32 CurrentIndex = Teammates.IndexOfByKey(Cast<AFPSCharacterBase>(PC->GetViewTarget()));
	const int32 NextIndex = (CurrentIndex + 1) % Teammates.Num();
	SetSpectateTarget(PC, Teammates[NextIndex]);
}

void AFPSRoundGameMode::UpdateSpectators(bool bMoveOffDuelists)
{
	// ラウンド中と、ラウンド終了の表示中だけ(準備画面や次のラウンドでは、自分の視点に戻っている)
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || (RoundState->Phase != ERoundPhase::InProgress && RoundState->Phase != ERoundPhase::RoundOver))
	{
		return;
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}

		// 自分のキャラクターが倒されている人だけ
		const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(PC->GetPawn());
		if (!MyCharacter || !MyCharacter->IsDead())
		{
			continue;
		}
		const int32 MyTeam = GetTeamForController(PC);

		// 今見ている味方がまだ生きていれば、そのまま
		const AFPSCharacterBase* Watching = Cast<AFPSCharacterBase>(PC->GetViewTarget());
		if (Watching && Watching != MyCharacter && IsValid(Watching) && !Watching->IsDead() && Watching->TeamId == MyTeam)
		{
			// 決闘が始まったとき:見ていた味方が決闘に引きずりこまれたら、外に味方がいれば、そちらに切りかえる
			// (外にいなければ、そのまま決闘を見る。左クリックで、決闘のほうにもどすこともできる)
			if (bMoveOffDuelists && Watching->IsInDuel())
			{
				SetSpectateTarget(PC, FindAliveTeammate(MyTeam, MyCharacter, true));
			}
			continue;
		}

		// 生きている味方に切りかえる。決闘の外にいる味方を先に選ぶ
		AFPSCharacterBase* Teammate = FindAliveTeammate(MyTeam, MyCharacter, true);
		if (!Teammate)
		{
			Teammate = FindAliveTeammate(MyTeam, MyCharacter, false);
		}
		SetSpectateTarget(PC, Teammate);
	}
}

void AFPSRoundGameMode::EndRound(int32 WinnerTeamId)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	ClearAirstrikes();

	RoundState->LastRoundWinner = WinnerTeamId;
	if (WinnerTeamId >= 0)
	{
		RoundState->AddTeamScore(WinnerTeamId);
	}

	// 試合の勝ちが決まったら試合終了 → リザルト画面(全員が「もう一度遊ぶ」を押すか、MatchOverTime 秒たったら準備画面へ)
	// (11本先取・延長戦・サドンデスの判定は GameState の GetDecidedMatchWinner にまとめてある)
	const int32 DecidedWinner = RoundState->GetDecidedMatchWinner();
	if (DecidedWinner >= 0)
	{
		RoundState->MatchWinner = DecidedWinner;
		DecideMVP();

		// 「もう一度遊ぶ」をリセット
		for (APlayerState* State : RoundState->PlayerArray)
		{
			if (AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
			{
				FPSState->bVotedPlayAgain = false;
			}
		}

		RoundState->SetPhase(ERoundPhase::MatchOver, MatchOverTime);
		GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AFPSRoundGameMode::ReturnToLobby, MatchOverTime, false);
		return;
	}

	// まだなら、少し待って次のラウンドへ(マップを変える番なら、そこで切りかわる)
	RoundState->SetPhase(ERoundPhase::RoundOver, RoundOverTime);
	GetWorldTimerManager().SetTimer(PhaseTimerHandle, this, &AFPSRoundGameMode::StartNextRound, RoundOverTime, false);
}

// ========== マップの切りかえ ==========
//
// マップ(L_Map1、L_Map2 …)は、親のレベル L_Main の「サブレベル」。
// サーバーが LoadStreamLevel / UnloadStreamLevel を呼ぶと、エンジンがつないでいる全員の PC にも
// 「このレベルを読みこんで / 消して」と自動で伝えてくれる(あとから入ってきた人にも伝わる)。
//
// 流れ:BeginMapChange(画面を黒く)→ SwapMapLevels(前のマップを消して、次を読みこむ)
//      → CheckMapChangeFinished(全員の読みこみを待つ)→ FinishMapChange(画面を明るく → ラウンド開始)

ULevelStreaming* AFPSRoundGameMode::GetMapStreamingLevel(int32 MapIndex) const
{
	if (!MapRotation.IsValidIndex(MapIndex) || MapRotation[MapIndex].Level.IsNull())
	{
		return nullptr;
	}
	// 例:「/Game/FPS_RM/Maps/L_Map1」。PIE(エディタでのプレイ)のときの名前のちがいも、GetStreamingLevel が直してくれる
	const FString PackageName = MapRotation[MapIndex].Level.GetLongPackageName();
	return UGameplayStatics::GetStreamingLevel(this, FName(*PackageName));
}

ULevel* AFPSRoundGameMode::GetCurrentMapLevel() const
{
	if (!IsMapRotationEnabled())
	{
		return nullptr;
	}
	const ULevelStreaming* StreamingLevel = GetMapStreamingLevel(CurrentMapIndex);
	return StreamingLevel ? StreamingLevel->GetLoadedLevel() : nullptr;
}

int32 AFPSRoundGameMode::FindInitiallyLoadedMapIndex() const
{
	int32 FoundIndex = INDEX_NONE;
	for (int32 i = 0; i < MapRotation.Num(); ++i)
	{
		const ULevelStreaming* StreamingLevel = GetMapStreamingLevel(i);
		if (StreamingLevel && (StreamingLevel->ShouldBeLoaded() || StreamingLevel->IsLevelLoaded()))
		{
			if (FoundIndex == INDEX_NONE)
			{
				FoundIndex = i;
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: 最初から読みこむマップが 2 つ以上あります。%s を使います(レベルの詳細の Initially Loaded は 1 つだけにしてください)"),
					*MapRotation[FoundIndex].DisplayName.ToString());
			}
		}
	}
	return FoundIndex;
}

void AFPSRoundGameMode::ShuffleMapOrder()
{
	MapOrder.Reset();

	// テスト用:今読みこんでいるマップだけで遊ぶ
	if (bTestLoadedMapOnly)
	{
		if (CurrentMapIndex != INDEX_NONE)
		{
			MapOrder.Add(CurrentMapIndex);
		}
		return;
	}

	// 使えるマップ(L_Main にサブレベルとして入っているもの)だけを集める
	for (int32 i = 0; i < MapRotation.Num(); ++i)
	{
		if (GetMapStreamingLevel(i))
		{
			MapOrder.Add(i);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: Map Rotation の %d 番目(%s)は L_Main のサブレベルに見つからないので使いません"),
				i, *MapRotation[i].DisplayName.ToString());
		}
	}

	// トランプを切るように、順番をランダムに入れかえる(フィッシャー・イェーツのシャッフル)
	for (int32 i = MapOrder.Num() - 1; i > 0; --i)
	{
		const int32 j = FMath::RandRange(0, i);
		MapOrder.Swap(i, j);
	}

	// ログに順番を出す(例:「ネオちゃん → オリンポス」)
	FString OrderText;
	for (const int32 Index : MapOrder)
	{
		OrderText += (OrderText.IsEmpty() ? TEXT("") : TEXT(" → ")) + MapRotation[Index].DisplayName.ToString();
	}
	UE_LOG(LogTemp, Log, TEXT("FPSRoundGameMode: この試合のマップの順番:%s(%d ラウンドごと)"), *OrderText, RoundsPerMap);
}

int32 AFPSRoundGameMode::GetMapIndexForRound(int32 Round) const
{
	if (MapOrder.Num() == 0)
	{
		return CurrentMapIndex;
	}
	// 例:6 ラウンドごとなら、ラウンド 1〜6 → 0 番目、7〜12 → 1 番目 …(全部使ったら最初にもどる)
	const int32 Block = FMath::Max(Round - 1, 0) / FMath::Max(RoundsPerMap, 1);
	return MapOrder[Block % MapOrder.Num()];
}

bool AFPSRoundGameMode::IsSecondHalfRound(int32 Round) const
{
	if (!bSwapSidesAtHalf || Round <= 0)
	{
		return false;   // 準備画面(ラウンド 0)は、いつもの側
	}
	// そのマップの何ラウンド目か(0 から)。6 ラウンドごとなら 0〜5
	const int32 PerMap = FMath::Max(RoundsPerMap, 1);
	const int32 RoundInMap = (Round - 1) % PerMap;

	// 後半かどうか。6 なら 3 以上(= 4・5・6 ラウンド目)が後半
	return RoundInMap >= (PerMap + 1) / 2;
}

void AFPSRoundGameMode::UpdateMapNameOnGameState(int32 MapIndex)
{
	if (AFPSRoundGameState* RoundState = GetRoundGameState())
	{
		RoundState->MapDisplayName = MapRotation.IsValidIndex(MapIndex) ? MapRotation[MapIndex].DisplayName : FText::GetEmpty();
	}
}

void AFPSRoundGameMode::BeginMapChange(int32 NewMapIndex, bool bThenLobby)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || bChangingMap)
	{
		return;
	}

	// 読みこめないマップなら、切りかえずにそのまま進む
	if (!GetMapStreamingLevel(NewMapIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: マップ %d 番目が L_Main のサブレベルに見つからないので、切りかえません"), NewMapIndex);
		if (!bThenLobby)
		{
			StartRound();
		}
		return;
	}

	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	bChangingMap = true;
	bLobbyAfterMapChange = bThenLobby;
	PendingMapIndex = NewMapIndex;

	// 画面のまん中に「次のマップ:○○ 読みこみ中…」
	UpdateMapNameOnGameState(NewMapIndex);
	RoundState->SetPhase(ERoundPhase::ChangingMap, 0.0f);

	// 画面を黒くしてから、マップを入れかえる(キャラクターが急に消えるのを見せないため)
	FadeAllCameras(true);
	if (MapFadeTime > 0.0f)
	{
		GetWorldTimerManager().SetTimer(MapChangeTimerHandle, this, &AFPSRoundGameMode::SwapMapLevels, MapFadeTime, false);
	}
	else
	{
		SwapMapLevels();
	}
}

void AFPSRoundGameMode::SwapMapLevels()
{
	// キャラクターを先に消す(床が消えて落ちていかないように)
	DestroyAllCharacters();

	// 次のマップ以外で、読みこまれているマップを消す
	for (int32 i = 0; i < MapRotation.Num(); ++i)
	{
		if (i == PendingMapIndex)
		{
			continue;
		}
		const ULevelStreaming* StreamingLevel = GetMapStreamingLevel(i);
		if (StreamingLevel && (StreamingLevel->ShouldBeLoaded() || StreamingLevel->IsLevelLoaded()))
		{
			// FLatentActionInfo:終わったときに呼ぶ関数はなし(INDEX_NONE)。番号(UUID)は毎回ちがうものにする
			const FLatentActionInfo UnloadInfo(INDEX_NONE, NextStreamingRequestId++, TEXT(""), this);
			UGameplayStatics::UnloadStreamLevel(this, FName(*MapRotation[i].Level.GetLongPackageName()), UnloadInfo, false);
		}
	}

	// 次のマップを読みこむ(読みこんだら表示する。読みこみ中もゲームは止めない)
	const FLatentActionInfo LoadInfo(INDEX_NONE, NextStreamingRequestId++, TEXT(""), this);
	UGameplayStatics::LoadStreamLevel(this, FName(*MapRotation[PendingMapIndex].Level.GetLongPackageName()), true, false, LoadInfo);

	// 0.2 秒ごとに、読みこみ終わったかを調べる
	MapLoadStartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(MapChangeTimerHandle, this, &AFPSRoundGameMode::CheckMapChangeFinished, MapLoadCheckInterval, true);
}

void AFPSRoundGameMode::CheckMapChangeFinished()
{
	// 1. サーバー(ホスト)で、次のマップが読みこまれて表示されたか
	const ULevelStreaming* NewStreamingLevel = GetMapStreamingLevel(PendingMapIndex);
	const ULevel* NewLevel = NewStreamingLevel ? NewStreamingLevel->GetLoadedLevel() : nullptr;
	const bool bServerReady = NewLevel && NewStreamingLevel->IsLevelVisible();

	// 2. 前のマップが消えたか(見えなくなっていれば OK)
	bool bOldMapsHidden = true;
	for (int32 i = 0; i < MapRotation.Num(); ++i)
	{
		const ULevelStreaming* StreamingLevel = (i != PendingMapIndex) ? GetMapStreamingLevel(i) : nullptr;
		if (StreamingLevel && StreamingLevel->IsLevelVisible())
		{
			bOldMapsHidden = false;
		}
	}

	// 3. つないでいる全員の PC でも、次のマップが表示されたか
	const bool bClientsReady = bServerReady && AreAllClientsReadyForLevel(NewLevel);

	if (bServerReady && bOldMapsHidden && bClientsReady)
	{
		FinishMapChange();
		return;
	}

	// 待ちすぎたら、あきらめて進む(読みこみの遅い PC は、あとから追いつく)
	if (GetWorld()->GetTimeSeconds() - MapLoadStartTime > MapLoadTimeout)
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: マップの読みこみを %.0f 秒待ちましたが終わらないので、進みます(サーバー %s / 前のマップを消す %s / 全員の PC %s)"),
			MapLoadTimeout,
			bServerReady ? TEXT("OK") : TEXT("まだ"),
			bOldMapsHidden ? TEXT("OK") : TEXT("まだ"),
			bClientsReady ? TEXT("OK") : TEXT("まだ"));
		FinishMapChange();
	}
}

bool AFPSRoundGameMode::AreAllClientsReadyForLevel(const ULevel* Level) const
{
	if (!Level)
	{
		return false;
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		// ホスト自身(この PC で操作している人)は、サーバーと同じなので調べなくてよい
		if (!PC || PC->IsLocalController())
		{
			continue;
		}

		// クライアントは、マップを表示し終わると「表示しました」とサーバーに知らせてくる。
		// それがもう届いているかを、つながり(NetConnection)にたずねる
		const UNetConnection* Connection = PC->GetNetConnection();
		if (Connection && !Connection->ClientHasInitializedLevel(Level))
		{
			return false;
		}
	}
	return true;
}

void AFPSRoundGameMode::FinishMapChange()
{
	GetWorldTimerManager().ClearTimer(MapChangeTimerHandle);
	bChangingMap = false;
	CurrentMapIndex = PendingMapIndex;
	PendingMapIndex = INDEX_NONE;
	UpdateMapNameOnGameState(CurrentMapIndex);

	// 画面を明るくもどす
	FadeAllCameras(false);

	if (bLobbyAfterMapChange)
	{
		bLobbyAfterMapChange = false;
		ReturnToLobby();
	}
	else
	{
		StartRound();
	}
}

void AFPSRoundGameMode::FadeAllCameras(bool bToBlack)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			// ClientSetCameraFade:その人の PC で、画面をだんだん黒くする / 明るくする
			//   FadeAlpha の X = 始めの濃さ(-1 = 今の濃さから)、Y = 終わりの濃さ(1 = まっ黒、0 = ふつう)
			//   最後の true = 黒くなったら、そのまま黒くしておく
			PC->ClientSetCameraFade(true, FColor::Black, FVector2D(-1.0f, bToBlack ? 1.0f : 0.0f), MapFadeTime, false, bToBlack);
		}
	}
}

// ========== 戦績(キル・デス・アシスト・ダメージ)とリザルト画面 ==========

int32 AFPSRoundGameMode::GetScoreKeyOfActor(const AActor* Actor)
{
	if (!Actor)
	{
		return 0;
	}

	// キャラクター:人間なら PlayerState の PlayerId、ボットならボットの番号
	if (const AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(Actor))
	{
		const APlayerState* State = Character->GetPlayerState();
		if (State && !State->IsABot())
		{
			return AFPSRoundGameState::GetScoreKeyOfPlayerState(State);
		}
		return Character->BotScoreKey;
	}

	// コントローラー:そのプレイヤーの PlayerState
	if (const AController* Controller = Cast<AController>(Actor))
	{
		if (Controller->PlayerState && !Controller->PlayerState->IsABot())
		{
			return AFPSRoundGameState::GetScoreKeyOfPlayerState(Controller->PlayerState);
		}
		return GetScoreKeyOfActor(Controller->GetPawn());
	}

	// 空爆の爆弾:落とした人の Key
	if (const AAirstrikeBomb* Bomb = Cast<AAirstrikeBomb>(Actor))
	{
		return Bomb->CallerScoreKey;
	}
	return 0;
}

void AFPSRoundGameMode::ResetScoreboard()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	RoundState->Scoreboard.Reset();
	RoundState->MVPKey = 0;
	DamageTakenThisLife.Reset();

	// 今いる人間のプレイヤーの行を、先に作っておく(1 回も撃ち合わなくても、0 の行が出るように)。
	// ボットの行は、ボットを出したときに作る
	for (APlayerState* State : RoundState->PlayerArray)
	{
		if (const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
		{
			FindOrAddScoreEntry(AFPSRoundGameState::GetScoreKeyOfPlayerState(FPSState), FPSState->GetPlayerName(), FPSState->TeamId, false);
		}
	}
}

FScoreboardEntry* AFPSRoundGameMode::FindOrAddScoreEntry(int32 Key, const FString& Name, int32 TeamId, bool bIsBot)
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || Key == 0)
	{
		return nullptr;
	}

	FScoreboardEntry* Entry = RoundState->Scoreboard.FindByPredicate([Key](const FScoreboardEntry& E) { return E.Key == Key; });
	if (!Entry)
	{
		FScoreboardEntry NewEntry;
		NewEntry.Key = Key;
		Entry = &RoundState->Scoreboard[RoundState->Scoreboard.Add(NewEntry)];
	}

	// 名前やチームは変わることがあるので、毎回入れ直す
	Entry->Name = Name;
	Entry->TeamId = TeamId;
	Entry->bIsBot = bIsBot;
	return Entry;
}

FScoreboardEntry* AFPSRoundGameMode::FindOrAddScoreEntryForCharacter(const AFPSCharacterBase* Character)
{
	if (!Character)
	{
		return nullptr;
	}
	const APlayerState* State = Character->GetPlayerState();
	const bool bIsBot = !State || State->IsABot();
	return FindOrAddScoreEntry(GetScoreKeyOfActor(Character), Character->GetPlayerDisplayName(), Character->TeamId, bIsBot);
}

void AFPSRoundGameMode::RecordDamage(AFPSCharacterBase* Victim, AActor* Attacker, float Amount)
{
	// 数えるのはラウンド中だけ(味方へのダメージは 0 なので、ここには来ない)
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Victim || !Attacker || Amount <= 0.0f || !RoundState || RoundState->Phase != ERoundPhase::InProgress)
	{
		return;
	}

	const AFPSCharacterBase* AttackerCharacter = Cast<AFPSCharacterBase>(Attacker);
	const AAirstrikeBomb* AttackerBomb = Cast<AAirstrikeBomb>(Attacker);
	if ((!AttackerCharacter && !AttackerBomb) || AttackerCharacter == Victim)
	{
		return;
	}

	// 1. 与えたダメージの合計
	FScoreboardEntry* AttackerEntry = nullptr;
	if (AttackerCharacter)
	{
		AttackerEntry = FindOrAddScoreEntryForCharacter(AttackerCharacter);
	}
	else
	{
		const int32 BombKey = AttackerBomb->CallerScoreKey;
		AttackerEntry = FindOrAddScoreEntry(BombKey, AttackerBomb->CallerName, AttackerBomb->CallerTeamId, BombKey < 0);
	}
	if (AttackerEntry)
	{
		AttackerEntry->Damage += Amount;
	}

	// 2. アシストの判定用に「だれから何ダメージ受けたか」を覚えておく
	const int32 AttackerKey = GetScoreKeyOfActor(Attacker);
	if (AttackerKey != 0)
	{
		DamageTakenThisLife.FindOrAdd(Victim).FindOrAdd(AttackerKey) += Amount;
	}
}

void AFPSRoundGameMode::DecideMVP()
{
	AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState)
	{
		return;
	}

	// 点数(キル × 100 + アシスト × 50 + ダメージ × 0.5)がいちばん高い人。同点ならデスが少ない人
	const FScoreboardEntry* Best = nullptr;
	for (const FScoreboardEntry& Entry : RoundState->Scoreboard)
	{
		if (!Best
			|| Entry.GetMVPScore() > Best->GetMVPScore()
			|| (FMath::IsNearlyEqual(Entry.GetMVPScore(), Best->GetMVPScore()) && Entry.Deaths < Best->Deaths))
		{
			Best = &Entry;
		}
	}
	RoundState->MVPKey = Best ? Best->Key : 0;
}

void AFPSRoundGameMode::VotePlayAgain(APlayerController* Player)
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!Player || !RoundState || RoundState->Phase != ERoundPhase::MatchOver)
	{
		return;
	}

	if (AFPSPlayerState* FPSState = Player->GetPlayerState<AFPSPlayerState>())
	{
		FPSState->bVotedPlayAgain = true;
	}
	CheckPlayAgainVotes();
}

void AFPSRoundGameMode::CheckPlayAgainVotes()
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || RoundState->Phase != ERoundPhase::MatchOver)
	{
		return;
	}

	// 残っている人間のプレイヤー全員が「もう一度遊ぶ」を押していたら、準備画面へ
	int32 Voted = 0;
	int32 Total = 0;
	RoundState->GetPlayAgainCount(Voted, Total);
	if (Total > 0 && Voted >= Total)
	{
		ReturnToLobby();
	}
}

// ========== 剣の決闘 ==========
//
// 流れ:剣の PerformDuel(G キー)→ StartDuel(2 人の元の場所を覚えて、舞台に飛ばす。引きずりこんだ人だけ HP 全回復)
//      → どちらかが倒れる(OnCharacterDied → CheckDuelFinished)→ DuelReturnDelay 秒後に ReturnDuelWinner
//      (勝った人を元の場所に戻して、DuelReturnInvulnerableTime 秒の無敵)
// 舞台は L_Main のサブレベル L_Duel(いつも読みこむ。Tools/Python/build_l_duel.py で作った)。
// 2 人の出る場所は、TargetPoint の印(DuelSpotA / DuelSpotB)で探す。
// 今のマップの中に印があればそこ、なければ L_Duel を使う(FindDuelSpot)

AActor* AFPSRoundGameMode::FindActorWithTag(FName Tag) const
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(Tag))
		{
			return *It;
		}
	}
	return nullptr;
}

AActor* AFPSRoundGameMode::FindDuelSpot(FName Tag) const
{

	const ULevel* MapLevel = GetCurrentMapLevel();
	AActor* Fallback = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) {
		if (!It->ActorHasTag(Tag)) {
			continue;
		}
		if (It->GetLevel() == MapLevel) {
			return *It;
		}
		if (Fallback == nullptr) {
			Fallback = *It;
		}
	}
	return Fallback;
}

const AFPSCharacterBase* AFPSRoundGameMode::FindCharacterOfActor(const AActor* Actor)
{
	// 武器や弾は、持ち主(Owner)をたどるとキャラクターに着く(何回かたどる)
	for (int32 Depth = 0; Actor && Depth < 4; ++Depth)
	{
		if (const AFPSCharacterBase* Character = Cast<AFPSCharacterBase>(Actor))
		{
			return Character;
		}
		if (const AController* Controller = Cast<AController>(Actor))
		{
			return Cast<AFPSCharacterBase>(Controller->GetPawn());
		}
		Actor = Actor->GetOwner();
	}
	return nullptr;
}

bool AFPSRoundGameMode::CanStartDuel(const AFPSCharacterBase* Puller, const AFPSCharacterBase* Target) const
{
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	if (!RoundState || RoundState->Phase != ERoundPhase::InProgress || bDuelActive)
	{
		return false;
	}
	if (!IsValid(Puller) || !IsValid(Target) || Puller == Target || Puller->IsDead() || Target->IsDead()
		|| Puller->IsInDuel() || Target->IsInDuel())
	{
		return false;
	}
	return true;
}

bool AFPSRoundGameMode::BeginDuelIntro(AFPSCharacterBase* Puller, AFPSCharacterBase* Target)
{
	if (bDuelIntroActive || !CanStartDuel(Puller, Target))
	{
		return false;
	}
	if (!FindDuelSpot(DuelSpotTagA) || !FindDuelSpot(DuelSpotTagB))
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: 決闘の舞台の目印(%s / %s)が見つかりません。Tools/Python/build_l_duel.py を実行してください"),
			*DuelSpotTagA.ToString(), *DuelSpotTagB.ToString());
		return false;
	}
	if (DuelIntroTime <= 0.0f)
	{
		return StartDuel(Puller, Target);
	}

	bDuelIntroActive = true;
	DuelIntroPuller = Puller;
	DuelIntroTarget = Target;
	Puller->SetDuelIntroRole(EDuelIntroRole::Puller);
	Target->SetDuelIntroRole(EDuelIntroRole::Target);

	// 2 人(Puller と Target)を、アニメの長さ(DuelIntroTime)+ 1 秒のあいだ、無敵にする
	// (+ 1 秒は、タイマーが少しおくれても、アニメの最後に撃たれないようにするため。舞台へ飛ぶときに FinishDuelIntro が無敵を消す)
	Puller->MakeInvulnerable(DuelIntroTime+1.0f);
	Target->MakeInvulnerable(DuelIntroTime + 1.0f);

	GetWorldTimerManager().SetTimer(DuelIntroTimerHandle, this, &AFPSRoundGameMode::FinishDuelIntro, DuelIntroTime, false);
	return true;
}

void AFPSRoundGameMode::FinishDuelIntro()
{
	AFPSCharacterBase* Puller = DuelIntroPuller.Get();
	AFPSCharacterBase* Target = DuelIntroTarget.Get();
	CancelDuelIntro();
	if (!Puller || !Target)
	{
		return;
	}

	const FVector PullerFrom = Puller->GetActorLocation();
	const FVector TargetFrom = Target->GetActorLocation();
	if (StartDuel(Puller, Target))
	{
		if (ASwordWeapon* Sword = Cast<ASwordWeapon>(Puller->CurrentWeapon))
		{
			Sword->PlayDuelVanishEffect(PullerFrom, TargetFrom);
		}
	}
}

void AFPSRoundGameMode::CancelDuelIntro()
{
	GetWorldTimerManager().ClearTimer(DuelIntroTimerHandle);
	for (const TWeakObjectPtr<AFPSCharacterBase>& Weak : { DuelIntroPuller, DuelIntroTarget })
	{
		if (AFPSCharacterBase* Character = Weak.Get())
		{
			Character->SetDuelIntroRole(EDuelIntroRole::None);
			Character->MakeInvulnerable(0.0f);
		}
	}
	DuelIntroPuller.Reset();
	DuelIntroTarget.Reset();
	bDuelIntroActive = false;
}

bool AFPSRoundGameMode::StartDuel(AFPSCharacterBase* Puller, AFPSCharacterBase* Target)
{
	if (!CanStartDuel(Puller, Target))
	{
		return false;
	}

	AActor* SpotA = FindDuelSpot(DuelSpotTagA);
	AActor* SpotB = FindDuelSpot(DuelSpotTagB);
	if (!SpotA || !SpotB)
	{
		UE_LOG(LogTemp, Warning, TEXT("FPSRoundGameMode: 決闘の舞台の目印(%s / %s)が見つかりません。Tools/Python/build_l_duel.py を実行してください"),
			*DuelSpotTagA.ToString(), *DuelSpotTagB.ToString());
		return false;
	}

	// 2 人の、今いる場所と「見ている向き」を覚えておく(勝った人をここに戻す)
	auto MakeReturnTransform = [](const AFPSCharacterBase* Character)
	{
		FRotator View = Character->GetActorRotation();
		if (const AController* Controller = Character->GetController())
		{
			View = Controller->GetControlRotation();
		}
		return FTransform(View, Character->GetActorLocation());
	};
	DuelReturnA = MakeReturnTransform(Puller);
	DuelReturnB = MakeReturnTransform(Target);

	// 2 人を舞台の目印に飛ばす(撃っている途中・チャージ中のものはやめる)
	auto SendTo = [](AFPSCharacterBase* Character, const AActor* Spot)
	{
		Character->CancelFire();
		const FRotator Facing(0.0f, Spot->GetActorRotation().Yaw, 0.0f);
		Character->TeleportTo(Spot->GetActorLocation(), Facing);
		Character->GetCharacterMovement()->StopMovementImmediately();
		if (APlayerController* PlayerController = Cast<APlayerController>(Character->GetController()))
		{
			PlayerController->ClientSetRotation(Facing);
		}
		else if (AController* Controller = Character->GetController())
		{
			Controller->SetControlRotation(Facing);
		}
		Character->SetInDuel(true);
	};
	SendTo(Puller, SpotA);
	SendTo(Target, SpotB);

	// 引きずりこんだ人だけ、HP を全回復
	if (Puller->HealthComponent)
	{
		Puller->HealthComponent->Heal(Puller->HealthComponent->MaxHealth);
	}

	bDuelActive = true;
	DuelistA = Puller;
	DuelistB = Target;

	// キルログに「○○ 〔決闘へ引きずりこんだ〕 ○○」と出す(全員の画面。2 人がマップから消えたことがわかるように)
	if (AFPSRoundGameState* MutableState = GetRoundGameState())
	{
		FKillFeedEntry Entry;
		Entry.KillerName = Puller->GetPlayerDisplayName();
		Entry.KillerTeam = Puller->TeamId;
		Entry.VictimName = Target->GetPlayerDisplayName();
		Entry.VictimTeam = Target->TeamId;
		Entry.WeaponName = DuelKillFeedName;
		MutableState->MulticastKillFeed(Entry);

		// 決闘の外にいる人の画面に「決闘中:A vs B」を出すために、2 人の名前とチームを GameState に入れる
		MutableState->DuelNameA = Puller->GetPlayerDisplayName();
		MutableState->DuelTeamA = Puller->TeamId;
		MutableState->DuelNameB = Target->GetPlayerDisplayName();
		MutableState->DuelTeamB = Target->TeamId;
	}

	// 観戦している人のカメラを選び直す(引きずりこまれた味方を見ていた人は、外に味方がいれば、そちらに切りかえる)
	UpdateSpectators(true);
	return true;
}

void AFPSRoundGameMode::CheckDuelFinished(AFPSCharacterBase* DeadCharacter)
{
	if (!bDuelActive || !DeadCharacter)
	{
		return;
	}
	if (DeadCharacter != DuelistA.Get() && DeadCharacter != DuelistB.Get())
	{
		return;
	}
	if (GetWorldTimerManager().IsTimerActive(DuelReturnTimerHandle))
	{
		return;
	}

	// 勝った人 = 倒れなかったほう
	TWeakObjectPtr<AFPSCharacterBase> Winner = (DeadCharacter == DuelistA.Get()) ? DuelistB : DuelistA;
	if (!Winner.IsValid() || Winner->IsDead())
	{
		ResetDuel();
		return;
	}
	GetWorldTimerManager().SetTimer(DuelReturnTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this, Winner]() { ReturnDuelWinner(Winner); }),
		FMath::Max(DuelReturnDelay, 0.01f), false);
}

void AFPSRoundGameMode::ReturnDuelWinner(TWeakObjectPtr<AFPSCharacterBase> Winner)
{
	AFPSCharacterBase* WinnerCharacter = Winner.Get();
	const FTransform Back = (WinnerCharacter && WinnerCharacter == DuelistA.Get()) ? DuelReturnA : DuelReturnB;
	ResetDuel();

	if (!WinnerCharacter || WinnerCharacter->IsDead())
	{
		return;
	}

	// 元の場所に戻す。HP はそのまま
	const FRotator View = Back.Rotator();
	const FRotator Facing(0.0f, View.Yaw, 0.0f);
	if (!WinnerCharacter->TeleportTo(Back.GetLocation(), Facing))
	{
		if (const AActor* Start = ChooseStartForTeam(WinnerCharacter->TeamId))
		{
			WinnerCharacter->TeleportTo(Start->GetActorLocation(), FRotator(0.0f, Start->GetActorRotation().Yaw, 0.0f));
		}
	}
	WinnerCharacter->GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* PlayerController = Cast<APlayerController>(WinnerCharacter->GetController()))
	{
		PlayerController->ClientSetRotation(View);
	}
	WinnerCharacter->MakeInvulnerable(DuelReturnInvulnerableTime);
}

void AFPSRoundGameMode::ResetDuel()
{
	CancelDuelIntro();
	GetWorldTimerManager().ClearTimer(DuelReturnTimerHandle);
	if (AFPSCharacterBase* CharacterA = DuelistA.Get())
	{
		CharacterA->SetInDuel(false);
	}
	if (AFPSCharacterBase* CharacterB = DuelistB.Get())
	{
		CharacterB->SetInDuel(false);
	}
	DuelistA.Reset();
	DuelistB.Reset();
	bDuelActive = false;

	if (AFPSRoundGameState* RoundState = GetRoundGameState())
	{
		RoundState->DuelNameA.Reset();
		RoundState->DuelNameB.Reset();
		RoundState->DuelTeamA = -1;
		RoundState->DuelTeamB = -1;
	}
}

// ========== トラックのテレポート ==========

ATruckTeleportSpot* AFPSRoundGameMode::FindTruckTeleportSpot(int32 TeamId) const
{
	// スタート地点(ChooseStartForTeam)と同じ考え方:マップの後半は、チーム0 と チーム1 の側を入れかえる
	const AFPSRoundGameState* RoundState = GetRoundGameState();
	const bool bSwapped = RoundState && RoundState->bSidesSwapped;
	const int32 SideTeam = bSwapped ? (TeamId == 0 ? 1 : 0) : TeamId;

	const ULevel* MapLevel = GetCurrentMapLevel();
	for (TActorIterator<ATruckTeleportSpot> It(GetWorld()); It; ++It)
	{
		if (It->SideTeam == SideTeam && (!MapLevel || It->GetLevel() == MapLevel))
		{
			return *It;
		}
	}
	return nullptr;
}

bool AFPSRoundGameMode::HasTruckTeleportSpots() const
{
	return FindTruckTeleportSpot(0) || FindTruckTeleportSpot(1);
}
