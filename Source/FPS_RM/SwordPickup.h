// SwordPickup.h
// 剣の拾い武器。地面に突き刺さった形で出る(回ったり、上下にゆれたりしない)。
//   - E キーで拾う(レールガンの拾い武器 AWeaponPickup と同じしくみ)
//   - 持っている人が倒されると、その場にまた突き刺さる(剣の Drop Pickup Class)
//   - Blueprint はいらない(モデル・武器・光の色は、このクラスの最初の値で入っている)

#pragma once

#include "CoreMinimal.h"
#include "WeaponPickup.h"
#include "SwordPickup.generated.h"

UCLASS(Blueprintable)
class FPS_RM_API ASwordPickup : public AWeaponPickup
{
	GENERATED_BODY()

public:
	ASwordPickup();

	/** 突き刺さっている剣の長さ(cm。地面にうまっている所もふくむ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float StuckLength = 150.0f;

	/** 地面にうめる割合(0.25 = 先から 4 分の 1 がうまる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float BuryRatio = 0.25f;

	/** まっすぐ下から、どれだけかたむけて刺すか(度。少しかたむけると「刺さっている」感じになる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float TiltDegrees = 12.0f;

	/** モデルの「先」と「手元」が逆になっていたら ON にする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	bool bFlipSword = false;

	/** 剣を、長い向きのまわりに何度ひねるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float SwordRollDegrees = 0.0f;

	/**
	 * この剣で、あと何回決闘できるか。-1 = まだ使っていない剣(剣の Max Duel Uses の回数)。
	 * 決闘を使った剣を落とすと、ここに残りの回数が入る(拾い直しても回数がもとにもどらないように)
	 */
	int32 DuelUsesLeft = -1;

	/** 拾われて、剣を持たせたあとに呼ばれる(サーバー)。決闘の残りの回数を、持たせた剣にうつす */
	virtual void OnGivenTo(AFPSCharacterBase* Character) override;

	/** 刺さった剣のモデルを、厚みの倍率 ThicknessScale・幅の倍率 WidthScale で合わせ直す(BeginPlay と、調整用のコマンド FPSwordSize から) */
	void FitStuckSword(float ThicknessScale, float WidthScale);

protected:
	virtual void BeginPlay() override;
};
