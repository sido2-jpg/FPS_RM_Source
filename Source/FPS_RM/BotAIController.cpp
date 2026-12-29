// BotAIController.cpp

#include "BotAIController.h"
#include "FPSCharacterBase.h"
#include "RailgunWeapon.h"
#include "WeaponBase.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	// 敵が撃ってから、何秒のあいだなら「銃声が聞こえた」ことにするか
	// (Think は 0.2 秒ごとなので、それより少し長くして聞きもらさないようにする)
	constexpr float HearingMemory = 0.5f;
}

ABotAIController::ABotAIController()
{
	// Think はタイマーで呼ぶので、毎フレームの Tick は使わない
	PrimaryActorTick.bCanEverTick = true;
}

void ABotAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 体を操作し始めたら、ThinkInterval 秒ごとに Think を呼ぶ(くり返し)
	GetWorldTimerManager().SetTimer(ThinkTimerHandle, this, &ABotAIController::Think, ThinkInterval, true);
}

void ABotAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimerHandle);
	Super::OnUnPossess();
}

AFPSCharacterBase* ABotAIController::FindVisibleTarget() const
{
	const APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return nullptr;
	}

	AFPSCharacterBase* BestTarget = nullptr;
	float BestDistanceSq = FMath::Square(SightRange);

	// レベルにいる FPSCharacterBase(プレイヤーやほかのボット)を全部調べる
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		AFPSCharacterBase* Candidate = *It;

		// 自分自身と、倒されている相手は無視
		if (Candidate == MyPawn || Candidate->IsDead())
		{
			continue;
		}

		// 同じチーム(味方)は狙わない
		const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(MyPawn);
		if (MyCharacter && Candidate->TeamId == MyCharacter->TeamId)
		{
			continue;
		}

		// 遠すぎる相手は無視(一番近い相手を選ぶ)
		const float DistanceSq = FVector::DistSquared(MyPawn->GetActorLocation(), Candidate->GetActorLocation());
		if (DistanceSq > BestDistanceSq)
		{
			continue;
		}

		// LineOfSightTo:目の位置から相手まで、壁などにさえぎられずに見えるか
		if (!LineOfSightTo(Candidate))
		{
			continue;
		}

		BestTarget = Candidate;
		BestDistanceSq = DistanceSq;
	}

	return BestTarget;
}

bool ABotAIController::IsEnemy(const AFPSCharacterBase* Bot, const AFPSCharacterBase* Other) const
{
	return Bot && Other && Other != Bot && IsValid(Other) && !Other->IsActorBeingDestroyed()
		&& !Other->IsDead() && Other->TeamId != Bot->TeamId
		&& Other->IsInDuel() == Bot->IsInDuel();   // 決闘の舞台の中と外の敵は、相手にしない
}

AFPSCharacterBase* ABotAIController::FindNearestEnemy() const
{
	const AFPSCharacterBase* Bot = Cast<AFPSCharacterBase>(GetPawn());
	if (!Bot)
	{
		return nullptr;
	}

	AFPSCharacterBase* Nearest = nullptr;
	float NearestDistanceSq = TNumericLimits<float>::Max();
	for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
	{
		if (!IsEnemy(Bot, *It))
		{
			continue;
		}
		const float DistanceSq = FVector::DistSquared(Bot->GetActorLocation(), It->GetActorLocation());
		if (DistanceSq < NearestDistanceSq)
		{
			Nearest = *It;
			NearestDistanceSq = DistanceSq;
		}
	}
	return Nearest;
}

void ABotAIController::GatherClues(AFPSCharacterBase* Bot, float Now)
{
	// --- 1. 撃たれた → 撃ってきた相手の場所へ ---
	if (bReactToDamage && Bot->GetLastDamagedTime() > HandledDamageTime)
	{
		HandledDamageTime = Bot->GetLastDamagedTime();
		LastKnownLocation = Bot->GetLastDamageSourceLocation();
		bHasLastKnownLocation = true;
		return;   // 撃たれた手がかりがいちばん大事なので、これを使う
	}

	// --- 2. 近くで敵が撃った(銃声が聞こえた)→ その場所へ ---
	if (HearingRange > 0.0f)
	{
		const AFPSCharacterBase* Heard = nullptr;
		float HeardDistanceSq = FMath::Square(HearingRange);
		for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
		{
			const AFPSCharacterBase* Enemy = *It;
			if (!IsEnemy(Bot, Enemy) || !Enemy->CurrentWeapon)
			{
				continue;
			}
			// ついさっき撃ったか(撃った時刻はサーバーの武器が覚えている。ボットもサーバーで動く)
			if (Now - Enemy->CurrentWeapon->GetLastFireTime() > HearingMemory)
			{
				continue;
			}
			// 聞こえる距離の中で、いちばん近い銃声
			const float DistanceSq = FVector::DistSquared(Bot->GetActorLocation(), Enemy->GetActorLocation());
			if (DistanceSq < HeardDistanceSq)
			{
				Heard = Enemy;
				HeardDistanceSq = DistanceSq;
			}
		}
		if (Heard)
		{
			LastKnownLocation = Heard->GetActorLocation();
			bHasLastKnownLocation = true;
			return;   // 銃声が聞こえたら、足音より銃声を使う
		}
	}

	// --- 3. 近くで敵の足音が聞こえた → その近くへ ---
	// 足音は「地面の上を速く動いている」ときだけ出る(止まる・ゆっくり歩くと聞こえない)。壁ごしでも聞こえる
	if (FootstepHearingRange > 0.0f)
	{
		const AFPSCharacterBase* Heard = nullptr;
		float HeardDistanceSq = FMath::Square(FootstepHearingRange);
		for (TActorIterator<AFPSCharacterBase> It(GetWorld()); It; ++It)
		{
			const AFPSCharacterBase* Enemy = *It;
			if (!IsEnemy(Bot, Enemy) || !Enemy->IsMakingFootstepNoise())
			{
				continue;
			}
			const float DistanceSq = FVector::DistSquared(Bot->GetActorLocation(), Enemy->GetActorLocation());
			if (DistanceSq < HeardDistanceSq)
			{
				Heard = Enemy;
				HeardDistanceSq = DistanceSq;
			}
		}
		if (Heard)
		{
			// 足音だけでは、ぴったりの場所はわからない:少しずらした所へ向かう。
			// ずらす量は FootstepGuessInterval 秒ごとに選び直す(毎回変えると、行ったり来たりしてしまうため)
			if (Now >= NextFootstepGuessTime)
			{
				NextFootstepGuessTime = Now + FootstepGuessInterval;
				const FVector2D Offset = FMath::RandPointInCircle(FootstepLocationError);
				FootstepGuessOffset = FVector(Offset.X, Offset.Y, 0.0f);
			}
			LastKnownLocation = Heard->GetActorLocation() + FootstepGuessOffset;
			bHasLastKnownLocation = true;
		}
	}
}

void ABotAIController::Hunt(AFPSCharacterBase* Bot, float Now)
{
	if (!bHuntWhenIdle || Now < NextHuntTime)
	{
		return;   // まだ選び直す時間ではない(前に決めた目的地へ歩いている)
	}
	NextHuntTime = Now + HuntInterval;

	const AFPSCharacterBase* Enemy = FindNearestEnemy();
	if (!Enemy)
	{
		UE_LOG(LogTemp, Verbose, TEXT("ボット %s:探しに行く敵が見つかりません"), *GetNameSafe(Bot));
		return;
	}

	// 敵の本当の場所から、ランダムに少しずらした所を目的地にする(まっすぐ来ると、ずるく見えるので)
	const FVector2D Offset = FMath::RandPointInCircle(HuntOffsetRadius);
	const FVector Destination = Enemy->GetActorLocation() + FVector(Offset.X, Offset.Y, 0.0f);

	// bProjectDestinationToNavigation = true:目的地を、ボットが歩ける床(ナビメッシュ)の上に合わせる
	const EPathFollowingRequestResult::Type Result =
		MoveToLocation(Destination, 100.0f, true, true, true);

	// ずらした所が歩けない場所(ビルのすき間の上など)だったら、敵の場所そのものへ向かう
	EPathFollowingRequestResult::Type FinalResult = Result;
	if (Result == EPathFollowingRequestResult::Failed)
	{
		FinalResult = MoveToLocation(Enemy->GetActorLocation(), 100.0f, true, true, true);
	}

	// 動作確認用のログ。ふだんは出ない(Verbose)。調べたいときは Log に変える(出力ログで「ボット」と検索すると出る)
	UE_LOG(LogTemp, Verbose, TEXT("ボット %s:探しに行きます。自分 %s → 敵 %s の近く。結果:%s"),
		*GetNameSafe(Bot), *Bot->GetActorLocation().ToString(), *Enemy->GetActorLocation().ToString(),
		FinalResult == EPathFollowingRequestResult::Failed ? TEXT("失敗(道が見つからない)")
		: (FinalResult == EPathFollowingRequestResult::AlreadyAtGoal ? TEXT("もう着いている") : TEXT("歩き始めた")));
}

float ABotAIController::GetCurrentAimError(float FiringSeconds) const
{

	if (AimSettleTime <= 0.0f) {
		return AimErrorDegrees;
	}
	float Percent = FiringSeconds / AimSettleTime;
	if (Percent >= 1.0f) {
		return AimErrorDegrees;
	}
	float Difference = AimErrorStartDegrees - AimErrorDegrees;
	float Reduced = Difference * Percent;
	return AimErrorStartDegrees - Reduced;
}

bool ABotAIController::IsBurstResting(float FiringSeconds) const
{
	if (BurstRestTime <= 0.0f)
	{
		return false;
	}
	const float TimeInCycle = FMath::Fmod(FiringSeconds, BurstFireTime + BurstRestTime);
	return TimeInCycle >= BurstFireTime;
}

void ABotAIController::Think()
{
	AFPSCharacterBase* Bot = Cast<AFPSCharacterBase>(GetPawn());
	if (!Bot || Bot->IsDead())
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	AFPSCharacterBase* Target = FindVisibleTarget();

	if (Target)
	{
		// --- 敵が見えている ---

		// 新しく見つけた敵なら、見つけた時刻を覚える(ここから反応時間をはかる)
		if (CurrentTarget.Get() != Target)
		{
			CurrentTarget = Target;
			TargetSpottedTime = Now;
		}

		LastKnownLocation = Target->GetActorLocation();
		bHasLastKnownLocation = true;

		// 見えているあいだに受けたダメージは、もう気づいていることにする
		// (見失ったあとに、古いダメージの場所へもどらないように)
		HandledDamageTime = Bot->GetLastDamagedTime();

		// 敵の方を向く(SetFocus すると、AI が自動で体と照準を相手に向け続ける)
		SetFocus(Target, EAIFocusPriority::Gameplay);

		// カウントダウン中は、相手を見るだけで、歩かない・撃たない。
		// 反応時間は「ラウンドが始まってから」数えるように、見つけた時刻を今にしておく
		if (Bot->IsMovementLocked())
		{
			StopMovement();
			Bot->StopFire();
			TargetSpottedTime = Now;
			return;
		}

		// 遠ければ近づく。近ければ止まる
		const float Distance = FVector::Dist(Bot->GetActorLocation(), Target->GetActorLocation());
		if (Distance > EngageDistance)
		{
			MoveToActor(Target, EngageDistance * 0.8f);
		}
		else
		{
			StopMovement();
		}

		// 見つけてから ReactionTime 秒たったら撃つ(引き金を引く)。
		// レールガン:チャージ中や撃った直後は、武器のほうで自動的に無視される
		// アサルトライフル:見えているあいだ、引き金を引きっぱなし(連射)
		const float FiringSeconds = Now - TargetSpottedTime - ReactionTime;
		if (FiringSeconds >= 0.0f)
		{
			if (Bot->CurrentWeapon)
			{
				Bot->CurrentWeapon->SpreadDegrees = GetCurrentAimError(FiringSeconds);
			}

			// ふだんのボットはアサルトライフルだけ(拾い武器も拾わない)。
			// テストでレールガンを持たせたとき用:引き金をはなすと「ため」が消えて撃てないので、休ませない
			if (IsBurstResting(FiringSeconds) && !Cast<ARailgunWeapon>(Bot->CurrentWeapon))
			{
				Bot->StopFire();
			}
			else
			{
				Bot->StartFire();
			}
		}
	}
	else
	{
		// --- 敵が見えない ---
		CurrentTarget = nullptr;
		ClearFocus(EAIFocusPriority::Gameplay);

		// 引き金をはなす(連射の武器は、ここで撃つのをやめる)
		Bot->StopFire();

		// 敵が見えないあいだに、減った弾をリロードしておく
		if (Bot->CurrentWeapon && !Bot->CurrentWeapon->HasInfiniteAmmo()
			&& Bot->CurrentWeapon->GetCurrentAmmo() < Bot->CurrentWeapon->MagazineSize)
		{
			Bot->Reload();
		}

		// カウントダウン中は歩かない
		if (Bot->IsMovementLocked())
		{
			StopMovement();
			return;
		}

		// 見えない敵の手がかり(撃たれた・銃声)を集める
		GatherClues(Bot, Now);

		// 手がかりの場所(最後に見た場所・撃たれた方向・銃声)へ向かう。着いたら手がかりは使い終わり
		if (bHasLastKnownLocation)
		{
			// 向かう先を見ながら歩く(撃たれた方向へ振り向く)
			SetFocalPoint(LastKnownLocation, EAIFocusPriority::Gameplay);

			const float DistanceToLastKnown = FVector::Dist(Bot->GetActorLocation(), LastKnownLocation);
			if (DistanceToLastKnown > 150.0f)
			{
				MoveToLocation(LastKnownLocation, 100.0f, true, true, true);
			}
			else
			{
				bHasLastKnownLocation = false;
				ClearFocus(EAIFocusPriority::Gameplay);
				NextHuntTime = 0.0f;   // 手がかりの場所にだれもいなかった → すぐに探しに行く
			}
		}
		else
		{
			// 手がかりが何もない → 敵のいる場所の近くへ探しに行く
			Hunt(Bot, Now);

			// 歩いている向きを見る(横歩き・うしろ歩きで進まないように)
			const FVector Velocity = Bot->GetVelocity();
			if (Velocity.SizeSquared2D() > FMath::Square(100.0f))
			{
				SetFocalPoint(Bot->GetActorLocation() + Velocity.GetSafeNormal2D() * 1000.0f, EAIFocusPriority::Gameplay);
			}
		}
	}
}
