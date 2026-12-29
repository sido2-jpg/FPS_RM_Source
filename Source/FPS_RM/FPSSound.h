// FPSSound.h
// 音を鳴らすための共通の部品。
//   - FFPSSound:「どの音を・どのくらいの大きさで・何 m まで聞こえるか」をまとめた設定。
//     武器(銃声・リロード)、キャラクター(足音・着地)、PlayerController(当てた音など)が持っている
//   - 音は何個か入れておくと、毎回ランダムに 1 つ選ぶ。音の高さも毎回少し変える(同じ音のくり返しに聞こえないように)
//   - 「何 m まで聞こえるか」は C++ がその場で設定を作るので、エディタで音の減衰(Attenuation)のファイルを作らなくてよい
//   - 音を入れていなければ、何も鳴らない(エラーにもならない)
//
// 【ネット対戦】
//   音は「見た目」と同じで、それぞれの PC で鳴らす(サーバーから音そのものは送らない)。
//   銃声はマルチキャスト RPC、足音は各 PC で動きを見て鳴らす

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"   // Blueprint から呼べる関数の集まり(UFPSSoundLibrary)を作るため
#include "FPSSound.generated.h"

class USoundBase;
class USoundAttenuation;
class UAudioComponent;
class USceneComponent;

/**
 * 音の種類。設定画面の音量は、この種類ごとに変えられる。
 * 全体の音量(マスターボリューム)は、どの種類にもかかる。
 * 新しい種類(BGM など)を足すときは、ここに 1 行足して、設定画面(UFPSSettingsWidget)にも 1 行足す
 */
UENUM(BlueprintType)
enum class EFPSSoundCategory : uint8
{
	Weapon		UMETA(DisplayName = "銃声"),				// 銃声・リロード・レールガンのチャージ
	Footstep	UMETA(DisplayName = "足音"),				// 足音・着地の音
	Feedback	UMETA(DisplayName = "効果音"),			// 当てた音・倒した音・撃たれた音
	Music		UMETA(DisplayName = "BGM"),				// BGM(まだ使っていない)
	Count		UMETA(Hidden)
};

/** 音 1 種類ぶんの設定 */
USTRUCT(BlueprintType)
struct FFPSSound
{
	GENERATED_BODY()

	/** 音の種類。設定画面の「銃声」「足音」などの音量がかかる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	EFPSSoundCategory Category = EFPSSoundCategory::Weapon;

	/** 鳴らす音(Sound Wave / Sound Cue / MetaSound)。何個か入れると、毎回ランダムに 1 つ選ぶ。空なら鳴らない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	TArray<TObjectPtr<USoundBase>> Sounds;

	/** 音の大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0.0"))
	float Volume = 1.0f;

	/** 音の高さを、毎回この間でランダムにする(1.0 = そのまま。0.95〜1.05 なら少しだけ変わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
	FVector2D PitchRange = FVector2D(0.95, 1.05);

	/** この距離(m)までは、いちばん大きい音で聞こえる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0.0"))
	float FullVolumeDistance = 5.0f;

	/**
	 * この距離(m)より遠いと聞こえない(だんだん小さくなって 0 になる)。
	 * 0 にすると、距離に関係なく同じ大きさ(当てた音など「自分だけに聞こえる音」用)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0.0"))
	float AudibleDistance = 50.0f;

	FFPSSound() = default;

	/** 種類と距離の設定だけ決めて作る(長さは m) */
	FFPSSound(EFPSSoundCategory InCategory, float InFullVolumeDistance, float InAudibleDistance, float InVolume = 1.0f)
		: Category(InCategory), Volume(InVolume), FullVolumeDistance(InFullVolumeDistance), AudibleDistance(InAudibleDistance)
	{
	}

	/** 音が 1 つでも入っているか */
	bool HasSound() const;
};

/** 音を鳴らす関数(どのクラスからでも使える) */
namespace FPSSound
{
	/** その場所で 1 回鳴らす(銃声・足音など)。VolumeScale = さらに何倍の大きさにするか */
	void PlayAtLocation(const UObject* WorldContextObject, const FFPSSound& Sound, const FVector& Location, float VolumeScale = 1.0f);

	/**
	 * 部品(銃口など)にくっつけて鳴らす(リロード・チャージなど、動きについてきてほしい音)。
	 * あとで止められるように、鳴らしている音(Audio Component)を返す。鳴らなければ nullptr
	 */
	UAudioComponent* PlayAttached(const FFPSSound& Sound, USceneComponent* AttachTo, float VolumeScale = 1.0f);

	/** 場所に関係なく、自分の画面だけで鳴らす(当てた音・撃たれた音など) */
	void Play2D(const UObject* WorldContextObject, const FFPSSound& Sound, float VolumeScale = 1.0f);

	/** 鳴らしている音を、少しだけフェードして止める(nullptr でもよい) */
	void Stop(UAudioComponent* AudioComponent, float FadeOutTime = 0.05f);

	// ===== 音量(この PC だけの設定。設定画面で変える。0〜1) =====

	/** 全体の音量(どの種類にもかかる) */
	void SetMasterVolume(float Volume);
	float GetMasterVolume();

	/** 種類ごとの音量 */
	void SetCategoryVolume(EFPSSoundCategory Category, float Volume);
	float GetCategoryVolume(EFPSSoundCategory Category);

	/** 実際にかける大きさ = 全体の音量 × 種類の音量 */
	float GetVolumeScale(EFPSSoundCategory Category);

	/**
	 * 自分の足音・着地の音の大きさ(0〜1。ほかの人の足音を 1 としたとき。初期値 0.5)。
	 * 自分の音は小さめのほうが、相手の足音が聞きやすい(設定画面で変えられる)
	 */
	void SetOwnFootstepVolume(float Volume);
	float GetOwnFootstepVolume();
}

/**
 * Blueprint(ノード)から、このゲームの音のしくみで音を鳴らすための関数の集まり。
 * ふつうの「Play Sound at Location」ノードとちがって、設定画面の音量(全体・銃声など)と、聞こえる距離がかかる。
 * ノードを右クリック →「Play FPS Sound」で探せる
 */
UCLASS()
class FPS_RM_API UFPSSoundLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/** その場所で、音(FFPSSound)を 1 回鳴らす。VolumeScale = さらに何倍の大きさにするか(ふつうは 1) */
	UFUNCTION(BlueprintCallable, Category = "FPS Sound", meta = (WorldContext = "WorldContextObject"))
	static void PlayFPSSoundAtLocation(const UObject* WorldContextObject, const FFPSSound& Sound, FVector Location, float VolumeScale = 1.0f);

	/** 部品(剣など)にくっつけて鳴らす(動いても音がついてくる)。鳴らした音を返す(止めたいときに使う)。鳴らなければ空 */
	UFUNCTION(BlueprintCallable, Category = "FPS Sound")
	static UAudioComponent* PlayFPSSoundAttached(const FFPSSound& Sound, USceneComponent* AttachTo, float VolumeScale = 1.0f);
};
