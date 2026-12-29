// FPSPlayerCameraManager.h
// プレイヤーのカメラの位置と向きを、毎フレーム決めるクラス(PlayerController が 1 つずつ持つ)。
//   - ふだん(自分のキャラクターを見ているとき)は、一人称のカメラ
//   - 倒されて、味方を観戦しているときは、味方の肩のうしろから見る三人称のカメラにする
//     (味方の目の位置から見ると、味方の体や銃が画面をふさいでしまうため)

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "FPSPlayerCameraManager.generated.h"

USTRUCT(BlueprintType)
struct FFPSScreenShake {
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Screen Shake", meta = (ClampMin = "0.0"))
	float Strength = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Screen Shake", meta = (ClampMin = "0.0"))
	float Duration = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Screen Shake", meta = (ClampMin = "0.0"))
	float Frequency = 15.0f;

};
struct FActiveScreenShake {
	FFPSScreenShake Shake;
	float Elapsed = 0.0f;
	float Seed = 0.0f;
};

UCLASS()
class FPS_RM_API AFPSPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	/**
	 * true なら、観戦のとき、味方の目の位置から見る(一人称。味方が見ている景色そのもの)。
	 * 味方の体と銃は、観戦している人の画面だけで隠す(目の前をふさがないように)。
	 * false にすると、前の「肩のうしろから見る三人称」にもどる(下の Spectate Distance などを使う)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate")
	bool bFirstPersonSpectate = true;

	/** 一人称の観戦のとき、味方の向きを追いかける速さ(大きいほどぴったり。0 なら追いかけずにぴったり合わせる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float FirstPersonSpectateSmoothSpeed = 20.0f;

	/** 観戦のとき、味方の目の位置から、どれだけうしろにカメラを置くか(cm)(三人称の観戦のとき) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateDistance = 250.0f;

	/** 観戦のとき、カメラをずらす量(Y = 右へ、Z = 上へ。cm)。右肩ごしに見る形になる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate")
	FVector SpectateOffset = FVector(0.0f, 50.0f, 30.0f);

	/** 壁にめりこまないように調べるときの、カメラの大きさ(半径 cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateProbeRadius = 12.0f;

	/**
	 * 観戦カメラが、味方の向きを追いかける速さ。大きいほど早く追いつく(0 なら追いかけずにぴったり合わせる)。
	 * 小さくすると、ゆれは少なくなるが、味方が振り向いたときにカメラが遅れてついてくる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateRotationSmoothSpeed = 8.0f;

	/** 観戦カメラが、味方の位置を追いかける速さ(0 なら追いかけずにぴったり合わせる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateLocationSmoothSpeed = 12.0f;

	/** 壁が離れたときに、カメラが元の距離に戻る速さ(壁に近づいたときは、めりこまないようにすぐ寄る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spectate", meta = (ClampMin = "0.0"))
	float SpectateDistanceReturnSpeed = 5.0f;

	/** 今、自分以外のキャラクターを観戦しているか */
	UFUNCTION(BlueprintPure, Category = "Spectate")
	bool IsSpectatingOther() const;

	/** 今、味方を一人称(味方の目の位置)で観戦しているか(照準を出すかどうかに使う) */
	UFUNCTION(BlueprintPure, Category = "Spectate")
	bool IsSpectatingInFirstPerson() const { return bFirstPersonSpectate && IsSpectatingOther(); }

	// ===== スコープ =====

	/** スコープをどれだけのぞいているか(0 = のぞいていない 〜 1 = のぞききった) */
	UFUNCTION(BlueprintPure, Category = "Scope")
	float GetScopeAlpha() const { return ScopeAlpha; }

	/** 今、画面を「黒い丸のスコープ」にしているか(HUD がこれを見てスコープの絵を出す) */
	UFUNCTION(BlueprintPure, Category = "Scope")
	bool IsScopeOverlayActive() const { return bScopeOverlayActive; }

	/** ズームしていないときの視野の広さ(度)。スコープ感度の計算に使う */
	float GetBaseFOV() const { return BaseFOV; }

	UFUNCTION(BlueprintCallable, Category = "Screen Shake")
	void AddScreenShake(const FFPSScreenShake& Shake);
	UFUNCTION(Exec)
	void FPSShake(float Strength, float Duration, float Frequency);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Screen Shake", meta = (ClampMin = "1"))
	int32 MaxScreenShakes = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Screen Shake", meta = (ClampMin = "0.0"))
	float ScreenShakeRollScale = 0.5f;

protected:
	/** カメラの位置と向きを決めて、明るさをかける(毎フレーム呼ばれる) */
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

	/** カメラの位置と向き・ズームを決める(UpdateViewTarget から呼ぶ。観戦のときは味方の目の位置など) */
	void UpdateViewTargetCamera(FTViewTarget& OutVT, float DeltaTime);

	/** 設定画面の「明るさ」(FPSPlayerController の Brightness)を、この人の画面だけにかける */
	void ApplyBrightness(FTViewTarget& OutVT);

	/** スコープのズームと、黒い丸のスコープのときに銃を隠す処理(MyCharacter が nullptr ならスコープなし) */
	void UpdateScope(class AFPSCharacterBase* MyCharacter, FTViewTarget& OutVT, float DeltaTime);

	/**
	 * 一人称で観戦している味方の体と銃を、この人の画面だけで隠す(Target が nullptr なら、隠したものを全部もどす)。
	 * PlayerController の HiddenActors(この人の画面だけで隠す Actor のリスト)を使うので、ほかの人の画面やサーバーの当たり判定には関係ない
	 */
	void UpdateSpectateHiddenActors(APawn* Target);

	void UpdateScreenShake(FTViewTarget& OutVT, float DeltaTime);

private:
	/** スコープをどれだけのぞいているか(0〜1) */
	float ScopeAlpha = 0.0f;

	/** 黒い丸のスコープを出しているか */
	bool bScopeOverlayActive = false;

	/** ズームしていないときの視野 */
	float BaseFOV = 90.0f;

	/** スコープの処理をしている武器(武器が変わったら、前の武器の見た目を戻すため) */
	TWeakObjectPtr<class AWeaponBase> ScopedWeapon;
	/** 前のフレームで観戦していた相手(相手が変わったら、なめらかにせずにすぐ合わせる) */
	TWeakObjectPtr<AActor> LastSpectateTarget;

	/** 一人称の観戦のために、この人の画面だけで隠している Actor(味方の体と銃) */
	TArray<TWeakObjectPtr<AActor>> SpectateHiddenActors;

	/** なめらかにした向き */
	FRotator SmoothedRotation = FRotator::ZeroRotator;

	/** なめらかにした「味方の目の位置」 */
	FVector SmoothedPivot = FVector::ZeroVector;

	/** カメラの距離の割合(1 = 決めた距離、0.5 = 壁があるので半分まで寄っている) */
	float SmoothedDistanceRatio = 1.0f;

	TArray<FActiveScreenShake> ActiveScreenShakes;
};
