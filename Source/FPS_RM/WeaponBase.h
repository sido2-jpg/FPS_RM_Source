// WeaponBase.h
// すべての武器の「親クラス」。どの武器にも共通する部分をここにまとめる。
//   - 銃の見た目(WeaponMesh)と銃口(Muzzle)
//   - 撃つ:照準(画面の中心)からまっすぐ見えない線を飛ばして当たり判定(ヒットスキャン)→ ダメージ
//   - 狙いのブレ(Spread)
//   - 弾数とリロード(Magazine Size が 0 なら弾は無限)
//   - 反動(撃つたびに、撃った人の視点が少し上にはねる)
//   - エフェクト(マズルフラッシュ・見た目の弾・着弾)
//   - 連射(Automatic)か、1回押すごとに1発(セミオート)か
//
// 子クラス(レールガン・アサルトライフルなど)は、違うところだけを書く:
//   - ARailgunWeapon      :押すとチャージ → 自動で発射(StartFire を作り直している)
//   - AAssaultRifleWeapon :押しっぱなしで連射 + 撃ち続けるとブレが広がる
//   - AHighPowerRifleWeapon:アサルトライフルの子。1発が重く、連射はおそく、反動が大きい(数値だけ変えている)
//   - ASubmachineGunWeapon:アサルトライフルの子。連射がとても速い近距離の武器、持つと少し足が速い(数値だけ)
//
// 【ネット対戦】
//   - 撃つ・当たり判定・ダメージ・弾数・リロードは、サーバー(ホスト)だけで決める
//   - エフェクトと反動は「マルチキャスト RPC」で全員の PC に出させる

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "FPSSound.h"
#include "WeaponBase.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class USkeletalMeshComponent;
class ARailgunTracer;
class UNiagaraSystem;
class UTexture2D;
class UAudioComponent;
class UAnimSequenceBase;
class UAnimInstance;

/** リロード中、マガジンがどこにあるか */
enum class EMagazinePlace : uint8
{
	Gun,
	LeftHand
};

// Abstract:このクラスそのものはレベルに置けない(必ず子クラスを使う)
UCLASS(Abstract, Blueprintable)
class FPS_RM_API AWeaponBase : public AActor
{
	GENERATED_BODY()

public:
	AWeaponBase();

	// ===== 部品(コンポーネント) =====

	/** 銃の見た目。Blueprint でメッシュ(R7X_Sniper や SM_Rifle など)を設定する */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	/** 銃口の位置。見た目の弾やマズルフラッシュはここから出る。Blueprint のビューポートで銃の先に動かす */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<USceneComponent> Muzzle;

	// ===== 名前 =====

	/** 武器を選ぶ画面に出す名前(例:アサルトライフル)。空なら Blueprint の名前(BP_〜)を出す */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FText WeaponName;

	/** 画面に出す名前を返す(Weapon Name が空なら、Blueprint の名前から作る) */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	FText GetDisplayName() const;

	/** 武器の種類(BP_AssaultRifle など)から、画面に出す名前を調べる(武器を作らなくても使える) */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	static FText GetDisplayNameOfClass(TSubclassOf<AWeaponBase> WeaponClass);

	// ===== 武器を選ぶ画面に出すもの =====

	/** 武器を選ぶ画面に出す画像(横長がおすすめ。例:512×256 の PNG)。空なら画像の場所はあけたまま */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|UI")
	TObjectPtr<UTexture2D> WeaponIcon;

	/** 武器を選ぶ画面に出す、短い説明(例:近距離で最強。持つと足が速い) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|UI", meta = (MultiLine = "true"))
	FText WeaponDescription;

	// ===== 拾い武器 =====

	/**
	 * この武器を持っている人が倒されたときに、その場に落とす拾い武器(BP_Railgun なら BP_RailgunPickup)。
	 * 空なら落とさない(ふつうの武器は空のまま)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Pickup")
	TSubclassOf<class AWeaponPickup> DropPickupClass;

	/** 武器を選ぶ画面に出す数字の文(例:「ダメージ 15 ・ 1秒に10発 ・ 弾 30」)。数字から自動で作る */
	UFUNCTION(BlueprintPure, Category = "Weapon|UI")
	FText GetStatsText() const;

	// ===== 撃つ =====

	/** 1発のダメージ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "0.0"))
	float Damage = 20.0f;

	/** 射程(cm)。50000 = 500m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "100.0"))
	float MaxRange = 50000.0f;

	/**
	 * 撃ったあと、次に撃てるまでの時間(秒)。
	 * 連射の武器なら「1発ごとの間隔」になる(0.1 = 1秒に10発)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "0.0"))
	float FireCooldown = 0.5f;

	/** ON = 押しっぱなしで撃ち続ける(連射)。OFF = 1回押すごとに1発(セミオート) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	bool bAutomatic = false;

	/**
	 * 狙いのブレ(度)。0 = 照準の真ん中にまっすぐ飛ぶ。
	 * 撃つたびに、この角度の範囲でランダムに方向がずれる(ボットはここに Aim Error Degrees が入る)。
	 * プレイヤーが **のぞいているとき** と **ボット** のブレ。のぞいているときは、さらに Scope Spread Multiplier 倍になる。
	 * のぞいていないとき(腰うち)のプレイヤーは、下の Hip Spread Degrees を使う
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float SpreadDegrees = 0.0f;

	/**
	 * 腰うち(のぞいていない)のときの、プレイヤーのブレ(度)。
	 * 腰うちで遠くをねらえないように、大きめにする。ボットには使わない(ボットは Spread Degrees)。
	 * 腰うちの照準(上下左右の 4 本の線)は、このブレの大きさに合わせて広がる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "0.0", ClampMax = "45.0"))
	float HipSpreadDegrees = 3.0f;

	/**
	 * 当たり判定に使うコリジョンチャンネル。
	 * 武器専用の「Weapon」チャンネル(DefaultEngine.ini で追加。ECC_GameTraceChannel2)を使う
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_GameTraceChannel2;

	// ===== 距離でダメージが減る =====
	// 例:Start 1200・End 3000・Min 0.6 なら、12m まではそのまま、12m〜30m でだんだん減って、30m より遠くは 6 割

	/** ここまで(cm)は、ダメージがそのまま。1000 = 10m */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Damage Falloff", meta = (ClampMin = "0.0"))
	float FalloffStartRange = 3000.0f;

	/** ここ(cm)で、ダメージがいちばん小さくなる(これより遠くは、ずっと同じ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Damage Falloff", meta = (ClampMin = "0.0"))
	float FalloffEndRange = 6000.0f;

	/** いちばん遠いときのダメージの倍率(1.0 = 減らない。0.6 = 6 割) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Damage Falloff", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FalloffMinMultiplier = 1.0f;

	/** 距離(cm)から、その距離で当たったときのダメージを計算する */
	UFUNCTION(BlueprintPure, Category = "Weapon|Damage Falloff")
	float GetDamageAtDistance(float Distance) const;

	// ===== 持っているときの歩く速さ =====

	/** この武器を持っているときの歩く速さ(1.0 = ふだんと同じ。1.1 = 1 割速い。サブマシンガンなど) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Movement", meta = (ClampMin = "0.5", ClampMax = "1.5"))
	float MoveSpeedMultiplier = 1.0f;

	// ===== 見た目 =====

	/**
	 * 相手の画面(三人称)で見たときの、銃の大きさの倍率(1.0 = そのまま)。
	 * 自分の画面(一人称)の銃には効かない(一人称で大きくすると、画面が見づらくなるため)。
	 * グリップ(にぎる所)を中心に大きくなるので、手の位置はずれない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Look", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float ThirdPersonScale = 1.0f;

	/**
	 * 相手の画面(三人称)で、見た目の体(みみなど)のこの名前のソケットにくっつける。
	 * ソケットは体のスケルトン(SKEL_Mimi_A など)にエディタで作って、見本を見ながら手に合わせておく。
	 * 空、または体にこの名前のソケットがなければ、見えないマネキンの手にくっつける
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Look")
	FName BodySocketName = NAME_None;

	/**
	 * 今、体のどのソケットにくっつけたいか。ふつうは BodySocketName。
	 * 剣は、F・ガードなど一部のアニメの間だけ、別のソケット(SwordSocket_Cleave など)を返す(SwordWeapon で中身を変える)
	 */
	virtual FName GetCurrentBodySocketName() const { return BodySocketName; }

	// ===== 一人称で手に持つときの位置 =====
	// 銃のモデルごとに、にぎる所の場所や大きさがちがうので、銃ごとに「腕の場所」と「手から見た銃の場所」を持てるようにする。
	// スイッチが OFF の銃は、キャラクター(BP_FirstPersonCharacter)の数字を使う

	/** この銃だけの「一人称の腕の場所」「手から見た銃の場所」を使うか。false = キャラクターの数字を使う */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|First Person")
	bool bUseOwnFirstPersonOffsets = false;

	/**
	 * 【自分の画面用】この銃を持っているときの、カメラから見た一人称用のマネキン(腕)の位置・回転。
	 * キャラクターの First Person Gun Mesh Offset のかわりに使う(X = 前、Y = 右、Z = 上。単位は cm)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|First Person", meta = (EditCondition = "bUseOwnFirstPersonOffsets"))
	FTransform FirstPersonGunMeshOffset = FTransform(FRotator(0.0f, -105.0f, 0.0f), FVector(30.0f, 16.0f, -166.0f));

	/**
	 * 【自分の画面用】この銃を持っているときの、一人称用のマネキンの手から見た銃の位置・回転・大きさ。
	 * キャラクターの First Person Hand Offset のかわりに使う。大きさ(Scale)には、さらに Third Person Scale がかかる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|First Person", meta = (EditCondition = "bUseOwnFirstPersonOffsets"))
	FTransform FirstPersonHandOffset = FTransform(FRotator::ZeroRotator, FVector(0.0f, 8.0f, 0.0f));

	// ===== 一人称の左手(IK) =====
	// 左手を、この銃のハンドガード(銃の前のほう)に引っぱる。
	// 上の 2 つとちがって、スイッチ(Use Own First Person Offsets)に関係なく、いつもこの銃の数字を使う(銃ごとに形がちがうため)

	/** 【自分の画面用】一人称で、左手をハンドガードに引っぱる(IK)か */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|First Person")
	bool bUseFirstPersonLeftHandIK = true;

	/**
	 * 【自分の画面用】左手でにぎる場所。銃(のルート)から見た場所で、単位は cm(X = 前、Y = 右、Z = 上)。
	 * PIE 中にコマンド「FPLeftHand X Y Z」を打って合わせて、Tools/Python/set_fp_gun_offsets.py の left_hand_location に書いて BP に残す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|First Person", meta = (EditCondition = "bUseFirstPersonLeftHandIK"))
	FVector FirstPersonLeftHandLocation = FVector(25.0f, 0.0f, 0.0f);

	// ===== 相手から見た体の左手(IK) =====
	// 相手から見た体(みみ)の左手を、銃のハンドガード・剣の柄へ引っぱる。
	// みみのアニメーション BP(ABP_MimiFollow)の Two Bone IK が、キャラクターの GetThirdPersonLeftHandIKLocation / Alpha を使う

	/** 【相手から見た体用】左手をこの武器に引っぱる(IK)か */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person")
	bool bUseThirdPersonLeftHandIK = true;

	/**
	 * 【相手から見た体用】左手でにぎる場所。武器(のルート)から見た場所で、単位は cm(武器の大きさ Third Person Scale といっしょに大きくなる)。
	 * 剣はルート = にぎる所(右手の場所)。PIE 中にコマンド「TPLeftHand X Y Z」で合わせて、Tools/Python/set_tp_left_hand.py に書いて BP に残す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person", meta = (EditCondition = "bUseThirdPersonLeftHandIK"))
	FVector ThirdPersonLeftHandLocation = FVector(25.0f, 0.0f, 0.0f);

	/** 【相手から見た体用】今、左手でにぎる場所(武器から見た場所)。ふつうは ThirdPersonLeftHandLocation。剣はガードのときに変わる */
	virtual FVector GetThirdPersonLeftHandLocation() const { return ThirdPersonLeftHandLocation; }

	// ===== 相手から見た体の左手の向き =====
	// 左手の場所(上)だけだと、手のひら・指の向きはアニメのまま → 柄を包んでいないように見える。
	// そこで「武器から見た左手の向き」も決めて、ABP_MimiFollow の Copy Bone → Transform (Modify) Bone で左手を回す

	/** 【相手から見た体用】左手の向きも合わせるか。OFF なら向きはアニメのまま(場所だけ合わせる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person", meta = (EditCondition = "bUseThirdPersonLeftHandIK"))
	bool bUseThirdPersonLeftHandRotation = false;

	/**
	 * 【相手から見た体用】左手の向き。武器(のルート)から見た向き(Pitch・Yaw・Roll)。
	 * PIE 中にコマンド「TPLeftHandRotCapture 0」で今のアニメの向きを写し取ってから、「TPLeftHandRotAdd P Y R」で少しずつ回して合わせる。
	 * 決めた数字は Tools/Python/set_tp_left_hand.py の WEAPON_ROTATIONS に書いて BP に残す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person", meta = (EditCondition = "bUseThirdPersonLeftHandRotation"))
	FRotator ThirdPersonLeftHandRotation = FRotator::ZeroRotator;

	/** 【相手から見た体用】今の左手の向き(武器から見た向き)。ふつうは ThirdPersonLeftHandRotation。剣はガードのときに変わる */
	virtual FQuat GetThirdPersonLeftHandRotation() const { return ThirdPersonLeftHandRotation.Quaternion(); }

	/**
	 * 【相手から見た体用】左手の指の形に使うアニメ(みみの骨組み SKEL_Mimi_A のアニメ)。左手から先(指)だけ、このアニメの形にする。
	 * 空なら、指は今流れているアニメのまま。左手の向き(上)を使うときだけ効く。剣は構えのアニメ PV_Mimi_GreatSwordIdle
	 * (振っている途中のアニメは左手をひらくので、構えの「にぎっている指」を借りる)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person", meta = (EditCondition = "bUseThirdPersonLeftHandRotation"))
	TObjectPtr<UAnimSequenceBase> ThirdPersonLeftHandGripPose = nullptr;

	/** 【相手から見た体用】上のアニメの、何秒目の形を使うか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Third Person", meta = (EditCondition = "bUseThirdPersonLeftHandRotation", ClampMin = "0.0"))
	float ThirdPersonLeftHandGripPoseTime = 0.0f;

	/** 【相手から見た体用】左手の IK を、今どれだけ効かせるか(0〜1)。ふつうの武器はいつも 1。剣はアニメの秒で変わる */
	virtual float GetThirdPersonLeftHandIKScale() const { return GetReloadLeftHandScale(); }

	/** 【調整用】この画面だけ、左手の向きをアニメのままにする(TPLeftHandRotAnim から。写し取るときに使う) */
	bool bDebugLeftHandRotationAnim = false;

	// ===== スコープ =====

	/** スコープが付いているか(右クリックでのぞける) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope")
	bool bHasScope = false;

	/**
	 * のぞいているときの視野の広さ(度)。小さいほど大きくズームする。
	 * ふだんの視野が 90 度なら、45 = 2倍、22.5 = 4倍くらい
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope", meta = (EditCondition = "bHasScope", ClampMin = "5.0", ClampMax = "170.0"))
	float ScopeFOV = 55.0f;

	/** のぞいているときの弾のブレ(Spread)を何倍にするか。0.5 = 半分(よく当たる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope", meta = (EditCondition = "bHasScope", ClampMin = "0.0"))
	float ScopeSpreadMultiplier = 0.5f;

	/** true なら、のぞいたときに画面を「黒い丸のスコープ」にして、銃を隠す(スナイパーらしい見た目) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope", meta = (EditCondition = "bHasScope"))
	bool bUseScopeOverlay = false;

	/** のぞく / 戻すのにかかる時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope", meta = (EditCondition = "bHasScope", ClampMin = "0.0"))
	float ScopeTransitionTime = 0.15f;

	/** のぞいているあいだの歩く速さ(1.0 = ふだんと同じ。0.6 = 6割) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Scope", meta = (EditCondition = "bHasScope", ClampMin = "0.1", ClampMax = "1.0"))
	float ScopeMoveSpeedMultiplier = 1.0f;

	// ===== 弾数とリロード =====

	/** 1回のリロードで撃てる弾の数。0 なら弾は無限(リロードもしない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ammo", meta = (ClampMin = "0"))
	int32 MagazineSize = 0;

	/** リロードにかかる時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Ammo", meta = (ClampMin = "0.0"))
	float ReloadTime = 2.0f;

	// ===== リロードのアニメ =====
	// リロードを始めると、同じアニメを「一人称の腕」と「相手から見た体」の両方に流す(見た目だけ。全員の PC で動く)。
	// 速さは、流す部分の長さが Reload Time とぴったり同じになるように自動で合わせる

	/** リロードのアニメ(マネキンのアニメ)。空なら、手は動かない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim")
	TObjectPtr<UAnimSequenceBase> ReloadAnim;

	/**
	 * アニメの何秒目から流すか。0 = 最初から。
	 * MM_Rifle_Reload は最初の約 0.4 秒に「指で引き金を引くような動き」があって、マガジンの付け替えには余分なので飛ばす
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.0"))
	float ReloadAnimStartTime = 0.4f;

	/** 構え → リロード、リロード → 構え に切りかわるときに、まぜる時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.0"))
	float ReloadAnimBlendTime = 0.15f;

	// 下の 3 つは「左手をいつ銃からはなして、いつもどすか」。リロードの進み具合(0 = 始まり・1 = 終わり)で書く。
	// 秒ではなく割合なので、リロードの長さがちがう銃でも同じ数字が使える

	/** 左手を銃から完全にはなすまでにかける割合(0.08 = 最初の 8%) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float LeftHandReleaseTime = 0.08f;

	/** 左手を銃にもどし始めるのは、どこまで進んだときか(0.83 = 83%) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LeftHandReturnStart = 0.83f;

	/** 左手を銃に完全にもどすまでにかける割合(0.1 = 10%。83% から始めると 93% でもどり終わる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float LeftHandReturnTime = 0.1f;

	/**
	 * 【自分の画面用】リロード中だけ、腕と銃をこれだけずらす(カメラから見て X = 前、Y = 右、Z = 上。cm)。
	 * PIE 中はコマンド「FPReloadArms X Y Z」で、その場で変えられる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim")
	FVector FirstPersonReloadArmsOffset = FVector(-20.0f, -20.0f, 0.0f);

	/**
	 * 【自分の画面用】リロード中だけ、腕と銃をこれだけ回す(ピッチ = 上下・ヨー = 左右・ロール = かたむき。度)。
	 * リロードのアニメは体が右を向くので、そのままだと左腕が画面の右から入ってきて、
	 * 左ひじが画面のまん中の下に見える(右ひじが左に出ているように見える)→ 左へ回して、左腕が左から出るようにする。
	 * 数字は Tools/Python/inspect_reload_pose.py の計算から決めた。PIE 中はコマンド「FPReloadArmsRot ピッチ ヨー ロール」
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim")
	FRotator FirstPersonReloadArmsRotation = FRotator(15.0f, -35.0f, 0.0f);

	/** 上の向きに回すときの、まん中の場所(カメラから見た X = 前、Y = 右、Z = 上。cm)。最初の数字は、構えているときの右手の場所 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim")
	FVector FirstPersonReloadArmsPivot = FVector(41.0f, 30.0f, -29.0f);

	/** 腕をずらし始めてから、ずらし終わるまでの割合(0.2 = 最初の 20% でずらして、最後の 20% でもどす) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Reload Anim", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float FirstPersonReloadArmsBlend = 0.2f;

	// ===== マガジンが外れる動き =====
	// リロード中だけ、銃を「マガジンなし」のモデルに入れかえて、「マガジンだけ」のモデルを左手に持たせる(見た目だけ。全員の PC で動く)。
	// モデルは Tools/Python/make_gun_magazines.py が作って、この欄に入れる。どちらかが空の武器(レールガン・剣)は、何もしない

	/** マガジンなしの銃のモデル(リロード中だけ、銃のモデルと入れかえる) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Magazine")
	TObjectPtr<UStaticMesh> GunWithoutMagazineMesh;

	/** マガジンだけのモデル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Magazine")
	TObjectPtr<UStaticMesh> MagazineOnlyMesh;

	/** マガジンを銃から外す秒(リロードのアニメの何秒目か。Reload Time の秒ではない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Magazine", meta = (ClampMin = "0.0"))
	float MagazineTakeOutTime = 0.45f;

	/** マガジンを銃に差しこむ秒(リロードのアニメの何秒目か) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Magazine", meta = (ClampMin = "0.0"))
	float MagazineInsertTime = 1.0f;

	/** 左手に持っている間の、マガジンの場所(みみの左手の骨から見て。cm)。PIE 中はコマンド「FPMagazine X Y Z」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Magazine")
	FVector MagazineHandLocation = FVector::ZeroVector;

	/** 左手に持っている間の、マガジンの向き。PIE 中はコマンド「FPMagazineRot ピッチ ヨー ロール」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Magazine")
	FRotator MagazineHandRotation = FRotator::ZeroRotator;

	/** 銃 → 左手、左手 → 銃 へ動くのにかける時間(秒)。小さいほどパッと動く */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Magazine", meta = (ClampMin = "0.0"))
	float MagazineMoveTime = 0.1f;

	/** 今マガジンがどこにあるか(銃 か 左手)を、アニメの秒から答える */
	EMagazinePlace GetMagazinePlace() const;

	/** マガジンの見た目を動かす(持ち主のキャラクターの Tick から、毎フレーム呼ばれる) */
	void UpdateMagazineVisual(float DeltaSeconds);

	// ===== 反動(撃った人の画面だけ、視点がはねる) =====

	/** 1発ごとに、視点が上にはねる角度(度)。0 なら反動なし */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Recoil", meta = (ClampMin = "0.0"))
	float RecoilPitch = 0.0f;

	/** 1発ごとに、視点が左右にぶれる角度の最大(度)。毎回ランダムに左か右へ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Recoil", meta = (ClampMin = "0.0"))
	float RecoilYaw = 0.0f;

	// ===== エフェクト(Niagara)。空のままなら何も出ない =====

	/** 発射したときに飛ばす「見た目の弾」(BP_RailgunTracer など)。空なら弾は見えない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects")
	TSubclassOf<ARailgunTracer> TracerClass;

	/** 発射した瞬間に銃口に出るエフェクト(マズルフラッシュ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects")
	TObjectPtr<UNiagaraSystem> MuzzleFlashEffect;

	/** マズルフラッシュの大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects", meta = (ClampMin = "0.01"))
	float MuzzleFlashScale = 1.0f;

	/** マズルフラッシュを何秒で止めるか(くり返すエフェクトでも、ここで止まる。0 = 止めない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects", meta = (ClampMin = "0.0"))
	float MuzzleFlashDuration = 0.15f;

	/** 弾が当たった場所に出るエフェクト。見た目の弾が着いたタイミングで出る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects")
	TObjectPtr<UNiagaraSystem> ImpactEffect;

	/** 着弾エフェクトの大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects", meta = (ClampMin = "0.01"))
	float ImpactEffectScale = 1.0f;

	/** 着弾エフェクトを何秒で止めるか(くり返すエフェクトでも、ここで止まる。0 = 止めない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Effects", meta = (ClampMin = "0.0"))
	float ImpactEffectDuration = 0.5f;

	// ===== 音。空のままなら鳴らない =====

	/** 撃ったときの音(銃声)。全員の PC で、銃口の位置から鳴る。初期設定は 10m まで同じ大きさ・150m まで聞こえる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Sound")
	FFPSSound FireSound = FFPSSound(EFPSSoundCategory::Weapon, 10.0f, 150.0f);

	/** リロードの音。銃にくっついて鳴る。リロードをやめたら止まる。初期設定は 15m まで聞こえる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Sound")
	FFPSSound ReloadSound = FFPSSound(EFPSSoundCategory::Weapon, 3.0f, 15.0f, 0.8f);

	/** ON にすると、当たり判定の線を画面に表示する(デバッグ用。サーバーの画面だけ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Debug")
	bool bDrawDebugTrace = false;

	// ===== Blueprint から呼べる関数(サーバーでだけ動く) =====
	// virtual = 子クラスで中身を作り直せる関数

	/** 引き金を引く(押した)。連射の武器は StopFire を呼ぶまで撃ち続ける */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void StartFire();

	/** 引き金をはなす */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void StopFire();

	/** リロードを始める(弾が満タン・弾が無限・リロード中なら何もしない) */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void StartReload();

	/** 撃つ・チャージ・リロードを、全部すぐにやめる(倒されたときなどに使う) */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	virtual void CancelAllActions();

	/**
	 * サーバーから届いた「くっつけ先」を使わない。
	 * UE は、何かにくっついているアクターのくっつけ先を、動きを送らない設定(SetReplicateMovement(false))でも
	 * クライアントに送ってくる。でも武器は、それぞれの PC が自分でくっつけ先を決める(自分の画面ならカメラ、相手の画面なら体)ので、
	 * サーバーの決めたものが届くと上書きされてしまう(ホストの剣が頭の近くに浮く・クライアントの一人称の剣が体へ行く)
	 */
	virtual void OnRep_AttachmentReplication() override;

	// ===== 今の状態(HUD などで使う。全員の PC で使える) =====

	/** 今の弾の数 */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	int32 GetCurrentAmmo() const { return CurrentAmmo; }

	/** 弾が無限か(Magazine Size が 0) */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	bool HasInfiniteAmmo() const { return MagazineSize <= 0; }

	/** 撃てる弾が残っているか */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	bool HasAmmo() const { return HasInfiniteAmmo() || CurrentAmmo > 0; }

	/** 最後に撃った時刻(サーバーで正しい値。ボットが「銃声を聞く」のに使う) */
	float GetLastFireTime() const { return LastFireTime; }

	/** リロード中か */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	bool IsReloading() const { return bIsReloading; }

	/** リロードの進み具合(0.0 〜 1.0)。リロード中でなければ 0 */
	UFUNCTION(BlueprintPure, Category = "Weapon|Ammo")
	float GetReloadProgress() const;

	/** 左手を銃に吸いつける強さの倍率(1 = ぴったり・0 = 吸いつけない)。リロード中だけ小さくなる */
	float GetReloadLeftHandScale() const;

	/**
	 * 今の狙いのブレ(度)。スコープの倍率をかける前。アサルトライフルは撃ち続けると広がる。
	 * 元のブレ(腰うちなら Hip Spread Degrees、それ以外は Spread Degrees)+ 子クラスが足す分
	 */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	virtual float GetCurrentSpread() const { return GetBaseSpread(); }

	/**
	 * 元のブレ(度)。持ち主がプレイヤーで、のぞいていなければ Hip Spread Degrees、
	 * それ以外(のぞいている・ボット)は Spread Degrees
	 */
	float GetBaseSpread() const;

	/**
	 * 本当に弾が散らばる大きさ(度)。GetCurrentSpread に、のぞいているならスコープの倍率もかけたもの。
	 * 弾を撃つとき(サーバー)と、腰うちの照準の広がり(自分の PC)の両方で使うので、照準と弾のブレがぴったり合う
	 */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	float GetEffectiveSpread() const;

	/** 持ち主が、この武器のスコープをのぞいているか */
	bool IsOwnerAiming() const;

	// ===== Blueprint で中身を作るイベント(音やエフェクト用。全員の PC で呼ばれる) =====

	/**
	 * 発射したとき。
	 * MuzzleLocation:銃口の位置 / EndLocation:弾が届く位置 / bHit:何かに当たったか / Hit:当たった情報
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon")
	void OnFired(FVector MuzzleLocation, FVector EndLocation, bool bHit, const FHitResult& Hit);

	/** リロードを始めたとき */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon|Ammo")
	void OnReloadStarted();

	/** リロードが終わったとき(途中でやめたときも呼ばれる) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon|Ammo")
	void OnReloadFinished();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * 撃てるなら1発撃つ(サーバー)。連射なら、次の1発のタイマーもセットする。
	 * 撃った直後の待ち時間中なら、待ち時間が終わったときにもう一度呼ばれる
	 */
	void TryFire();

	/**
	 * 実際に1発撃つ(サーバー)。弾を1つ減らして、当たり判定・ダメージ・エフェクトの指示をする。
	 * 弾がなくなったら、自動でリロードを始める
	 */
	void FireShot();

	/**
	 * 1発撃った直後に呼ばれる。子クラスで「撃つたびにブレを広げる」などに使う。
	 * サーバーだけでなく、ほかの PC でも(発射の見た目が届いたときに)呼ばれる。
	 * 腰うちの照準を、連射で広げるため。ここではサーバーだけで決めること(ダメージなど)は書かない
	 */
	virtual void OnShotFired() {}

	/** 持ち主が今撃ってよいか(倒されていない・ラウンド中か) */
	bool IsOwnerAllowedToFire() const;

	/** 照準の位置と向きを調べる(持ち主のカメラ。持ち主がいなければ銃口) */
	void GetAimPoint(FVector& OutLocation, FRotator& OutRotation) const;

	/**
	 * 発射の見た目を出す(全員の PC で呼ばれる)。
	 * 子クラスで「チャージのエフェクトを消してから」などを足せるように virtual にしている
	 */
	virtual void HandleFiredVisuals(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal);

	/** マズルフラッシュ・見た目の弾・着弾のエフェクトを出す */
	void SpawnFireEffects(const FVector& EndLocation, bool bHit, const FVector& ImpactPoint, const FVector& ImpactNormal);

	/** 反動:撃った人の画面で、視点を少しはねさせる(撃った人の PC だけで動く) */
	void ApplyRecoil();

	/** リロードが終わったとき(タイマーから呼ばれる。サーバー) */
	void FinishReload();

	/** 発射の見た目を全員の PC に出させる(マルチキャスト RPC)。当たり判定やダメージはしない */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastFired(FVector_NetQuantize EndLocation, bool bHit, FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal);

	/** クライアントに「リロード中かどうか」が届いたとき */
	UFUNCTION()
	void OnRep_IsReloading();

	/** リロードの見た目の状態を変える(全員の PC で、イベントを呼ぶ) */
	void UpdateReloadVisuals();

	/** リロードのアニメを、一人称の腕と相手から見た体の両方に流す(全員の PC で動く) */
	void PlayReloadAnims();

	/** 流しているリロードのアニメを止める(リロードをやめた・武器が消えたとき) */
	void StopReloadAnims();

	/** リロードの始まり:銃をマガジンなしのモデルにして、マガジンだけのモデルを見せる */
	void BeginMagazineVisual();

	/** リロードの終わり(とちゅうでやめたときも):元の銃のモデルにもどす */
	void EndMagazineVisual();

	// ===== 状態 =====

	/** 今の弾の数(サーバーが決めて、全員の PC に届く) */
	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Weapon|Ammo")
	int32 CurrentAmmo = 0;

	/** リロード中か(サーバーが決めて、全員の PC に届く) */
	UPROPERTY(ReplicatedUsing = OnRep_IsReloading, VisibleInstanceOnly, Category = "Weapon|Ammo")
	bool bIsReloading = false;

	/** 引き金を引いているか(サーバー) */
	bool bWantsToFire = false;

	/** 最後に撃った時刻(秒。サーバー) */
	float LastFireTime = -1000.0f;

	/** 次の1発を撃つためのタイマー */
	FTimerHandle FireTimerHandle;

	/** リロード用のタイマー */
	FTimerHandle ReloadTimerHandle;

private:
	/** この PC で、リロードの見た目を始めた時刻(進み具合の計算用) */
	float VisualReloadStartTime = 0.0f;

	/** この PC で、前回「リロード中」だったか(イベントを 1 回だけ呼ぶため) */
	bool bVisualReloading = false;

	/** 鳴らしているリロードの音(リロードをやめたら止める) */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveReloadSound;

	/** リロードのアニメを流した相手(一人称の腕・相手から見た体)。あとで止めるために覚えておく */
	TArray<TWeakObjectPtr<UAnimInstance>> ReloadAnimInstances;

	/** マガジンだけの見た目の部品。リロード中だけ見える */
	UPROPERTY(VisibleAnywhere, Category = "Weapon|Magazine")
	TObjectPtr<UStaticMeshComponent> MagazineMesh;

	/** 元の銃のモデル(リロードが終わったら、これにもどす)。空 = 今は入れかえていない */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> FullGunMesh;

	/** マガジンが、今くっついている所 */
	EMagazinePlace CurrentMagazinePlace = EMagazinePlace::Gun;

	/** くっつけ直した瞬間の、マガジンの場所(ここから、めざす場所までなめらかに動かす) */
	FTransform MagazineMoveStart = FTransform::Identity;

	/** 動き始めてからの割合(0 = 動き始め・1 = 着いた) */
	float MagazineMoveAlpha = 1.0f;
};
