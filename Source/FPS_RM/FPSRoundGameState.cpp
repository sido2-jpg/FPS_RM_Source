// FPSRoundGameState.cpp

#include "FPSRoundGameState.h"
#include "FPSCharacterBase.h"
#include "FPSPlayerState.h"
#include "WeaponBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

AFPSRoundGameState::AFPSRoundGameState()
{
	// チームは 2 つ(チーム0 = プレイヤー側、チーム1 = 相手側)
	TeamScores.Init(0, 2);
}

void AFPSRoundGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// ここに書いた変数が、サーバーから全員に送られる
	DOREPLIFETIME(AFPSRoundGameState, Phase);
	DOREPLIFETIME(AFPSRoundGameState, CurrentRound);
	DOREPLIFETIME(AFPSRoundGameState, TeamScores);
	DOREPLIFETIME(AFPSRoundGameState, RoundsToWin);
	DOREPLIFETIME(AFPSRoundGameState, bOvertimeWinByTwo);
	DOREPLIFETIME(AFPSRoundGameState, SuddenDeathScore);
	DOREPLIFETIME(AFPSRoundGameState, TeamSize);
	DOREPLIFETIME(AFPSRoundGameState, SelectableWeapons);
	DOREPLIFETIME(AFPSRoundGameState, bCountdownPaused);
	DOREPLIFETIME(AFPSRoundGameState, PausedTimeRemaining);
	DOREPLIFETIME(AFPSRoundGameState, LastRoundWinner);
	DOREPLIFETIME(AFPSRoundGameState, MatchWinner);
	DOREPLIFETIME(AFPSRoundGameState, PhaseEndServerTime);
	DOREPLIFETIME(AFPSRoundGameState, MapDisplayName);
	DOREPLIFETIME(AFPSRoundGameState, bSidesSwapped);
	DOREPLIFETIME(AFPSRoundGameState, bTruckTeleportMap);
	DOREPLIFETIME(AFPSRoundGameState, DuelNameA);
	DOREPLIFETIME(AFPSRoundGameState, DuelNameB);
	DOREPLIFETIME(AFPSRoundGameState, DuelTeamA);
	DOREPLIFETIME(AFPSRoundGameState, DuelTeamB);
	DOREPLIFETIME(AFPSRoundGameState, TeamSkinOffset);
	DOREPLIFETIME(AFPSRoundGameState, AirstrikeDelayRange);
	DOREPLIFETIME(AFPSRoundGameState, Scoreboard);
	DOREPLIFETIME(AFPSRoundGameState, MVPKey);
}

void AFPSRoundGameState::GetSkipCountdownCount(int32& Pressed, int32& Total) const
{
	Pressed = 0;
	Total = 0;
	for (const APlayerState* State : PlayerArray)
	{
		if (const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
		{
			Total++;
			if (FPSState->bWantsToSkipCountdown)
			{
				Pressed++;
			}
		}
	}
}

// ========== キルログ ==========

void AFPSRoundGameState::MulticastKillFeed_Implementation(const FKillFeedEntry& Entry)
{
	// ここは全員の PC で動く。HUD に知らせる
	OnKillFeed.Broadcast(Entry);
	OnKillFeedReceived(Entry);
}

// ========== サーバー用 ==========

void AFPSRoundGameState::SetPhase(ERoundPhase NewPhase, float Duration)
{
	Phase = NewPhase;
	PhaseEndServerTime = (Duration > 0.0f) ? GetServerWorldTimeSeconds() + Duration : 0.0f;

	// フェーズが変わったら、一時停止は終わり
	bCountdownPaused = false;
	PausedTimeRemaining = 0.0f;

	// サーバーでは OnRep は自動で呼ばれないので、自分で呼ぶ
	OnRep_Phase();
}

void AFPSRoundGameState::ResetScores()
{
	for (int32& Score : TeamScores)
	{
		Score = 0;
	}
	CurrentRound = 0;
	bSidesSwapped = false;   // 準備画面と1ラウンド目は、いつもの側
	LastRoundWinner = -1;
	MatchWinner = -1;
}

void AFPSRoundGameState::AddTeamScore(int32 TeamId)
{
	if (TeamScores.IsValidIndex(TeamId))
	{
		TeamScores[TeamId]++;
	}
}

void AFPSRoundGameState::OnRep_Phase()
{
	OnPhaseChanged.Broadcast(Phase);
}

// ========== 表示用 ==========

float AFPSRoundGameState::GetPhaseTimeRemaining() const
{
	// 一時停止中は、止めたときの残り時間のまま
	if (bCountdownPaused)
	{
		return PausedTimeRemaining;
	}
	if (PhaseEndServerTime <= 0.0f)
	{
		return 0.0f;
	}
	// GetServerWorldTimeSeconds:サーバーの時計。LAN 対戦でも全員で同じ残り時間になる
	return FMath::Max(0.0f, PhaseEndServerTime - GetServerWorldTimeSeconds());
}

int32 AFPSRoundGameState::GetTeamScore(int32 TeamId) const
{
	return TeamScores.IsValidIndex(TeamId) ? TeamScores[TeamId] : 0;
}

int32 AFPSRoundGameState::GetDecidedMatchWinner() const
{
	const int32 Score0 = GetTeamScore(0);
	const int32 Score1 = GetTeamScore(1);

	// 同点なら、まだ決まっていない
	if (Score0 == Score1)
	{
		return -1;
	}

	const int32 Leader = (Score0 > Score1) ? 0 : 1;      // 勝っているチーム
	const int32 HighScore = FMath::Max(Score0, Score1);  // 勝っているチームの本数
	const int32 LowScore = FMath::Min(Score0, Score1);   // 負けているチームの本数

	// サドンデス:両チームが SuddenDeathScore 本(14本)をこえたあとに差がついた → 1本でもリードしたほうの勝ち
	if (SuddenDeathScore > 0 && LowScore >= SuddenDeathScore)
	{
		return Leader;
	}

	// まだ RoundsToWin 本(11本)に届いていなければ、決まっていない
	if (HighScore < RoundsToWin)
	{
		return -1;
	}

	// 延長戦あり:2本差がついていなければ、まだ続く(例:11対10 は続く、12対10 で勝ち)
	if (bOvertimeWinByTwo && HighScore - LowScore < 2)
	{
		return -1;
	}

	return Leader;
}

bool AFPSRoundGameState::IsSuddenDeath() const
{
	return SuddenDeathScore > 0
		&& GetTeamScore(0) >= SuddenDeathScore
		&& GetTeamScore(1) >= SuddenDeathScore;
}

bool AFPSRoundGameState::IsOvertime() const
{
	// 両チームが「RoundsToWin - 1」本(10対10)以上になったら延長戦
	return bOvertimeWinByTwo
		&& GetTeamScore(0) >= RoundsToWin - 1
		&& GetTeamScore(1) >= RoundsToWin - 1
		&& !IsSuddenDeath();
}

int32 AFPSRoundGameState::GetViewerTeamId(const APlayerController* Viewer) const
{
	if (Viewer)
	{
		// まず PlayerState を見る(2対2 で自分が倒れてキャラクターが消えても、チームが分かる)
		if (const AFPSPlayerState* ViewerState = Viewer->GetPlayerState<AFPSPlayerState>())
		{
			return ViewerState->TeamId;
		}
		if (const AFPSCharacterBase* ViewerCharacter = Cast<AFPSCharacterBase>(Viewer->GetPawn()))
		{
			return ViewerCharacter->TeamId;
		}
	}
	return 0;
}

FText AFPSRoundGameState::GetStatusText(const APlayerController* Viewer) const
{
	const int32 MyTeam = GetViewerTeamId(Viewer);

	switch (Phase)
	{
	case ERoundPhase::WaitingToStart:
	{
		// 準備OK を押した人数を数える
		int32 ReadyCount = 0;
		int32 PlayerCount = 0;
		for (const APlayerState* State : PlayerArray)
		{
			if (const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
			{
				PlayerCount++;
				if (FPSState->bIsReady)
				{
					ReadyCount++;
				}
			}
		}
		// 例:「1対1   マウスの感度が調整できたら、準備OK を押してください (1/2)」
		return FText::FromString(FString::Printf(TEXT("%d対%d   マウスの感度が調整できたら、準備OK を押してください (%d/%d)"),
			TeamSize, TeamSize, ReadyCount, PlayerCount));
	}

	case ERoundPhase::PreRound:
	{
		// 例:「ラウンド 2 開始まで 3」/ 延長戦なら「延長戦   ラウンド 21 開始まで 3」
		FString Prefix;
		if (IsSuddenDeath())
		{
			Prefix = TEXT("サドンデス(次のラウンドで決着)\n");
		}
		else if (IsOvertime())
		{
			Prefix = TEXT("延長戦(2本差で勝利)\n");
		}
		// マップの切りかえを使っていれば、いちばん上にマップの名前(後半なら「攻守交代」も)
		FString MapLine;
		if (!MapDisplayName.IsEmpty())
		{
			MapLine = FString::Printf(TEXT("マップ:%s%s\n"), *MapDisplayName.ToString(),
				bSidesSwapped ? TEXT("(後半・場所を交代)") : TEXT(""));
		}
		// 一時停止中なら、うしろに「(一時停止中)」を付ける
		const FString PausedSuffix = bCountdownPaused
			? FString::Printf(TEXT("  (一時停止中:%s が止めています)"), *GetCountdownPauserNames())
			: FString();
		return FText::FromString(FString::Printf(TEXT("%s%sラウンド %d 開始まで %d%s"),
			*MapLine, *Prefix, CurrentRound, FMath::CeilToInt(GetPhaseTimeRemaining()), *PausedSuffix));
	}

	case ERoundPhase::ChangingMap:
		// 例:「次のマップ:ネオちゃん\n読みこみ中…」
		if (MapDisplayName.IsEmpty())
		{
			return FText::FromString(TEXT("マップを読みこみ中…"));
		}
		return FText::FromString(FString::Printf(TEXT("次のマップ:%s\n読みこみ中…"), *MapDisplayName.ToString()));

	case ERoundPhase::AirstrikeSelect:
		return FText::FromString(FString::Printf(TEXT("空爆の地点を選んでいます… %d"), FMath::CeilToInt(GetPhaseTimeRemaining())));

	case ERoundPhase::InProgress:
		return FText::GetEmpty();   // ラウンド中は何も出さない

	case ERoundPhase::RoundOver:
		if (LastRoundWinner < 0)
		{
			return FText::FromString(TEXT("引き分け"));
		}
		return FText::FromString(LastRoundWinner == MyTeam ? TEXT("ラウンド勝利!") : TEXT("ラウンド敗北…"));

	case ERoundPhase::MatchOver:
		return FText::FromString(MatchWinner == MyTeam ? TEXT("勝利!") : TEXT("敗北…"));

	default:
		return FText::GetEmpty();
	}
}

FText AFPSRoundGameState::GetScoreText(const APlayerController* Viewer) const
{
	const int32 MyTeam = GetViewerTeamId(Viewer);
	const int32 EnemyTeam = (MyTeam == 0) ? 1 : 0;

	// 例:「ROUND 2   自分 1 - 0 相手」
	return FText::FromString(FString::Printf(TEXT("ROUND %d   自分 %d - %d 相手"),
		FMath::Max(CurrentRound, 1), GetTeamScore(MyTeam), GetTeamScore(EnemyTeam)));
}

// ========== カウントダウンの停止・戦績 ==========

FString AFPSRoundGameState::GetCountdownPauserNames() const
{
	FString Names;
	for (const APlayerState* State : PlayerArray)
	{
		const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State);
		if (FPSState && FPSState->bWantsCountdownPause)
		{
			Names += (Names.IsEmpty() ? TEXT("") : TEXT("、")) + FPSState->GetPlayerName();
		}
	}
	return Names;
}

void AFPSRoundGameState::GetSortedTeamEntries(int32 TeamId, TArray<FScoreboardEntry>& OutEntries) const
{
	OutEntries.Reset();
	for (const FScoreboardEntry& Entry : Scoreboard)
	{
		if (Entry.TeamId == TeamId)
		{
			OutEntries.Add(Entry);
		}
	}

	// キルの多い順。同じなら名前順(あいうえお・ABC 順)。名前も同じなら Key の順(どちらが上でもよい)
	OutEntries.Sort([](const FScoreboardEntry& A, const FScoreboardEntry& B)
	{
		if (A.Kills != B.Kills)
		{
			return A.Kills > B.Kills;
		}
		const int32 NameCompare = A.Name.Compare(B.Name, ESearchCase::IgnoreCase);
		if (NameCompare != 0)
		{
			return NameCompare < 0;
		}
		return A.Key < B.Key;
	});
}

const FScoreboardEntry* AFPSRoundGameState::FindScoreboardEntry(int32 Key) const
{
	return Scoreboard.FindByPredicate([Key](const FScoreboardEntry& Entry) { return Entry.Key == Key; });
}

int32 AFPSRoundGameState::GetScoreKeyOfPlayerState(const APlayerState* PlayerState)
{
	// PlayerId は 1 以上の番号(ボットの Key はマイナスにしてあるので、まざらない)
	return PlayerState ? FMath::Max(1, PlayerState->GetPlayerId()) : 0;
}

void AFPSRoundGameState::GetPlayAgainCount(int32& Voted, int32& Total) const
{
	Voted = 0;
	Total = 0;
	for (const APlayerState* State : PlayerArray)
	{
		if (const AFPSPlayerState* FPSState = Cast<AFPSPlayerState>(State))
		{
			Total++;
			if (FPSState->bVotedPlayAgain)
			{
				Voted++;
			}
		}
	}
}
