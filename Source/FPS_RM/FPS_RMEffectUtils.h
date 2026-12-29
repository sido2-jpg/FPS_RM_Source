// FPS_RMEffectUtils.h
// Niagara エフェクトを出すときに、いろいろなクラスで使う小さな便利関数。

#pragma once

#include "CoreMinimal.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace FPS_RMEffectUtils
{
	/**
	 * エフェクトの大きさを変える。
	 * エフェクトによって「大きさの決め方」が違うので、よくある方法を全部試す:
	 *   - コンポーネント自体の大きさ(スケール)
	 *   - エフェクトの中の「Scale」「Scale_All」という設定(Fab の素材によくある)
	 * そのエフェクトにない設定は、何も起きないだけなので大丈夫。
	 */
	inline void ApplyScale(UNiagaraComponent* Effect, float Scale)
	{
		if (!Effect)
		{
			return;
		}
		Effect->SetRelativeScale3D(FVector(Scale));
		Effect->SetVariableFloat(TEXT("Scale"), Scale);
		Effect->SetVariableFloat(TEXT("Scale_All"), Scale);
	}

	/**
	 * Duration 秒後にエフェクトを止める(新しい粒を出すのをやめて、自然に消えるのを待つ)。
	 * くり返し再生されるエフェクトでも、ずっと残らないようにするため。
	 * Duration が 0 以下なら何もしない(エフェクトが自分で終わるのに任せる)。
	 */
	inline void StopAfter(UWorld* World, UNiagaraComponent* Effect, float Duration)
	{
		if (!World || !Effect || Duration <= 0.0f)
		{
			return;
		}

		// CreateWeakLambda:待っている間にエフェクトが消えていたら、何もしない(安全のため)
		FTimerDelegate StopDelegate = FTimerDelegate::CreateWeakLambda(Effect, [Effect]()
		{
			Effect->Deactivate();
		});

		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, StopDelegate, Duration, false);
	}
}
