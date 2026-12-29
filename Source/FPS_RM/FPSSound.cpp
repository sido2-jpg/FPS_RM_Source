// FPSSound.cpp

#include "FPSSound.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "UObject/Package.h"

bool FFPSSound::HasSound() const
{
	for (const USoundBase* Sound : Sounds)
	{
		if (Sound)
		{
			return true;
		}
	}
	return false;
}

namespace
{
	/** 入っている音から、ランダムに 1 つ選ぶ(空の欄はとばす) */
	USoundBase* PickSound(const FFPSSound& Settings)
	{
		TArray<USoundBase*, TInlineAllocator<8>> Valid;
		for (USoundBase* Sound : Settings.Sounds)
		{
			if (Sound)
			{
				Valid.Add(Sound);
			}
		}
		return Valid.Num() > 0 ? Valid[FMath::RandRange(0, Valid.Num() - 1)] : nullptr;
	}

	/** 音の高さを、範囲の中からランダムに選ぶ */
	float PickPitch(const FFPSSound& Settings)
	{
		const float MinPitch = FMath::Max(0.1f, FMath::Min(Settings.PitchRange.X, Settings.PitchRange.Y));
		const float MaxPitch = FMath::Max(0.1f, FMath::Max(Settings.PitchRange.X, Settings.PitchRange.Y));
		return FMath::FRandRange(MinPitch, MaxPitch);
	}

	/**
	 * 「何 m まで聞こえるか」の設定(Sound Attenuation)を作る。
	 * 同じ距離の設定は 1 回だけ作って使い回す(AddToRoot = ゲームが終わるまで消さない。数個だけなので軽い)
	 */
	USoundAttenuation* GetAttenuation(float FullVolumeDistance, float AudibleDistance)
	{
		static TMap<FIntPoint, USoundAttenuation*> Cache;

		// m → cm(UE の長さは cm)
		const int32 FullCm = FMath::RoundToInt(FMath::Max(0.0f, FullVolumeDistance) * 100.0f);
		const int32 AudibleCm = FMath::Max(FMath::RoundToInt(AudibleDistance * 100.0f), FullCm + 1);
		const FIntPoint Key(FullCm, AudibleCm);

		if (USoundAttenuation** Found = Cache.Find(Key))
		{
			return *Found;
		}

		USoundAttenuation* Attenuation = NewObject<USoundAttenuation>(GetTransientPackage());
		Attenuation->AddToRoot();

		FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
		Settings.bAttenuate = true;    // 遠いほど小さくする
		Settings.bSpatialize = true;   // 左右・前後から聞こえるようにする(どこで鳴ったかわかる)
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(FullCm, 0.0f, 0.0f);    // この半径の中は、いちばん大きい音
		Settings.FalloffDistance = static_cast<float>(AudibleCm - FullCm);  // そこから、この距離で 0 になる
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::Linear;     // まっすぐ(直線で)小さくなる

		Cache.Add(Key, Attenuation);
		return Attenuation;
	}

	/** 音量(この PC だけ。PlayerController が保存ファイルから読みこんで入れる) */
	float GMasterVolume = 1.0f;
	float GCategoryVolumes[static_cast<int32>(EFPSSoundCategory::Count)] = { 1.0f, 1.0f, 1.0f, 1.0f };

	/** 自分の足音の大きさ(ほかの人の足音を 1 としたとき) */
	float GOwnFootstepVolume = 0.5f;

	/** 画面のない専用サーバーでは鳴らさない */
	bool CanPlay(const UObject* WorldContextObject)
	{
		const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
		return World && World->GetNetMode() != NM_DedicatedServer;
	}
}

namespace FPSSound
{
	void PlayAtLocation(const UObject* WorldContextObject, const FFPSSound& Sound, const FVector& Location, float VolumeScale)
	{
		if (!CanPlay(WorldContextObject))
		{
			return;
		}
		USoundBase* Picked = PickSound(Sound);
		if (!Picked)
		{
			return;
		}

		// 聞こえる距離が 0 なら、どこで鳴っても同じ大きさ
		if (Sound.AudibleDistance <= 0.0f)
		{
			Play2D(WorldContextObject, Sound, VolumeScale);
			return;
		}

		UGameplayStatics::PlaySoundAtLocation(WorldContextObject, Picked, Location, Sound.Volume * VolumeScale * GetVolumeScale(Sound.Category), PickPitch(Sound),
			0.0f, GetAttenuation(Sound.FullVolumeDistance, Sound.AudibleDistance));
	}

	UAudioComponent* PlayAttached(const FFPSSound& Sound, USceneComponent* AttachTo, float VolumeScale)
	{
		if (!AttachTo || !CanPlay(AttachTo))
		{
			return nullptr;
		}
		USoundBase* Picked = PickSound(Sound);
		if (!Picked)
		{
			return nullptr;
		}

		USoundAttenuation* Attenuation = (Sound.AudibleDistance > 0.0f)
			? GetAttenuation(Sound.FullVolumeDistance, Sound.AudibleDistance)
			: nullptr;

		return UGameplayStatics::SpawnSoundAttached(Picked, AttachTo, NAME_None, FVector::ZeroVector,
			EAttachLocation::SnapToTarget,
			true,                            // くっつけた部品が消えたら、音も止める
			Sound.Volume * VolumeScale * GetVolumeScale(Sound.Category), PickPitch(Sound), 0.0f, Attenuation);
	}

	void Play2D(const UObject* WorldContextObject, const FFPSSound& Sound, float VolumeScale)
	{
		if (!CanPlay(WorldContextObject))
		{
			return;
		}
		if (USoundBase* Picked = PickSound(Sound))
		{
			UGameplayStatics::PlaySound2D(WorldContextObject, Picked, Sound.Volume * VolumeScale * GetVolumeScale(Sound.Category), PickPitch(Sound));
		}
	}

	void Stop(UAudioComponent* AudioComponent, float FadeOutTime)
	{
		if (IsValid(AudioComponent) && AudioComponent->IsPlaying())
		{
			AudioComponent->FadeOut(FadeOutTime, 0.0f);
		}
	}
}

// ======================================================================
// 音量(設定画面で変える。この PC だけ)
// ======================================================================

namespace FPSSound
{
	void SetMasterVolume(float Volume)
	{
		GMasterVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	}

	float GetMasterVolume()
	{
		return GMasterVolume;
	}

	void SetCategoryVolume(EFPSSoundCategory Category, float Volume)
	{
		const int32 Index = static_cast<int32>(Category);
		if (Index >= 0 && Index < static_cast<int32>(EFPSSoundCategory::Count))
		{
			GCategoryVolumes[Index] = FMath::Clamp(Volume, 0.0f, 1.0f);
		}
	}

	float GetCategoryVolume(EFPSSoundCategory Category)
	{
		const int32 Index = static_cast<int32>(Category);
		return (Index >= 0 && Index < static_cast<int32>(EFPSSoundCategory::Count)) ? GCategoryVolumes[Index] : 1.0f;
	}

	float GetVolumeScale(EFPSSoundCategory Category)
	{
		return GMasterVolume * GetCategoryVolume(Category);
	}

	void SetOwnFootstepVolume(float Volume)
	{
		GOwnFootstepVolume = FMath::Clamp(Volume, 0.0f, 1.0f);
	}

	float GetOwnFootstepVolume()
	{
		return GOwnFootstepVolume;
	}
}

// ===== Blueprint から呼ぶ音の道具箱 =====
// 中身は、上の FPSSound の関数をそのまま呼ぶだけ(ノードから呼べるように、入口を作った)

void UFPSSoundLibrary::PlayFPSSoundAtLocation(const UObject* WorldContextObject, const FFPSSound& Sound, FVector Location, float VolumeScale)
{
	FPSSound::PlayAtLocation(WorldContextObject, Sound, Location, VolumeScale);
}

UAudioComponent* UFPSSoundLibrary::PlayFPSSoundAttached(const FFPSSound& Sound, USceneComponent* AttachTo, float VolumeScale)
{
	return FPSSound::PlayAttached(Sound, AttachTo, VolumeScale);
}
