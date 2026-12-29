// FPSCharacterBase.h
// プレイヤーとボットの「共通の親クラス」。
//   - HP(HealthComponent)を最初から持っている
//   - ゲーム開始時に武器(WeaponClass)を自動で作って持たせる
//   - StartFire / StopFire で撃つ、Reload でリロード
//   - HP が 0 になったら倒れて、Blueprint の On Died イベントを呼ぶ
//   - 自分から見て味方なら頭の上にマーク、体のふちを 味方 = 青 / 敵 = 赤 で光らせる
//
// 【ネット対戦】
//   - 武器を作るのはサーバーだけ。CurrentWeapon がレプリケーションで全員の PC に届く
//   - 銃は「自分の画面ではカメラ」「相手の画面では体の手」にくっつける(PC ごとに付け分ける)
//   - クライアントで StartFire を呼ぶと、サーバー RPC でサーバーに「撃ちたい」を送る

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "FPSSound.h"
#include "FPSCharacterBase.generated.h"

class UHealthComponent;
class AWeaponBase;
class ASwordWeapon;
struct FSwordCleaveArc;
struct FSwordSlashEffectDebug;
class AWeaponPickup;
class USkeletalMesh;
class USkeletalMeshComponent;
class UWidgetComponent;
class UUserWidget;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UAnimInstance;
class UAnimSequenceBase;
class UNiagaraComponent;
class UAudioComponent;
class ATruckTeleportSpot;
class UStaticMesh;
class UStaticMeshComponent;
class ACameraActor;

/** 「画面を見ている自分」から見た、このキャラクターとの関係 */
UENUM(BlueprintType)
enum class ETeamRelation : uint8
{
	Unknown		UMETA(DisplayName = "わからない"),
	Self		UMETA(DisplayName = "自分"),
	Ally		UMETA(DisplayName = "味方"),
	Enemy		UMETA(DisplayName = "敵")
};

/** 決闘のアニメ(G を押してから決闘の舞台へ飛ぶまで)での、このキャラクターの役目 */
UENUM(BlueprintType)
enum class EDuelIntroRole : uint8
{
	None		UMETA(DisplayName = "なし"),
	Puller		UMETA(DisplayName = "引きずりこむ人"),
	Target		UMETA(DisplayName = "引きずりこまれる人")
};

UCLASS(Blueprintable)
class FPS_RM_API AFPSCharacterBase : public ACharacter
{
	GENERATED_BODY()

public:
	AFPSCharacterBase();

	// ===== 部品 =====

	/** HP を管理するコンポーネント。Max Health はここで調整する */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character")
	TObjectPtr<UHealthComponent> HealthComponent;

	// ===== 体の見た目 =====
	// 動きは Mesh(マネキン)で作る(アニメ・ラグドール・当たり判定・観戦の目の位置もそのまま)。
	// Team Body Skins にスキンを入れると、マネキンは見えなくして、かわりに Body Mesh(Belica など)を見せる。
	// Body Mesh は、アニメーション BP(Retarget Pose From Mesh)で、マネキンの動きを毎フレーム写して動く

	/** 見た目の体。Blueprint で Anim Class に、マネキンの動きを写すアニメーション BP を入れる */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|Body")
	TObjectPtr<USkeletalMeshComponent> BodyMesh;

	/**
	 * チームごとのスキン(Belica_PolarStrike・Belica_Biohazard など)。空ならマネキンを見せる。
	 * どちらのチームがどちらのスキンかは、試合ごとにランダム(GameState の Team Skin Offset)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	TArray<TObjectPtr<USkeletalMesh>> TeamBodySkins;

	/**
	 * 見た目の体(スキン)の「頭の骨」の名前の候補。背の高さをマネキンにそろえるときに使う。
	 * キャラによって骨の名前がちがうので、上から順に試して、最初に見つかった骨を使う。
	 * head = Belica、J_Bip_C_Head = VRoid のキャラ(みみ)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	TArray<FName> BodyHeadBoneNames = { FName(TEXT("head")), FName(TEXT("J_Bip_C_Head")) };

	/** Body Mesh を使っているか(Team Body Skins が入っていれば true) */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	bool IsUsingBodyMesh() const;

	// ===== 相手から見た体の左手(IK) =====
	// 相手から見た体(みみ)の左手を、武器の「左手でにぎる場所」(武器の Third Person Left Hand Location)へ引っぱる。
	// みみのアニメーション BP(ABP_MimiFollow)の Two Bone IK ノードが、下の 2 つの関数の答えを使う

	/** 【相手から見た体用】左手の IK の強さ(0 = 使わない・1 = ぴったり合わせる)。全部の武器でまとめて止めたいときは 0 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ThirdPersonLeftHandIKStrength = 1.0f;

	/** 見た目の体(みみ)の右手の骨の名前。左手を引っぱる場所は、この骨から見た場所で答える */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	FName BodyRightHandBoneName = FName(TEXT("J_Bip_R_Hand"));

	/**
	 * 左手を引っぱる場所。**見た目の体の右手の骨(J_Bip_R_Hand)から見た場所** で答える。
	 * アニメーション BP の Two Bone IK で、Effector Location Space = Bone Space、Effector Target = J_Bip_R_Hand にして使う。
	 * (武器は右手にくっついているので、右手から見た場所にしておけば、体が動いても左手がおくれない)
	 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	FVector GetThirdPersonLeftHandIKLocation() const;

	/** 相手から見た体の左手の IK をどれだけ効かせるか(0〜1)。 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	float GetThirdPersonLeftHandIKAlpha() const;

	/** 武器が、見た目の体(みみ)にくっついているか(自分の画面の武器・決闘で地面に刺した剣は false) */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	bool IsWeaponOnBody() const;

	/**
	 * 【調整用のコマンド】「TPLeftHand 25 0 0」:相手から見た体の左手でにぎる場所(Third Person Left Hand Location)をその場で変える。
	 * 自分が今持っている武器と同じ種類の武器(この画面にあるもの全部)に効く → 相手と同じ武器を持って、相手を見ている画面で打つ。
	 * 武器から見た場所なので、どの数字が前・上かは打って確かめる。決めた数字は Tools/Python/set_tp_left_hand.py に書く
	 */
	UFUNCTION(Exec)
	void TPLeftHand(float X, float Y, float Z);

	/** 【調整用のコマンド】「TPGuardLeftHand -8 2 -1.5」:相手から見た体の、ガードのときの左手の場所を変える(この画面の剣ぜんぶ) */
	UFUNCTION(Exec)
	void TPGuardLeftHand(float X, float Y, float Z);

	/** 【調整用のコマンド】「TPSwordGuardShow 1」:この画面の剣を持った人を、右クリックなしでガードの形で止める。「TPSwordGuardShow 0」でやめる */
	UFUNCTION(Exec)
	void TPSwordGuardShow(int32 ShowFlag);

	// ===== 相手から見た体の右手(決闘で地面に突き立てた剣をにぎる) =====
	// ABP_MimiFollow:Retarget Pose From Mesh のすぐあとに
	//   Two Bone IK(IK Bone = J_Bip_R_Hand・Effector Location Space = World Space・Joint Target = Bone Space / J_Bip_R_LowerArm)
	//   → Transform (Modify) Bone(J_Bip_R_Hand・Rotation Mode = Replace Existing・Rotation Space = World Space)
	// ふだんは強さ 0(何もしない)。決闘で剣を突き立てているあいだだけ効く

	/** 右手を引っぱる場所(世界の中の場所)。剣の柄を「SwordSocket でにぎったとき」の右手の骨の場所 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	FVector GetThirdPersonRightHandIKLocation() const;

	/** 右手の向き(世界の中の向き)。剣の柄を「SwordSocket でにぎったとき」の右手の骨の向き */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	FRotator GetThirdPersonRightHandIKRotation() const;

	/** 右手の IK をどれだけ効かせるか(0〜1)。剣の GetDuelPlantHandIKAlphaを使う */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	float GetThirdPersonRightHandIKAlpha() const;

	/** 上の 2 つ(場所・向き)の計算。剣と体とソケットがそろっていれば true と、右手の骨の場所・向きを Out に入れる */
	bool ComputeThirdPersonRightHandIKTransform(FTransform& Out) const;

	/** 【調整用のコマンド】「TPSwordDuelPlantShow 1」:この画面の剣を持った人に、決闘の「剣を突き立てる」動きをさせて止めておく。「0」でやめる(この画面だけ) */
	UFUNCTION(Exec)
	void TPSwordDuelPlantShow(int32 ShowFlag);

	/** 【調整用のコマンド】「TPDuelGrip 50 20 130」:刺さった剣の柄の場所(体から見た 前・右・足元からの高さ)を変える(この画面の剣ぜんぶ) */
	UFUNCTION(Exec)
	void TPDuelGrip(float X, float Y, float Z);

	/** 【調整用のコマンド】「TPDuelPlantYaw 90」:刺さった剣を、たての線のまわりに何度回すか(Duel Plant Yaw)を変える(この画面の剣ぜんぶ) */
	UFUNCTION(Exec)
	void TPDuelPlantYaw(float Yaw);

	/** 【調整用のコマンド】「TPDuelHandIK 0」:この画面だけ、右手を剣へ引っぱらない(アニメのままの手を見る)。「1」でもどす */
	UFUNCTION(Exec)
	void TPDuelHandIK(int32 OnFlag);

	/** 【調整用のコマンド】「TPDuelGripCapture」:今のアニメの右手(SwordSocket)の場所を、柄の場所として写し取る(先に TPDuelHandIK 0) */
	UFUNCTION(Exec)
	void TPDuelGripCapture();

	// ===== 相手から見た体の左手の向き =====
	// ABP_MimiFollow:Two Bone IK のあとに Copy Bone(右手の向きを左手へ)→ Transform (Modify) Bone(Bone Space で、下の向きだけ回す)

	/** 見た目の体(みみ)の左手の骨の名前(左手の向きを写し取るときに使う) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	FName BodyLeftHandBoneName = FName(TEXT("J_Bip_L_Hand"));

	/**
	 * 左手の向き。**見た目の体の右手の骨(J_Bip_R_Hand)から見た向き** で答える。
	 * Copy Bone で左手を右手と同じ向きにしてから、Transform (Modify) Bone(Rotation Space = Bone Space)でこの向きだけ回して使う。
	 * (場所と同じく、右手から見た向きにしておけば 1 フレームおくれない)
	 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	FRotator GetThirdPersonLeftHandIKRotation() const;

	/** 左手の向きをどれだけ効かせるか(0〜1)。場所の強さ(GetThirdPersonLeftHandIKAlpha)と同じ。ただし武器の「向きも合わせる」が OFF なら 0 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	float GetThirdPersonLeftHandIKRotationAlpha() const;

	// ===== 相手から見た体の左手の指 =====
	// ABP_MimiFollow:Sequence Evaluator(下のアニメ・秒)→ Layered blend per bone(J_Bip_L_Hand から先だけ)で、左手の指をにぎる形にする

	/** 左手の指の形に使うアニメ(武器の Third Person Left Hand Grip Pose)。武器がなければ空 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	UAnimSequenceBase* GetThirdPersonLeftHandGripPose() const;

	/** 上のアニメの、何秒目の形を使うか */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	float GetThirdPersonLeftHandGripPoseTime() const;

	/** 左手の指をどれだけにぎる形にするか(0〜1)。向きの強さと同じ。ただし武器にアニメが入っていなければ 0 */
	UFUNCTION(BlueprintPure, Category = "Character|Body")
	float GetThirdPersonLeftHandGripAlpha() const;

	/** 【調整用のコマンド】「TPLeftHandRot P Y R」:相手から見た体の左手の向き(武器から見た向き)をその場で決める(自分と同じ種類の武器ぜんぶ) */
	UFUNCTION(Exec)
	void TPLeftHandRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「TPLeftHandRotAdd P Y R」:今の左手の向きから、手そのものを少し回す(手首を曲げる感じ)。結果の向きを出すので、それを Python に書く */
	UFUNCTION(Exec)
	void TPLeftHandRotAdd(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「TPGuardLeftHandRot P Y R」:剣のガードのときの左手の向きを決める(この画面の剣ぜんぶ) */
	UFUNCTION(Exec)
	void TPGuardLeftHandRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「TPGuardLeftHandRotAdd P Y R」:ガードの左手を、今の向きから少し回す */
	UFUNCTION(Exec)
	void TPGuardLeftHandRotAdd(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「TPLeftHandRotAnim 1」:この画面だけ、左手の向きをアニメのままにする(比べる・写し取る用)。「TPLeftHandRotAnim 0」でもどす */
	UFUNCTION(Exec)
	void TPLeftHandRotAnim(int32 AnimFlag);

	/**
	 * 【調整用のコマンド】「TPLeftHandRotCapture 0」:いちばん近くの相手(自分と同じ種類の武器を持っている人)の、今の左手の向きを写し取って、武器の向きに入れる。
	 * 0 = ふだんの向きに入れる・1 = 剣のガードの向きに入れる。先に「TPLeftHandRotAnim 1」でアニメのままにしておく(写し取ったら自動で 0 にもどる)
	 */
	UFUNCTION(Exec)
	void TPLeftHandRotCapture(int32 GuardFlag);

	// ===== 一人称の腕の見た目 =====
	// 自分の画面に見えている腕は、BP の「一人称用のマネキン」(FirstPersonMesh。全身)が動かしている。
	// Team Arms Skins に腕だけのモデルを入れると、一人称用のマネキンは見えなくして、
	// かわりに First Person Arms Mesh(みみの腕)を見せる。動きは Body Mesh と同じアニメーション BP でまねする

	/** 一人称の腕の見た目。一人称用のマネキンにくっつけて、その動きをまねする(自分の画面だけに見える) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|Body")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArmsMesh;

	/**
	 * チームごとの腕だけのモデル(SK_Mimi_A_Arms・SK_Mimi_B_Arms)。順番は Team Body Skins と同じにする
	 * (0 番目の体には 0 番目の腕)。空なら一人称用のマネキンを見せる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	TArray<TObjectPtr<USkeletalMesh>> TeamArmsSkins;

	/** 一人称用のマネキンの部品の名前(BP のコンポーネントの名前)。見つからなければ腕は使わない(ボットはこちら) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Body")
	FName FirstPersonMeshComponentName = FName(TEXT("FirstPersonMesh"));

	// ===== 武器 =====

	/** ゲーム開始時に持たせる武器(BP_Railgun や BP_AssaultRifle など)。空なら武器なし */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	TSubclassOf<AWeaponBase> WeaponClass;

	/**
	 * 【自分の画面用】武器をくっつけるコンポーネントの名前(例:FirstPersonCamera)。
	 * 空なら、キャラクターの体(Mesh)にくっつける(ボットはこちら)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FName WeaponAttachComponentName = NAME_None;

	/** 【自分の画面用】武器をくっつけるソケット(骨)の名前(例:hand_r)。空ならコンポーネントの中心 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FName WeaponAttachSocketName = NAME_None;

	/** 【自分の画面用】くっつけた場所からの、武器の位置・回転・大きさのずれ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FTransform WeaponAttachOffset;

	/**
	 * 【相手の画面用】武器をくっつける、体(Mesh)のソケットの名前(例:WeaponSocket_B)。
	 * Weapon Attach Component Name を設定しているキャラクター(プレイヤー)だけで使う
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FName ThirdPersonWeaponSocketName = NAME_None;

	/** 【相手の画面用】くっつけた場所からの、武器の位置・回転・大きさのずれ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FTransform ThirdPersonWeaponOffset;

	// ===== 一人称で銃を手に持つ =====
	// First Person Hand Socket Name に名前を入れると、自分の画面の銃(剣はのぞく)を、カメラではなく
	// 一人称用のマネキン(FirstPersonMesh)の右手にくっつける。腕のアニメ(ABP_FP_Rifle)が動くと、銃もいっしょに動く。
	// 空ならカメラ(Weapon Attach Component Name)にくっつける

	/** 【自分の画面用】一人称用のマネキンの、銃をくっつけるソケットの名前(例:hand_r)。空ならカメラ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FName FirstPersonHandSocketName = NAME_None;

	/** 【自分の画面用】一人称用のマネキンの手にくっつけたときの、銃の位置・回転・大きさのずれ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon")
	FTransform FirstPersonHandOffset;

	/** 銃(剣ではない武器)を持っているか。一人称のアニメーション BP が「ライフルを構えるか」に使う */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon")
	bool IsHoldingGun() const;

	/** 剣を持っているか(一人称の両手の IK に使う) */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon")
	bool IsHoldingSword() const;

	// ===== 一人称の左手(IK) =====
	// 左手を銃のハンドガードに引っぱる。にぎる場所は銃ごと(銃の BP の Weapon → First Person → First Person Left Hand Location)。
	// 一人称のアニメーション BP(ABP_FP_Rifle)の Two Bone IK ノードが、下の 2 つの関数の答えを使う

	/** 【自分の画面用】左手の IK の強さ(0 = 使わない・1 = ぴったり合わせる)。全部の銃でまとめて止めたいときは 0 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FirstPersonLeftHandIKStrength = 1.0f;

	/**
	 * 左手を引っぱる場所。**右手の骨(hand_r)から見た場所** で答える。
	 * アニメーション BP の Two Bone IK で、Effector Location Space = Bone Space、Effector Target = hand_r にして使う。
	 * (右手から見た場所なので、マウスを速く動かしても、左手が銃からおくれない)
	 */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon|First Person Gun")
	FVector GetFirstPersonLeftHandIKLocation() const;

	/** 左手の IK をどれだけ効かせるか(0〜1)。銃を持っていない・その銃は使わない設定なら 0 */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon|First Person Gun")
	float GetFirstPersonLeftHandIKAlpha() const;

	/** 自分の画面の腕(銃を持っているときの一人称用のマネキン)のアニメーション BP。自分が操作していない・銃を持っていないなら「なし」 */
	UAnimInstance* GetFirstPersonGunAnimInstance() const;

	// ===== 一人称の腕をカメラにくっつける(B のやり方) =====
	// 銃を持っているときは、一人称用のマネキンをカメラの子どもにして、構えのアニメを流す。
	// → 上下を向いても、腕と銃がいつも画面の同じ場所に見える(Valorant・Apex と同じ形)

	/** 【自分の画面用】銃を持っているとき、一人称用のマネキンをカメラにくっつけるか。false = もう 1 つの方法(体のポーズを写す) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun")
	bool bAttachFirstPersonMeshToCamera = true;

	/**
	 * 【自分の画面用】銃を持っているときの、カメラから見た一人称用のマネキンの位置・回転。
	 * 腕と銃が画面のどこに見えるかは、ここで合わせる(X = 前、Y = 右、Z = 上。単位は cm)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun")
	FTransform FirstPersonGunMeshOffset = FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(-10.0f, 0.0f, -160.0f));

	/**
	 * 【自分の画面用】銃を持っているときの、カメラ(目)の場所。カプセル(当たり判定の筒)のまん中から見た cm(X = 前、Y = 右、Z = 上)。
	 * テンプレートのカメラは一人称用のマネキンの頭にくっついているので、そのままだとマネキンをカメラにくっつけられない(ぐるぐる回りになる)。
	 * そこで、銃を持っている間だけ、カメラをカプセルのこの場所にくっつけかえる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun")
	FVector FirstPersonGunCameraLocation = FVector(2.0f, 0.0f, 65.0f);

	/**
	 * 【調整用のコマンド】PIE 中にコンソール(@ キーなど)で「FPGunOffset 22.5 -4.6 -159.7」と打つと、
	 * First Person Gun Mesh Offset の場所(X = 前、Y = 右、Z = 上)をその場で変える(PIE を止めると元にもどる)。
	 * FPGunOffset・FPGunRotation・FPHandOffset・FPHandRotation・FPHandScale は、
	 * **今持っている銃** の数字(Weapon|First Person)を変える(その銃のスイッチ Use Own First Person Offsets も ON になる)
	 */
	UFUNCTION(Exec)
	void FPGunOffset(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPReloadArms -20 -20 0」と打つと、今持っている銃の、リロード中の腕のずれ(前・右・上)をその場で変える */
	UFUNCTION(Exec)
	void FPReloadArms(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPReloadArmsRot 15 -35 0」と打つと、今持っている銃の、リロード中の腕の向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPReloadArmsRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPMagazine X Y Z」と打つと、左手の中のマガジンの場所を変える(自分と同じ種類の銃ぜんぶ) */
	UFUNCTION(Exec)
	void FPMagazine(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPMagazineRot ピッチ ヨー ロール」と打つと、左手の中のマガジンの向きを変える */
	UFUNCTION(Exec)
	void FPMagazineRot(float Pitch, float Yaw, float Roll);

	/** この画面で見えている「手」のモデル(自分の画面なら一人称の腕・相手やボットなら体)。なければ「なし」 */
	USkeletalMeshComponent* GetVisibleHandMesh() const;

	/** 【調整用のコマンド】「FPGunRotation 0 -90 0」と打つと、First Person Gun Mesh Offset の向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPGunRotation(float Pitch, float Yaw, float Roll);

	/**
	 * 【調整用のコマンド】「FPHandOffset 0 0 0」と打つと、First Person Hand Offset(手から見た銃の場所)をその場で変える。
	 * 数字の向きは手の骨(hand_r)の向きなので、どれが前・上かは打って確かめる
	 */
	UFUNCTION(Exec)
	void FPHandOffset(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPHandRotation 0 0 0」と打つと、First Person Hand Offset の向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPHandRotation(float Pitch, float Yaw, float Roll);

	/**
	 * 【調整用のコマンド】「FPHandScale 0.5」と打つと、手から見た銃の大きさをその場で変える。
	 * さらに銃の Third Person Scale がかかる(レールガンは 2 倍なので、0.5 にすると一人称ではふつうの大きさ)
	 */
	UFUNCTION(Exec)
	void FPHandScale(float Scale);

	/**
	 * 【調整用のコマンド】「FPLeftHand 25 0 0」と打つと、今の銃の First Person Left Hand Location(左手でにぎる場所)をその場で変える。
	 * 銃から見た場所なので、どの数字が前・上かは打って確かめる
	 */
	UFUNCTION(Exec)
	void FPLeftHand(float X, float Y, float Z);

	/** 【自分の画面用】銃を持っているときの、一人称用のマネキンのアニメーション BP(例:ABP_FP_Rifle)。空なら変えない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun")
	TSubclassOf<UAnimInstance> FirstPersonGunAnimClass;

	/** 銃を持っていないとき(剣・素手・ほかのプレイヤー)の、一人称用のマネキンのアニメーション BP(例:ABP_FP_Unarmed)。空なら変えない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Gun")
	TSubclassOf<UAnimInstance> FirstPersonNoGunAnimClass;

	// ===== 一人称で剣を両手でにぎる =====
	// 剣を持っているときも、銃と同じように一人称用のマネキンをカメラの子どもにして、
	// アニメーション BP(ABP_FP_Sword)の Two Bone IK で、両手を剣の柄に引っぱる。
	// にぎる場所・構えの場所は剣の BP(BP_Sword)の Sword → First Person。
	// First Person Sword Anim Class が空のあいだは、そのまま(素手のアニメ・剣はカメラの Weapon Attach Offset)

	/** 【自分の画面用】剣を持っているときの、一人称用のマネキンのアニメーション BP(例:ABP_FP_Sword)。空ならもう 1 つの方法 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Sword")
	TSubclassOf<UAnimInstance> FirstPersonSwordAnimClass;

	/** 【自分の画面用】両手の IK の強さ(0 = 使わない・1 = ぴったり合わせる) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Weapon|First Person Sword", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FirstPersonSwordIKStrength = 1.0f;

	/**
	 * 剣の柄をにぎる手の場所と向き。**一人称用のマネキンの「Component Space」(マネキンの部品から見た場所)** で答える。
	 * bLeftHand = true なら左手、false なら右手。
	 * アニメーション BP で Break Transform → Location を Two Bone IK の Effector Location(Effector Location Space = Component Space)に、
	 * Rotation を Transform (Modify) Bone の Rotation(Rotation Space = Component Space)に使う
	 */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon|First Person Sword")
	FTransform GetFirstPersonSwordHandIKTransform(bool bLeftHand) const;

	/** 両手の IK をどれだけ効かせるか(0〜1)。剣を持っていなければ 0 */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon|First Person Sword")
	float GetFirstPersonSwordIKAlpha() const;

	/** 【調整用のコマンド】「FPSwordStance 40 -12 -28」:今の剣の構えの場所(カメラから見た X 前・Y 右・Z 上)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordStance(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordStanceRot 40 25 0」:今の剣の構えの向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordStanceRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordRightHand 4 0 0」:右手でにぎる場所(にぎる所から見た X 剣の先のほう)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordRightHand(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordRightHandRot 0 0 0」:右手の向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordRightHandRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordLeftHand -7 0 0」:左手でにぎる場所をその場で変える */
	UFUNCTION(Exec)
	void FPSwordLeftHand(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordLeftHandRot 0 0 0」:左手の向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordLeftHandRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordIK 0」:両手の IK の強さをその場で変える(0 = 止める・1 = ぴったり)。剣の見え方だけを見たいときに 0 */
	UFUNCTION(Exec)
	void FPSwordIK(float Strength);

	/**
	 * 【調整用のコマンド】「FPSwordArms 30 16 -169」:剣を持っているときの腕(一人称用のマネキン)の場所を、カメラから見た X 前・Y 右・Z 上 でその場で変える。
	 * 剣の First Person Gun Mesh Offset に入る(剣のスイッチ Use Own First Person Offsets も ON になる)
	 */
	UFUNCTION(Exec)
	void FPSwordArms(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordArmsRot 0 -105 0」:剣を持っているときの腕の向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordArmsRot(float Pitch, float Yaw, float Roll);

	// ===== 剣の 4 つの振り方の調整用 =====
	// Number = 振り方の番号(1〜4 = ①〜④)、EndFlag = 0 なら始まり・1 なら終わり

	/** 【調整用のコマンド】「FPSwordSwing 1 0 40 28 2」:① の始まりの場所(カメラから見た X 前・Y 右・Z 上)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordSwing(int32 Number, int32 EndFlag, float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordSwingAngle 1 1 -150」:① の終わりの角度(構えの剣を画面の上で回す度。プラス = 時計回り)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordSwingAngle(int32 Number, int32 EndFlag, float Angle);

	/** 【調整用のコマンド】「FPSwordSwingShow 1 0」:① の始まりの形で剣を止めて見せる。「FPSwordSwingShow 0 0」で止めるのをやめる */
	UFUNCTION(Exec)
	void FPSwordSwingShow(int32 Number, int32 EndFlag);

	// ===== 剣のガードの形の調整用 =====

	/** 【調整用のコマンド】「FPSwordGuard 45 15 -18」:ガードのときの剣の場所(カメラから見た X 前・Y 右・Z 上)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuard(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordGuardAngle -110」:ガードのときの角度(構えの剣を画面の上で回す度。プラス = 時計回り)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardAngle(float Angle);

	/** 【調整用のコマンド】「FPSwordGuardRot 0 0 180」:ガードの形で、さらに剣そのものを回す向き(ピッチ・ヨー・ロール。ロール = 刃の向きが変わる)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordGuardArms 15 16 -169」:ガードのときの腕の場所(カメラから見た X 前・Y 右・Z 上)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardArms(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordGuardArmsRot 0 -105 0」:ガードのときの腕の向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardArmsRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordGuardLeftHand 33 -18 8」:ガードのときに左手を当てる場所(にぎる所から見た X 剣の先のほう)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardLeftHand(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordGuardLeftHandRot -90 30 180」:ガードのときの左手の向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordGuardLeftHandRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordGuardShow 1」:右クリックを押さなくても、ガードの形で止めて見せる。「FPSwordGuardShow 0」でやめる */
	UFUNCTION(Exec)
	void FPSwordGuardShow(int32 ShowFlag);

	/** 【調整用のコマンド】「FPSwordGuardSpark」:真正面から撃たれたことにして、自分の画面だけで火花と金属の音を出す */
	UFUNCTION(Exec)
	void FPSwordGuardSpark();

	// ===== F の横振りの調整用(同じ日に「ぐるっと回す」形に変えた) =====
	// 向き(Yaw)は、上から見て 0 = 前・プラス = 右・マイナス = 左

	/** 【調整用のコマンド】「FPSwordCleaveCenter 0 0 -20」:回る中心(カメラから見た X 前・Y 右・Z 上)をその場で変える。Z が手の高さ */
	UFUNCTION(Exec)
	void FPSwordCleaveCenter(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordCleaveYaw 110 -100」:振り始めと振り終わりの向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordCleaveYaw(float StartYaw, float EndYaw);

	/** 【調整用のコマンド】「FPSwordCleaveReach 25 55 60」:まげた腕の長さ・伸ばしきった腕の長さ・伸ばしきる向き をその場で変える */
	UFUNCTION(Exec)
	void FPSwordCleaveReach(float StartReach, float FullReach, float FullReachYaw);

	/** 【調整用のコマンド】「FPSwordCleaveBlade 17 10 115」:腕から見た剣の向き(ピッチ・ヨー・ロール)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordCleaveBlade(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordCleaveShow 1 0」:横振りの始まりの形で剣を止めて見せる(「1 1」なら終わり)。「FPSwordCleaveShow 0 0」でやめる */
	UFUNCTION(Exec)
	void FPSwordCleaveShow(int32 ShowFlag, int32 EndFlag);

	/** 【調整用のコマンド】「FPSwordCleaveAt 45」:横振りのとちゅうの向き(この例は右 45 度)で剣を止めて見せる。「FPSwordCleaveShow 0 0」でやめる */
	UFUNCTION(Exec)
	void FPSwordCleaveAt(float Yaw);

	// ===== 弧の切りかえと傾き(左クリックも弧で振るようにしたため) =====
	// 上の FPSwordCleave〜 のコマンドは、FPSwordArcEdit で選んだ弧を変える(最初は 0 = F の横振り)

	/** 【調整用のコマンド】「FPSwordArcEdit 1」:FPSwordCleave〜 で変える弧を選ぶ(0 = F の横振り・1 = 左クリック ① の弧(② はその逆)・2 = ③ の弧(④ はその逆)) */
	UFUNCTION(Exec)
	void FPSwordArcEdit(int32 Target);

	/** 【調整用のコマンド】「FPSwordCleaveTilt 40」:選んだ弧の傾き(度。プラス = 右がわが上がる)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordCleaveTilt(float Tilt);

	// ===== Q のワープ斬りの調整用 =====
	// 場所はカメラから見た X 前・Y 右・Z 上、角度は構えの剣を画面の上で回す度(左クリックの FPSwordSwing と同じ考え方)

	/** 【調整用のコマンド】「FPSwordWarp 0 40 12 -10」:ワープ斬りの始まり(0)か終わり(1)の場所をその場で変えて、その形で止めて見せる */
	UFUNCTION(Exec)
	void FPSwordWarp(int32 EndFlag, float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordWarpAngle 0 -25」:ワープ斬りの始まり(0)か終わり(1)の角度をその場で変えて、その形で止めて見せる */
	UFUNCTION(Exec)
	void FPSwordWarpAngle(int32 EndFlag, float Angle);

	/** 【調整用のコマンド】「FPSwordWarpRot 1 0 0 30」:ワープ斬りの始まり(0)か終わり(1)で、さらに剣そのものを回す向き(ピッチ・ヨー・ロール)をその場で変えて、その形で止めて見せる */
	UFUNCTION(Exec)
	void FPSwordWarpRot(int32 EndFlag, float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordWarpShow 1 0」:ワープ斬りの始まりの形で剣を止めて見せる(「1 1」なら終わり)。カメラも下げたまま。「FPSwordWarpShow 0 0」でやめる */
	UFUNCTION(Exec)
	void FPSwordWarpShow(int32 ShowFlag, int32 EndFlag);

	/** 【調整用のコマンド】「FPSwordWarpCrouch 25」:振りかぶるときにカメラを下げる深さ(cm)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordWarpCrouch(float Depth);

	/** 【調整用のコマンド】「FPSwordWarpArms 15 16 -169」:ワープ斬りのときの腕の場所(カメラから見た X 前・Y 右・Z 上)をその場で変える */
	UFUNCTION(Exec)
	void FPSwordWarpArms(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordWarpArmsRot 0 -105 0」:ワープ斬りのときの腕の向きをその場で変える */
	UFUNCTION(Exec)
	void FPSwordWarpArmsRot(float Pitch, float Yaw, float Roll);

	// ===== 剣の大きさ・厚みの調整用 =====

	/**
	 * 【調整用のコマンド】「FPSwordSize 2.5 2 1.2 2.5」:相手から見た剣の大きさ(Third Person Scale)・刃の厚みの倍率・刃の幅の倍率・
	 * 自分の画面の剣の大きさ(First Person Scale)をその場で変える。3 つめ(幅)を書かなければ 1 倍、4 つめを書かなければ今のまま。
	 * この PIE の画面(世界)にある剣ぜんぶ(だれが持っている剣も)と、地面に刺さった剣に効く。
	 * 相手の剣を見るときは、相手を見ている方の画面で打つ
	 */
	UFUNCTION(Exec)
	void FPSwordSize(float LengthScale, float ThicknessScale, float WidthScale = 1.0f, float FirstPersonScale = 0.0f);

	// ===== 斬撃のエフェクトの調整用のコマンド =====
	// 次に出る斬撃から効く。この PC だけ(PIE の画面はぜんぶ同じ)。BP の数字は変わらないので、決まったら set_sword_slash_effect.py に書く

	/** 【調整用のコマンド】「FPSwordSlashFXRot P Y R」:斬撃のエフェクトの向き(斬撃から見た向き。Effect Rotation) */
	UFUNCTION(Exec)
	void FPSwordSlashFXRot(float Pitch, float Yaw, float Roll);

	/** 【調整用のコマンド】「FPSwordSlashFXOffset X Y Z」:斬撃のエフェクトのずれ(斬撃から見た場所。X = 前・Y = 右・Z = 上。Effect Offset) */
	UFUNCTION(Exec)
	void FPSwordSlashFXOffset(float X, float Y, float Z);

	/** 【調整用のコマンド】「FPSwordSlashFXTime 秒」:出てから何秒でエフェクトを止めるか(0 = 止めない。Effect Freeze Time) */
	UFUNCTION(Exec)
	void FPSwordSlashFXTime(float Seconds);

	/** 【調整用のコマンド】「FPSwordSlashFXFreeze 名前,名前」:止めるエミッター(, で区切る・空白なし)。all = エフェクトぜんぶを止める */
	UFUNCTION(Exec)
	void FPSwordSlashFXFreeze(const FString& EmitterNames);

	/** 【調整用のコマンド】「FPSwordSlashFXReset」:調整用の数字をやめて、BP の数字にもどす */
	UFUNCTION(Exec)
	void FPSwordSlashFXReset();

	/** 今持っている武器(サーバーで作られて、全員の PC に届く) */
	UPROPERTY(ReplicatedUsing = OnRep_CurrentWeapon, VisibleInstanceOnly, BlueprintReadOnly, Category = "Character|Weapon")
	TObjectPtr<AWeaponBase> CurrentWeapon;

	// ===== チーム =====

	/**
	 * チーム番号(0 = プレイヤー側、1 = 相手側)。同じチームどうしは、ボットが狙わない。
	 * ラウンド制では GameMode が出現させるときに上書きする
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Character|Team")
	int32 TeamId = 0;

	/**
	 * ボットの名前(例:BOT 1)。GameMode がボットを出すときに入れる(全員の PC に送られる)。
	 * 空なら「BOT」。人間のプレイヤーは PlayerState の名前を使うので、使わない
	 */
	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Character|Team")
	FString BotDisplayName;

	/**
	 * ボットの戦績の Key(マイナスの番号。サーバーだけで使う)。
	 * ボットは毎ラウンド出し直されるので、同じ番号を付けて、試合を通して同じ行に数える
	 */
	int32 BotScoreKey = 0;

	// ===== 足音。空のままなら鳴らない =====
	// 足音はネットで送らない。それぞれの PC で「地面の上をどれだけ動いたか」を見て鳴らす

	/** 足音。何個か入れると、毎回ランダムに 1 つ選ぶ。初期設定は 4m まで同じ大きさ・25m まで聞こえる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Sound")
	FFPSSound FootstepSound = FFPSSound(EFPSSoundCategory::Footstep, 4.0f, 25.0f);

	/** 何 cm 歩くごとに 1 回足音を鳴らすか(200 = 2m ごと) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Sound", meta = (ClampMin = "10.0"))
	float FootstepDistance = 200.0f;

	/** これより遅いと足音を鳴らさない(cm/秒。ゆっくり歩けば足音を消せる、にしたいときは上げる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Sound", meta = (ClampMin = "0.0"))
	float FootstepMinSpeed = 150.0f;

	/**
	 * 今、足音が出るような動き方をしているか(地面の上を Footstep Min Speed より速く動いている)。
	 * ボットが「敵の足音が聞こえるか」を調べるのに使う(音が入っていなくても、動きだけで決める)
	 */
	UFUNCTION(BlueprintPure, Category = "Character|Sound")
	bool IsMakingFootstepNoise() const;

	/** 着地の音(ジャンプや段差から落ちて、地面に着いたとき)。初期設定は 30m まで聞こえる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Sound")
	FFPSSound LandSound = FFPSSound(EFPSSoundCategory::Footstep, 4.0f, 30.0f);

	/** これより短い時間しか落ちていなければ、着地の音を鳴らさない(秒。小さな段差で鳴らないように) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Sound", meta = (ClampMin = "0.0"))
	float LandSoundMinFallTime = 0.3f;

	// ※ 自分の足音の大きさは、設定画面で変える(FPSSound::GetOwnFootstepVolume)

	// ===== 敵と味方の見分け(自分から見て 味方 = 青、敵 = 赤) =====

	/**
	 * 味方の頭の上に出すマーク。画面に直接描くので、壁の向こうにいても見える。
	 * 位置(高さ)は、Blueprint のビューポートでこのコンポーネントを動かして調整できる
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Character|Team")
	TObjectPtr<UWidgetComponent> TeamMarker;

	/** 味方の頭の上に出すウィジェット(WBP_AllyMarker)。空ならマークを出さない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Team")
	TSubclassOf<UUserWidget> AllyMarkerWidgetClass;

	/** 体に重ねて、ふちを光らせるマテリアル(M_TeamOverlay)。空なら色を付けない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Team")
	TObjectPtr<UMaterialInterface> TeamOverlayMaterial;

	/** Team Overlay Material の中の、色のパラメーターの名前 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Team")
	FName TeamColorParameterName = TEXT("TeamColor");

	/** 味方の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Team")
	FLinearColor AllyColor = FLinearColor(0.1f, 0.5f, 1.0f);

	/** 敵の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Team")
	FLinearColor EnemyColor = FLinearColor(1.0f, 0.1f, 0.05f);

	/** 「画面を見ている自分」から見て、このキャラクターは 自分 / 味方 / 敵 のどれか(この PC での見え方) */
	UFUNCTION(BlueprintPure, Category = "Character|Team")
	ETeamRelation GetTeamRelationToLocalPlayer() const;

	/** 自分との関係(味方 / 敵 など)が変わったときに呼ばれる(Blueprint で見た目を足したいときに使う) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Character|Team")
	void OnTeamRelationChanged(ETeamRelation NewRelation);

	// ===== 倒されたとき =====

	/** 倒されたときに体をぐったりさせる(ラグドール) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Death")
	bool bRagdollOnDeath = true;

	/** 倒されてから何秒後に消えるか。0 以下なら消えない(プレイヤー向け) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Death")
	float DestroyDelayAfterDeath = 0.0f;

	// ===== 真っ二つ(F のぶった切りで倒されたとき) =====
	// F で倒されたときだけ、全員の PC で、見えないマネキンをもう 1 つ作って、上半身用 / 下半身用に分ける。
	//   上半身 = 今のマネキン(脚の物理を切る)+ Body Mesh(上半身のモデルに付けかえる)
	//   下半身 = 新しく作るマネキン(背骨から上の物理を切る)+ 新しく作る見た目(下半身のモデル)

	/** チームごとの上半身のモデル(SK_Mimi_A_Upper・SK_Mimi_B_Upper)。順番は Team Body Skins と同じにする。空なら真っ二つにしない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TArray<TObjectPtr<USkeletalMesh>> TeamBodyUpperSkins;

	/** チームごとの下半身のモデル(SK_Mimi_A_Lower・SK_Mimi_B_Lower)。順番は Team Body Skins と同じにする。空なら真っ二つにしない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TArray<TObjectPtr<USkeletalMesh>> TeamBodyLowerSkins;

	/** 上半身用のマネキンで、物理を切る骨(その骨から先の物理がなくなる)。脚の付け根の 2 本 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TArray<FName> UpperHalfCutBones = { FName(TEXT("thigh_l")), FName(TEXT("thigh_r")) };

	/** 下半身用のマネキンで、物理を切る骨。背骨の 1 番目(ここから上が全部なくなる) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TArray<FName> LowerHalfCutBones = { FName(TEXT("spine_01")) };

	/** 上半身を、斬った向き(斬った人から見て前)へ飛ばす速さ(cm/秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	float UpperHalfLaunchSpeed = 400.0f;

	/** 上半身を、上へ飛ばす速さ(cm/秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	float UpperHalfLaunchUpSpeed = 300.0f;

	/** 下半身を、斬った向きへ飛ばす速さ(cm/秒)。上半身より小さくして、その場にくずれ落ちるようにする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	float LowerHalfLaunchSpeed = 100.0f;

	// 飛んでいる最中に、後ろへ倒れるように回して、落ちたときに上を向くようにする

	/** 上半身を後ろへ回す速さ(度/秒)。0 なら回さない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	float UpperHalfSpinSpeed = 180.0f;

	/** 上半身を回すときの、まん中にする骨(マネキンの骨の名前) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FName UpperHalfSpinCenterBone = FName(TEXT("spine_03"));

	// ----- 切り口の光る円盤-----
	// エンジンの円柱(直径 100cm・高さ 100cm)をうすくつぶして、上半身と下半身の切り口に 1 枚ずつ付ける

	/** 円盤の形(最初はエンジンの円柱 /Engine/BasicShapes/Cylinder) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TObjectPtr<UStaticMesh> SliceDiscMesh;

	/** 円盤のマテリアル。色 Color と明るさ Brightness を持っていること(最初は斬撃と同じ M_LampGlow) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	TObjectPtr<UMaterialInterface> SliceDiscMaterial;

	/** 切り口の光の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FLinearColor SliceGlowColor = FLinearColor(0.4f, 0.9f, 1.0f, 1.0f);

	/** 切り口の光の明るさ(大きいほどまぶしい) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice", meta = (ClampMin = "0.0"))
	float SliceGlowBrightness = 20.0f;

	/** 円盤の大きさ(cm)。X = 前後の長さ・Y = 左右の長さ・Z = 厚さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FVector SliceDiscSize = FVector(20.0f, 28.0f, 0.5f);

	/** 円盤の場所を、背骨の向き(上がプラス)にずらす量(cm)。切れ目(ベルトのあたり)に合わせる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	float SliceDiscOffset = 0.0f;

	/** 円盤の場所の基準にする骨(切れ目にいちばん近い骨) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FName SliceDiscBone = FName(TEXT("spine_01"));

	/** 円盤の向き(背骨の向き)を決めるための、もう 1 本の骨(SliceDiscBone の 1 つ上) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FName SliceDiscUpBone = FName(TEXT("spine_02"));

	/** 上半身の円盤をくっつける骨(上半身用のマネキンの骨。物理が残っている骨にする) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FName UpperDiscAttachBone = FName(TEXT("spine_01"));

	/** 下半身の円盤をくっつける骨(下半身用のマネキンの骨。物理が残っている骨にする) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Slice")
	FName LowerDiscAttachBone = FName(TEXT("pelvis"));

	/** 真っ二つになったか(全員の PC で、それぞれ決まる) */
	UFUNCTION(BlueprintPure, Category = "Character|Slice")
	bool IsSlicedInHalf() const { return bSlicedInHalf; }

	/**
	 * サーバーで呼ぶ:F のぶった切りでダメージを与える「前」に、斬った向きを入れる(剣の CleaveHitNow から)。
	 * 倒れなかったら、すぐに 0 を入れて消す(同じフレームなので、ほかの PC には届かない)
	 */
	void SetCleaveSliceDirection(const FVector& Direction);

	// ===== Blueprint から呼べる関数 =====

	/**
	 * 引き金を引く(撃つボタンを押したとき)。クライアントで呼ぶと、サーバーにお願いが送られる。
	 * レールガンならチャージ開始、アサルトライフルなら Stop Fire を呼ぶまで連射
	 */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void StartFire();

	/** 引き金をはなす(撃つボタンをはなしたとき)。レールガンはチャージ中なら、チャージをやめる(撃たない) */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void StopFire();

	/** リロードする(リロードボタンを押したとき) */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void Reload();

	/**
	 * 武器を持ちかえる(サーバーでだけ動く)。今の武器を消して、NewWeaponClass の武器を作って持たせる。
	 * 武器を選ぶ画面で選んだときに、GameMode から呼ばれる
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Character|Weapon")
	void EquipWeapon(TSubclassOf<AWeaponBase> NewWeaponClass);

	// ===== スコープ =====

	/**
	 * スコープのボタン(右クリック)を押したとき。IA_Aim の Started からつなぐ。
	 * 「押しているあいだ」の設定ならのぞく。「切りかえ」の設定なら、のぞく / やめる を切りかえる
	 */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void AimPressed();

	/** スコープのボタンをはなしたとき。IA_Aim の Completed からつなぐ(「押しているあいだ」の設定ならやめる) */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void AimReleased();

	/** のぞく / やめる。スコープのない武器や、倒されているときは、のぞけない */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void SetAiming(bool bNewAiming);

	/** スコープをのぞいているか */
	UFUNCTION(BlueprintPure, Category = "Character|Weapon")
	bool IsAiming() const { return bIsAiming; }

	// ===== 拾い武器 =====

	/**
	 * 拾うボタン(E キー)を押したとき。IA_Interact の Started からつなぐ。
	 * クライアントで呼ぶと、サーバーに「拾いたい」が送られる(拾えるかはサーバーが決める)
	 */
	UFUNCTION(BlueprintCallable, Category = "Character|Pickup")
	void Interact();

	// ===== 剣 =====

	/** 剣のぶった切り(F キー)。剣を持っていなければ何もしない。クライアントで呼ぶと、サーバーにお願いが送られる */
	UFUNCTION(BlueprintCallable, Category = "Character|Sword")
	void SwordCleave();

	/** 剣のワープ(Q キー)。剣を持っていなければ何もしない。クライアントで呼ぶと、サーバーにお願いが送られる */
	UFUNCTION(BlueprintCallable, Category = "Character|Sword")
	void SwordWarp();

	/** 剣の決闘(G キー)。照準の先の敵を決闘の舞台に引きずりこむ。クライアントで呼ぶと、サーバーにお願いが送られる */
	UFUNCTION(BlueprintCallable, Category = "Character|Sword")
	void SwordDuel();

	/** 決闘の舞台にいるか(サーバーが決めて、全員の PC に送られる) */
	UFUNCTION(BlueprintPure, Category = "Character|Sword")
	bool IsInDuel() const { return bInDuel; }

	/** 決闘中にする / やめる(サーバーだけ。GameMode が呼ぶ) */
	void SetInDuel(bool bNewInDuel);

	/** Seconds 秒のあいだ、ダメージを受けないようにする(サーバーだけ。決闘から戻ったときの待ちぶせ対策) */
	void MakeInvulnerable(float Seconds);

	/** 今、無敵か(サーバーだけ) */
	bool IsInvulnerable() const;

	// ===== 決闘のアニメ =====
	// G → サーバーの GameMode が 2 人に役目を入れる(SetDuelIntroRole)→ 全員の PC で見た目を出す(OnRep_DuelIntroRole)
	//   引きずりこむ人:剣を地面に突き立てる + 足元から光の輪 + (自分の画面だけ)カメラを後ろへ。動けない
	//   引きずりこまれる人:足元から光の輪 +(自分の画面だけ)「決闘へ引きずりこまれる!」。動ける
	// → Duel Intro Time 秒後に、GameMode が役目を「なし」にもどして、決闘の舞台へ飛ばす

	/** 決闘のアニメの役目を入れる(サーバーだけ。GameMode が呼ぶ)。「なし」にすると、見た目を全部もどす */
	void SetDuelIntroRole(EDuelIntroRole NewRole);

	/** 今の決闘のアニメの役目(全員の PC で読める) */
	UFUNCTION(BlueprintPure, Category = "Character|Duel Intro")
	EDuelIntroRole GetDuelIntroRole() const { return DuelIntroRole; }

	/** 武器をくっつけ直す(剣が、アニメの間だけソケットを変えるときに呼ぶ。中身は UpdateWeaponAttachment) */
	void RefreshWeaponAttachment() { UpdateWeaponAttachment(); }

	/** 決闘のアニメ中か(引きずりこむ人・引きずりこまれる人のどちらか) */
	UFUNCTION(BlueprintPure, Category = "Character|Duel Intro")
	bool IsInDuelIntro() const { return DuelIntroRole != EDuelIntroRole::None; }

	// ----- 三人称のカメラ(引きずりこむ人の、自分の画面だけ)-----

	/** カメラの始まりの場所(cm)。体の向きから見て X = 前(マイナスで後ろ)・Y = 右・Z = 上。体のまん中(カプセルのまん中)から */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Duel Intro")
	FVector DuelCameraStartOffset = FVector(-260.0f, 110.0f, 90.0f);

	/** カメラの終わりの場所(cm)。Duel Camera Move Time 秒かけて、始まりから終わりへ、ゆっくり動く */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Duel Intro")
	FVector DuelCameraEndOffset = FVector(-200.0f, 160.0f, 40.0f);

	/** カメラが見る所(cm)。体の向きから見て。体の少し前(剣を突き立てる所と体のあいだ)を見る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Duel Intro")
	FVector DuelCameraLookAtOffset = FVector(60.0f, 0.0f, -20.0f);

	/** カメラが始まりから終わりへ動く時間(秒)。決闘のアニメの長さ(GameMode の Duel Intro Time)と同じくらいにする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Duel Intro", meta = (ClampMin = "0.1"))
	float DuelCameraMoveTime = 2.5f;

	/** 一人称のカメラから、後ろのカメラへ切りかえるのにかける時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Duel Intro", meta = (ClampMin = "0.0"))
	float DuelCameraBlendTime = 0.35f;

	// ----- 光の円盤(全員の PC で)-----
	// 引きずりこむ人の足元から、円盤が引きずりこまれる人の所まで広がる(円ぜんたいが光る)。
	// 2 人が決闘の舞台へ移ったら、逆に縮んで消える。形とマテリアルは詳細パネルで差しかえられる(Fab の素材など)

	/** 円盤の形(最初はエンジンの円柱 /Engine/BasicShapes/Cylinder。直径 100cm・高さ 100cm → 平らにつぶして使う) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro")
	TObjectPtr<UStaticMesh> DuelRingMesh;

	/** 円盤のマテリアル。色 Color と明るさ Brightness を持っていれば、下の色・明るさが入る(最初は斬撃と同じ M_LampGlow) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro")
	TObjectPtr<UMaterialInterface> DuelRingMaterial;

	/** 引きずりこまれる人が見つからないときの半径(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "10.0"))
	float DuelRingMaxRadius = 220.0f;

	/** 広がりきったときの半径 = 2 人の距離 + この長さ(cm。相手の足元がしっかり円の中に入るように) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "0.0"))
	float DuelRingExtraRadius = 100.0f;

	/** 円盤が広がりきるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "0.05"))
	float DuelRingExpandTime = 1.2f;

	/** 2 人が決闘の舞台へ移ったあと、円盤が縮んで消えるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "0.05"))
	float DuelRingShrinkTime = 0.5f;

	/** 円盤の厚み(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "0.1"))
	float DuelRingHeight = 2.0f;

	/** 円盤の光の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro")
	FLinearColor DuelRingColor = FLinearColor(0.7f, 0.3f, 1.0f, 1.0f);

	/** 円盤の光の明るさ(大きいほどまぶしい。円ぜんたいが光るので、輪のときの 25 より小さくした) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character|Duel Intro", meta = (ClampMin = "0.0"))
	float DuelRingBrightness = 3.0f;

	// ===== トラックのテレポート =====
	// T キーを押すと、Truck Teleport Charge Time 秒ためてから、自分のチーム側の箱型トラックの荷台へ飛ぶ(HP も回復)。
	// テレポートの目印(ATruckTeleportSpot)があるマップ(NEO新宿:ハイウェイ)だけ。1 ラウンドに Max Truck Teleport Uses 回。
	// ための間は動けるが、撃てない(剣も)。ボットは使わない。飛ばすか・どこに飛ばすかは、サーバーが決める

	/** トラックのテレポート(T キー)。クライアントで呼ぶと、サーバーにお願いが送られる */
	UFUNCTION(BlueprintCallable, Category = "Character|Truck Teleport")
	void TruckTeleport();

	/** 今、テレポートをためているか(サーバーが決めて、全員の PC に送られる) */
	UFUNCTION(BlueprintPure, Category = "Character|Truck Teleport")
	bool IsTruckTeleportCharging() const { return bTruckTeleportCharging; }

	/** このラウンドで、あと何回テレポートできるか(自分の PC とサーバーで正しい値) */
	UFUNCTION(BlueprintPure, Category = "Character|Truck Teleport")
	int32 GetTruckTeleportUsesLeft() const;

	/** ためる時間(秒)。この時間がたつと飛ぶ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport", meta = (ClampMin = "0.0"))
	float TruckTeleportChargeTime = 0.65f;

	/** 飛んだときに回復する HP(上限は HealthComponent の Max Health = 200) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport", meta = (ClampMin = "0.0"))
	float TruckTeleportHealAmount = 50.0f;

	/** 1 ラウンドに何回テレポートできるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport", meta = (ClampMin = "0"))
	int32 MaxTruckTeleportUses = 1;

	/**
	 * ための間と、飛ぶ場所・飛んだ先に出すエフェクト(初期値は Absorption FX の紫 NS_Absorption_Purple)。
	 * 色を変えたいときは、ほかの色(NS_Absorption_Blue など)を入れる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport")
	TObjectPtr<UNiagaraSystem> TruckTeleportEffect;

	/** エフェクトの大きさ(1.0 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport", meta = (ClampMin = "0.01"))
	float TruckTeleportEffectScale = 1.0f;

	/**
	 * 飛ぶ場所・飛んだ先のエフェクトを、何秒で止めるか(秒)。
	 * このエフェクトは「ずっと吸いこみつづける」ので、止めないと消えない。止めると、出ている粒が消えてからなくなる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport", meta = (ClampMin = "0.05"))
	float TruckTeleportEffectDuration = 1.0f;

	/** ための間に鳴らす音と、飛んだ先で鳴らす音(初期値は Absorption FX の S_Absorption) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport")
	FFPSSound TruckTeleportSound = FFPSSound(EFPSSoundCategory::Feedback, 5.0f, 40.0f);

	/**
	 * 飛んだ先で鳴らす音。空なら、上の TruckTeleportSound を鳴らす。
	 * 初期値は Freesound の teleport(Leszek_Szary・CC0)= S_TeleportArrive。
	 * 音のファイルそのものを 2 倍速にしてある(Tools/Python/import_freesound_sounds.py の SOUNDS で変えられる)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Truck Teleport")
	FFPSSound TruckTeleportArriveSound = FFPSSound(EFPSSoundCategory::Feedback, 5.0f, 40.0f);

	/**
	 * ダメージを受けるとき(サーバー)。剣でガード中なら、前からの攻撃のダメージを減らしてから、ふつうどおり受ける。
	 * (HealthComponent は、ここで減らしたあとのダメージを受け取る)
	 */
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	// ===== ヘッドショット =====
	// しくみ:弾(銃のライントレース)は、カプセルを通りぬけて、見えないマネキンの「骨ごとの当たり判定」(物理アセット)に当たる。
	// 当たった骨の名前が HeadBoneNames に入っていたら「頭に当たった」として、ダメージに HeadshotDamageMultiplier をかける。
	// 剣・空爆は「どこに当たったか」の情報がないダメージなので、頭にはならない

	/** 頭に当たったときのダメージの倍率(全部の銃で同じ。1.0 = ふつうと同じ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Headshot", meta = (ClampMin = "1.0", ClampMax = "10.0"))
	float HeadshotDamageMultiplier = 1.1f;

	/** 「頭」として数える骨の名前のリスト(マネキンの骨の名前。首もふくめたいなら neck_01 などを足す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Headshot")
	TArray<FName> HeadBoneNames = { FName(TEXT("head")) };

	/** BoneName(当たった骨の名前)が、頭の骨のリスト HeadBoneNames に入っているか */
	UFUNCTION(BlueprintPure, Category = "Character|Headshot")
	bool IsHeadBone(FName BoneName) const;

	/** 最後に受けたダメージが頭だったか(サーバーだけで正しい値。GameMode がキルログに印を出すのに使う) */
	bool WasLastDamageHeadshot() const { return bLastDamageWasHeadshot; }

	/** 近くにある、拾える武器(いちばん近いもの。なければ None)。どの PC でも使える(HUD の「E で拾う」に使う) */
	UFUNCTION(BlueprintPure, Category = "Character|Pickup")
	AWeaponPickup* FindNearbyPickup() const;

	/** 撃つ・チャージ・リロードを全部やめる(倒されたときなど。サーバーでだけ動く) */
	UFUNCTION(BlueprintCallable, Category = "Character|Weapon")
	void CancelFire();

	/** 倒されているか */
	UFUNCTION(BlueprintPure, Category = "Character")
	bool IsDead() const;

	/** 最後にダメージを受けた時刻(サーバーだけで正しい値。ボットが「撃たれたら気づく」のに使う) */
	float GetLastDamagedTime() const { return LastDamagedTime; }

	/** 最後にダメージを与えてきた相手の、そのときの場所(サーバーだけ) */
	FVector GetLastDamageSourceLocation() const { return LastDamageSourceLocation; }

	/** 画面に出す名前(プレイヤーなら名前、ボットなら BOT)。キルログなどで使う */
	UFUNCTION(BlueprintPure, Category = "Character")
	FString GetPlayerDisplayName() const { return GetMarkerName(); }

	/** 今は動けない時間か(準備画面や、ラウンド開始前のカウントダウン中など) */
	UFUNCTION(BlueprintPure, Category = "Character")
	bool IsMovementLocked() const;

	/** 移動の入力。動けない時間なら無視する */
	virtual void AddMovementInput(FVector WorldDirection, float ScaleValue = 1.0f, bool bForce = false) override;

	/** 視点の左右の入力。自分で操作しているプレイヤーなら、マウス感度をかける */
	virtual void AddControllerYawInput(float Val) override;

	/** 視点の上下の入力。自分で操作しているプレイヤーなら、マウス感度をかける */
	virtual void AddControllerPitchInput(float Val) override;

	/** 倒されたときに呼ばれる(「負け」の表示などを Blueprint で作る)。全員の PC で呼ばれる */
	UFUNCTION(BlueprintImplementableEvent, Category = "Character")
	void OnDied(AActor* Killer);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 毎フレーム:足音を鳴らすか調べる(全員の PC で) */
	virtual void Tick(float DeltaSeconds) override;

	/** 歩く・落ちる などが変わったとき:着地の音を鳴らす(全員の PC で呼ばれる) */
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	/** 足音を調べる(Tick から呼ぶ) */
	void UpdateFootsteps();

	/** 剣のガード中に、腕(一人称用のマネキン)をガードの場所へ寄せる(Tick から呼ぶ) */
	void UpdateFirstPersonSwordArms();

	/** 自分の画面で、銃のリロード中だけ、腕と銃を少しずらす(毎フレーム) */
	void UpdateFirstPersonReloadArms();

	/** リロードで腕をずらしたままか(終わったときに 1 回だけ元にもどすため) */
	bool bReloadArmsMoved = false;

	/** 剣のワープ斬りの振りかぶりで、カメラ(目)を下げる(Tick から呼ぶ) */
	void UpdateSwordCameraDip();

	/** 足元の位置(足音・着地の音を鳴らす場所) */
	FVector GetFeetLocation() const;

	/** 自分で操作しているキャラクターなら、自分の足音の大きさをかける */
	float GetFootstepVolumeScale() const;

	/** 操作する人(コントローラー)が変わったとき。サーバーでもクライアントでも呼ばれる */
	virtual void NotifyControllerChanged() override;

	/** ジャンプしてよいか。動けない時間はジャンプもできない */
	virtual bool CanJumpInternal_Implementation() const override;

	/** 武器を作る(サーバーだけ) */
	void SpawnWeapon();

	/** 武器を、この PC での見え方に合わせて「カメラ」か「体の手」にくっつける */
	void UpdateWeaponAttachment();

	/** クライアントに CurrentWeapon が届いたときに呼ばれる */
	UFUNCTION()
	void OnRep_CurrentWeapon();

	/**
	 * スコープをのぞいているか。自分の PC ではすぐ変わり、サーバーとほかの人には RPC とレプリケーションで届く。
	 * (サーバーはこれを見て、弾のブレを小さくする)
	 */
	UPROPERTY(ReplicatedUsing = OnRep_IsAiming, VisibleInstanceOnly, Category = "Character|Weapon")
	bool bIsAiming = false;

	UFUNCTION()
	void OnRep_IsAiming();

	/** サーバー RPC:「のぞいた / やめた」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	/** 持っている武器と、のぞいているかに合わせて、歩く速さを変える */
	void ApplyAimMoveSpeed();

	/** キャラクターの歩く速さ(1.0 = ふだんと同じ。1.1 = 1 割速い。プレイヤーとボットの両方にかかる。武器の倍率(SMG 1.1 など)とかけ算する) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Movement", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float MoveSpeedCharacter = 1.25f;

	/** のぞいていないときの歩く速さ(BeginPlay で覚える) */
	float BaseMaxWalkSpeed = 0.0f;

	/** サーバー RPC:クライアントから「撃ちたい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerStartFire();

	/** サーバー RPC:クライアントから「引き金をはなした」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerStopFire();

	/** サーバー RPC:クライアントから「リロードしたい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerReload();

	/** サーバー RPC:クライアントから「拾いたい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerInteract();

	/** サーバー RPC:剣のぶった切り */
	UFUNCTION(Server, Reliable)
	void ServerSwordCleave();

	/** サーバー RPC:剣のワープ */
	UFUNCTION(Server, Reliable)
	void ServerSwordWarp();

	/** サーバー RPC:剣の決闘 */
	UFUNCTION(Server, Reliable)
	void ServerSwordDuel();

	/** 決闘の舞台にいるか(サーバーが決めて、全員の PC に送られる) */
	UPROPERTY(Replicated)
	bool bInDuel = false;

	/** この時刻(秒)までは無敵(サーバーだけ) */
	float InvulnerableUntil = -1.0f;

	// ----- 決闘のアニメ-----

	/** 決闘のアニメの役目(サーバーが決めて、全員の PC に送る。届いたら OnRep_DuelIntroRole) */
	UPROPERTY(ReplicatedUsing = OnRep_DuelIntroRole)
	EDuelIntroRole DuelIntroRole = EDuelIntroRole::None;

	/** 役目が届いたとき(全員の PC で):見た目を出す / もどす */
	UFUNCTION()
	void OnRep_DuelIntroRole();

	/** 見た目を出す(光の輪・剣を突き立てる・カメラ) */
	void StartDuelIntroVisuals();
	/** 見た目をもどす(輪を消す・剣を手にもどす・カメラを一人称にもどす) */
	void StopDuelIntroVisuals();
	/** 毎フレーム:輪を広げる・カメラを動かす(Tick から呼ぶ) */
	void UpdateDuelIntroVisuals();
	/** 光の輪を作る */
	void SpawnDuelRing();
	/** 光の円盤を、半径 Radius の大きさにする */
	void LayoutDuelRing(float Radius);
	/** 円盤が広がりきったときの半径(引きずりこまれる人までの距離 + DuelRingExtraRadius。見つからなければ DuelRingMaxRadius) */
	float GetDuelRingTargetRadius() const;
	/** 毎フレーム:縮んでいる途中の円盤を小さくして、縮みきったら消す(Tick から呼ぶ) */
	void UpdateDuelRingShrink();
	/** 円盤を今すぐ消す */
	void DestroyDuelRing();
	/** 後ろのカメラを作って、画面をそちらに切りかえる(引きずりこむ人の、自分の画面だけ) */
	void StartDuelCamera();
	/** 画面を一人称のカメラにもどして、後ろのカメラを消す */
	void StopDuelCamera();
	/** 後ろのカメラの場所と向きを決める(Alpha = 0 で始まり、1 で終わりの場所) */
	void PlaceDuelCamera(float Alpha);

	/** この PC で、今どの役目の見た目を出しているか(もどすときに、何をもどすかを知るため) */
	EDuelIntroRole AppliedDuelIntroRole = EDuelIntroRole::None;

	/** 見た目を出し始めた時刻(この PC の時刻) */
	float DuelIntroVisualStartTime = -1.0f;

	/** 光の円盤の部品(出していないときは空) */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> DuelRingDisk;

	/** 光の円盤のまん中(引きずりこむ人の足元。アニメを始めたときの場所) */
	FVector DuelRingCenter = FVector::ZeroVector;

	/** 今の円盤の半径(cm。縮むときに、ここから小さくする) */
	float DuelRingRadius = 0.0f;

	/** 縮み始めた時刻(-1 = 縮んでいない) */
	float DuelRingShrinkStartTime = -1.0f;

	/** 後ろのカメラ(出していないときは空。この PC だけにある) */
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> DuelCamera;

	/** 後ろのカメラの基準(アニメを始めたときの、体の場所と向き。アニメ中は体が止まっているので、覚えておいた所を使う) */
	FVector DuelCameraPivot = FVector::ZeroVector;
	FRotator DuelCameraFacing = FRotator::ZeroRotator;

	// ----- トラックのテレポート -----

	/** サーバー RPC:「テレポートしたい」をサーバーに送る */
	UFUNCTION(Server, Reliable)
	void ServerTruckTeleport();

	/** テレポートをためているか(サーバーが決めて、全員の PC に送られる。変わったら OnRep_TruckTeleportCharging) */
	UPROPERTY(ReplicatedUsing = OnRep_TruckTeleportCharging)
	bool bTruckTeleportCharging = false;

	/** ためている・やめた が届いたとき(全員の PC)。ための間のエフェクトと音を出す / 消す */
	UFUNCTION()
	void OnRep_TruckTeleportCharging();

	/** このラウンドで何回テレポートしたか(サーバーが数えて、本人の PC にだけ送る。キャラクターは毎ラウンド作り直すので 0 にもどる) */
	UPROPERTY(Replicated)
	int32 TruckTeleportUsedCount = 0;

	/** ためはじめてから飛ぶまでのタイマー(サーバー) */
	FTimerHandle TruckTeleportTimerHandle;

	/** 今、テレポートをためはじめてよいか(サーバー) */
	bool CanStartTruckTeleport() const;

	/** ため終わったとき:トラックへ飛ばす(サーバー。タイマーから呼ばれる) */
	void FinishTruckTeleport();

	/** ための途中でやめる(サーバー。倒されたとき・決闘に引きずりこまれたとき)。回数は減らない */
	void CancelTruckTeleport();

	/**
	 * 目印のまわりで、体が入る場所を探す(サーバー)。見つかったら true で、OutLocation に体のまん中の場所を入れる。
	 * 目印に人がいたら、出口のほう・左右に 1 人ぶんずつずらして探す
	 */
	bool FindFreeTruckTeleportLocation(const ATruckTeleportSpot* Spot, FVector& OutLocation) const;

	/** 全員の PC で、飛ぶ場所(From)と飛んだ先(To)にエフェクトと音を出す */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastTruckTeleported(FVector From, FVector To);

	/** その場所にエフェクトを出して、Truck Teleport Effect Duration 秒後に止める(この PC だけ) */
	void SpawnTruckTeleportBurst(const FVector& Location);

	/** ための間のエフェクトと音を消す(この PC だけ) */
	void StopTruckTeleportChargeVisuals();

	/** ための間に体にくっつけて出しているエフェクト(この PC だけ) */
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> TruckTeleportChargeFX;

	/** ための間に鳴らしている音(この PC だけ) */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> TruckTeleportChargeSound;

	/**
	 * 持っている武器に Drop Pickup Class があれば、足もとにその拾い武器を落として、持っていた武器は消す(サーバーだけ)。
	 * 倒されたときに呼ぶ
	 */
	void DropCurrentWeaponPickup();

	/** HealthComponent の OnDeath から呼ばれる(全員の PC で呼ばれる) */
	UFUNCTION()
	void HandleDeath(AActor* DeadActor, AActor* Killer);

	// ----- 真っ二つ -----

	/** F のぶった切りで斬られた向き(横だけ・長さ 1)。0 なら「F で倒されていない」。サーバーが決めて全員の PC に送る */
	UPROPERTY(ReplicatedUsing = OnRep_CleaveSliceDirection)
	FVector_NetQuantizeNormal CleaveSliceDirection = FVector::ZeroVector;

	/** 斬った向きが届いたとき(クライアント)。倒れたあとに届いたら、ここで真っ二つにする */
	UFUNCTION()
	void OnRep_CleaveSliceDirection();

	/** 真っ二つにする(全員の PC で。HandleDeath か OnRep_CleaveSliceDirection から) */
	void SliceInHalf();

	/** マネキン(Mannequin)の、BoneNames に入っている骨から先の物理を切る */
	void CutPhysicsBelowBones(USkeletalMeshComponent* Mannequin, const TArray<FName>& BoneNames);

	/** 上半身 / 下半身を飛ばす速度(向き × 速さ)を返す */
	FVector GetSliceLaunchVelocity(bool bUpperHalf) const;

	/** 真っ二つで作った、下半身用の見えないマネキン */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SliceLowerMannequin;

	/** 真っ二つで作った、下半身の見た目 */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> SliceLowerBodyMesh;

	/** 切り口の円盤の、世界での場所・向き・大きさを計算する(今のマネキンの姿勢から) */
	FTransform GetSliceDiscTransform() const;

	/** 切り口の円盤を 1 枚作って、AttachTo の AttachBone にくっつける */
	UStaticMeshComponent* SpawnSliceDisc(USkeletalMeshComponent* AttachTo, FName AttachBone, const FTransform& DiscTransform);

	/** 上半身を、飛ぶ向きへ後ろに倒れるように回す */
	void SpinUpperHalf();

	/** 真っ二つで作った、切り口の円盤(上半身・下半身の 2 枚) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SliceDiscs;

	/**
	 * HP が変わったときに呼ばれる(サーバーだけでつないでいる)。
	 * ダメージなら、撃たれた人に「撃たれた方向」、撃った人に「ヒットマーカー」を知らせる
	 */
	UFUNCTION()
	void HandleHealthChanged(UHealthComponent* ChangedHealth, float NewHealth, float Delta, AActor* DamageCauser);

	/** 最後にダメージを受けた時刻と、ダメージを与えてきた相手の場所(HandleHealthChanged で入れる。サーバーだけ) */
	float LastDamagedTime = -1000.0f;
	FVector LastDamageSourceLocation = FVector::ZeroVector;

	/** 最後に受けたダメージが頭だったか(TakeDamage で入れる。サーバーだけ) */
	bool bLastDamageWasHeadshot = false;

	/**
	 * 頭の上のマークと体の色を、今の「自分との関係」に合わせる(0.25 秒ごとに呼ばれる)。
	 * チーム番号はネットで少し遅れて届くことがあるので、何度も調べ直す
	 */
	void UpdateTeamVisuals();

	/** 体(Mesh)に、関係に合った色を重ねる */
	void ApplyTeamOverlay(ETeamRelation Relation);

	/** チーム番号と GameState の Team Skin Offset から、Body Mesh のスキンを決めて付けかえる */
	void UpdateBodySkin();

	/** Body Mesh を使うときの準備:マネキンを見えなくして、Body Mesh の見え方をマネキンに合わせる(BeginPlay で 1 回) */
	void SetupBodyMesh();

	/** 一人称の腕の準備:一人称用のマネキンを探して、腕をくっつけて、マネキンを見えなくする(BeginPlay で 1 回) */
	void SetupFirstPersonArms();

	/** 一人称の腕を使っているか(一人称用のマネキンが見つかって、Team Arms Skins が入っていれば true) */
	bool IsUsingFirstPersonArms() const;

	/** 見つけた一人称用のマネキン(BP の FirstPersonMesh)。見つからなければ空(ボット) */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FirstPersonMannequin;

	/** 一人称用のマネキンを名前で探して返す(まだ探していなければ、ここで探す)。ないキャラ(ボット)は nullptr */
	USkeletalMeshComponent* FindFirstPersonMannequin();

	/** 自分の画面で武器をくっつける部品(Weapon Attach Component Name の名前。ふつうはカメラ)を探す。なければ nullptr */
	USceneComponent* FindWeaponAttachComponent() const;

	/**
	 * 一人称用のマネキンの、くっつき先とアニメーション BP を選びなおす。
	 * 自分が銃を持っている → カメラにくっつけて銃の構え。それ以外 → 元の場所にもどして素手
	 */
	void UpdateFirstPersonMeshForGun(bool bIsMyPlayer);

	// ===== 銃ごとの一人称の位置 =====

	/** 今の銃で使う「カメラから見た腕の場所」。銃が自分の数字を持っていれば(スイッチ ON)銃の数字、なければキャラクターの数字 */
	FTransform GetCurrentFirstPersonGunMeshOffset() const;

	/** 今の銃で使う「手から見た銃の場所」。銃が自分の数字を持っていれば(スイッチ ON)銃の数字、なければキャラクターの数字 */
	FTransform GetCurrentFirstPersonHandOffset() const;

	/**
	 * 調整用のコマンドで数字を変える「今の銃」を返す。銃を持っていなければ nullptr。
	 * その銃のスイッチが OFF なら、キャラクターの数字を写してから ON にする(打ったとたんに見た目が飛ばないように)
	 */
	AWeaponBase* PrepareGunForOffsetCommand();

	/** 調整用のコマンドのあとに、今の数字を画面の左上に出す */
	void ShowCurrentGunOffsets() const;

	// ===== 一人称で剣を両手でにぎる =====

	/** 自分の画面で、剣の構え(マネキンをカメラにくっつけて、両手の IK)を使うか。自分 + 剣 + First Person Sword Anim Class がある + カメラがある */
	bool ShouldUseFirstPersonSwordPose(bool bIsMyPlayer) const;

	/** 剣の調整用のコマンドで数字を変える「今の剣」。剣を持っていなければ nullptr */
	ASwordWeapon* GetHeldSword() const;

	/** 斬撃のエフェクトの調整用の数字を始める(初めてなら、今の剣の斬撃の BP の数字から) */
	FSwordSlashEffectDebug& StartSlashFXDebug() const;

	/** 斬撃のエフェクトの調整用の数字を、コマンドの形で画面の左上と出力ログに出す */
	void ShowSlashFXDebug() const;

	/**
	 * 腕の場所のコマンド(FPSwordArms)で数字を変える「今の剣」。剣を持っていなければ nullptr。
	 * 剣のスイッチが OFF なら、キャラクターの腕の数字を写してから ON にする(打ったとたんに腕が飛ばないように)
	 */
	ASwordWeapon* PrepareSwordForArmsCommand();

	/** 剣の調整用のコマンドのあとに、今の剣の数字を画面の左上に出す */
	void ShowCurrentSwordOffsets() const;

	/** 剣の振り方の調整用のコマンドのあとに、4 つの振り方の数字を画面の左上と出力ログに出す */
	void ShowCurrentSwordSwings() const;

	/** 剣のガードの調整用のコマンドのあとに、ガードの形と左手の数字を画面の左上と出力ログに出す */
	void ShowCurrentSwordGuard() const;

	/** 剣の横振りの調整用のコマンドのあとに、横振りの数字を画面の左上と出力ログに出す */
	void ShowCurrentSwordCleave() const;

	/** FPSwordCleave〜 のコマンドで変える弧(0 = F の横振り・1 / 2 = 左クリックのななめの弧。FPSwordArcEdit で選ぶ) */
	int32 SwordArcEditTarget = 0;

	/** 今持っている剣の、SwordArcEditTarget の弧そのもの(剣がない・番号がないときは nullptr) */
	FSwordCleaveArc* GetSwordArcForTuning() const;

	/** 剣のワープ斬りの調整用のコマンドのあとに、ワープ斬りの数字を画面の左上と出力ログに出す */
	void ShowCurrentSwordWarp() const;

	/** 一人称用のマネキンの元のくっつき先(カメラからもどすときに使う) */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> FirstPersonMeshHomeParent;

	/** 一人称用のマネキンの元のソケットと位置(カメラからもどすときに使う) */
	FName FirstPersonMeshHomeSocket = NAME_None;
	FTransform FirstPersonMeshHomeTransform;

	/** 元の場所をもう覚えたか */
	bool bFirstPersonMeshHomeSaved = false;

	/** カメラの元のくっつき先・ソケット・位置(銃を持っている間だけカプセルにくっつけかえるので、もどすときに使う) */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> CameraHomeParent;
	FName CameraHomeSocket = NAME_None;
	FTransform CameraHomeTransform;
	bool bCameraHomeSaved = false;

	/**
	 * 【自分の画面用】今、カメラを何 cm 下げてあるか(剣のワープ斬りで姿勢を低くする)。
	 * 毎フレーム「下げたい深さ」とのちがいだけカメラを動かす。カメラの場所を入れ直したとき(UpdateFirstPersonMeshForGun)は 0 にもどす
	 */
	float AppliedCameraDip = 0.0f;

	/** 見た目の体(Body Mesh を使っていれば Body Mesh、なければ Mesh)。銃をくっつける・色を重ねるのに使う */
	USkeletalMeshComponent* GetVisibleBody() const;

	/** マークに出す名前(プレイヤーなら名前、ボットなら BOT) */
	FString GetMarkerName() const;

private:
	/** HandleDeath を 2 回実行しないための印 */
	bool bDeathHandled = false;

	/** 真っ二つにしたか(2 回しないための印) */
	bool bSlicedInHalf = false;

	/** UpdateTeamVisuals を呼ぶタイマー */
	FTimerHandle TeamVisualsTimerHandle;

	/** 前回調べたときの関係(変わったときだけ色を変えるため) */
	ETeamRelation CachedTeamRelation = ETeamRelation::Unknown;

	/** 前回マークに入れた名前 */
	FString CachedMarkerName;

	/** 色を変えられるようにした、Team Overlay Material のコピー */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TeamOverlayMID;

	/** 前のフレームの位置(足音のため、地面の上を動いた距離を数える) */
	FVector LastFootstepLocation = FVector::ZeroVector;
	bool bHasLastFootstepLocation = false;

	/** 前の足音から歩いた距離(cm) */
	float DistanceSinceFootstep = 0.0f;

	/** 落ち始めた時刻(着地の音を鳴らすかを決めるため) */
	float FallStartTime = -1.0f;
};
