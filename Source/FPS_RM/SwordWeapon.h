// SwordWeapon.h
// 剣(延長戦で出る拾い武器)。
//   - 左クリック:斬撃を飛ばす(ASwordSlashProjectile。まっすぐ飛んで、当たった敵にダメージ)
//   - 右クリック:ガード(前からの攻撃だけ、ダメージに Guard Damage Multiplier をかける。0 = 無敵)
//       ※ しくみはスコープと同じ「のぞく(IsAiming)」を使い回している(剣にはスコープがないので)
//   - F キー:ぶった切り(大きく横に振って、目の前の近くの敵を一撃)
//   - Q キー:ワープ(照準の先が、ボットの歩ける所(ナビメッシュ)なら、そこへ移動)
//   - G キー:決闘(剣 1 本につき 1 回。相手を 1対1 の舞台に引きずりこむ)
//   - モデルは SF の大剣(sci_fi_greatsword)を小さくして使う。長い向きを自動で調べて、手元からまっすぐ前に向ける
//
// 【ネット対戦】斬撃を出す・ぶった切りの当たり判定・ワープ・待ち時間は、全部サーバーが決める。振る見た目は全員の PC で出す

#pragma once

#include "CoreMinimal.h"
#include "WeaponBase.h"
#include "FPSPlayerCameraManager.h"   // 画面のゆれの入れ物 FFPSScreenShake を使うため
#include "SwordWeapon.generated.h"

class ASwordSlashProjectile;
class UAnimSequenceBase;
class UAnimMontage;
class UAnimInstance;
class UStaticMeshComponent;

/** 剣が今している動き(見た目だけ) */
UENUM()
enum class ESwordPose : uint8
{
	Idle,
	Swing,
	Cleave,
	WarpSlash,
	WarpStrike
};

/**
 * 【自分の画面用】左クリックの振り方 1 つぶん。
 * 「始まり」から「終わり」へ剣を振る。場所はカメラから見た cm(X 前・Y 右・Z 上。構えの FPSwordStance と同じ)。
 * 角度は「構えの剣を、画面の上でどれだけ回すか」(度。0 = 構えと同じ向き・プラス = 時計回り・マイナス = 反時計回り)。
 * 始まりから終わりへは、角度の数字のとおりに回る(-150 → 25 なら、時計回りに 175 度)
 */
USTRUCT(BlueprintType)
struct FSwordSwingShape
{
	GENERATED_BODY()

	/** 振り始める場所(カメラから見た cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FVector StartLocation = FVector(45.0f, 17.0f, -15.0f);

	/** 振り始めるときの角度(度。0 = 構えと同じ向き・プラス = 時計回り) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float StartAngle = 0.0f;

	/** 振り終わる場所(カメラから見た cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FVector EndLocation = FVector(45.0f, 17.0f, -15.0f);

	/** 振り終わるときの角度(度) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float EndAngle = 0.0f;

	/** 振り始めるときに、さらに剣そのものを回す向き(ピッチ・ヨー・ロール。ガードの FirstPersonGuardRotation と同じ考え方) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FRotator StartRotation = FRotator::ZeroRotator;

	/** 振り終わるときに、さらに剣そのものを回す向き */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FRotator EndRotation = FRotator::ZeroRotator;
};

/**
 * 【自分の画面用】F の横振りの形。
 * 時計の針のように、自分(Center)を中心にぐるっと回して振る。上から見て、右の横(StartYaw)→ 前 → 左の横(EndYaw)。
 * 剣の場所 = 手の場所 = 「Center から、今の向きへ、腕の長さ(Reach)だけ進んだ所」。
 * 腕は振りかぶりではまげていて(StartReach)、FullReachYaw の向きまで来たら伸ばしきる(FullReach)。
 * 腕から見た剣の向き(BladeRotation)は、振っている間ずっと同じ(手首は動かさない)。
 * 向き(Yaw)の数字は、上から見て 0 = 前・プラス = 右・マイナス = 左(90 = 真右・-90 = 真左)
 */
USTRUCT(BlueprintType)
struct FSwordCleaveArc
{
	GENERATED_BODY()

	/** 回る中心(カメラから見た cm。X 前・Y 右・Z 上)。胸のあたり。Z が手の高さになる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FVector Center = FVector(0.0f, 0.0f, -20.0f);

	/** 振り始めの向き(度。上から見て 0 = 前・プラス = 右)。右の横より少し後ろ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float StartYaw = 110.0f;

	/** 振り終わりの向き(度。マイナス = 左)。剣の先が左の横に届くくらい */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float EndYaw = -100.0f;

	/** 振り始めの腕の長さ(cm)。腕をまげているので短い */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float StartReach = 25.0f;

	/** 伸ばしきったときの腕の長さ(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float FullReach = 55.0f;

	/** どの向きまで来たら、腕を伸ばしきるか(度)。剣が画面に入る少し前(画面のはしは 50 度くらい) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float FullReachYaw = 60.0f;

	/**
	 * 腕から見た剣の向き(ピッチ・ヨー・ロール)。振っている間ずっと同じ。
	 * 0 0 0 なら、剣の先が腕の向き(外がわ)をまっすぐ向く。ヨーをプラスにすると、剣の先が「振ってきたがわ」(うしろ)へかたむく。
	 * ロールで刃の向き(刃で切るか、平らな面で切るか)を回す
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FRotator BladeRotation = FRotator(17.0f, 10.0f, 115.0f);

	/**
	 * 弧の傾き(度)。弧を「カメラの奥へ向かう軸」のまわりに傾ける。
	 * 0 = 水平(F の横振り)・プラス = 右がわが上がる(右上 → 左下のななめ振り)・マイナス = 左がわが上がる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	float PlaneTilt = 0.0f;
};

/**
 * 【相手から見た体】体(見えないマネキン)の上半身に流すアニメ 1 つぶん。
 * Mixamo の大剣のアニメをマネキン用に変換したもの(Content/FPS_RM/Animations/Mixamo/Manny/)を入れる。
 * 剣が当たる瞬間と、アニメで剣が通る瞬間をそろえるために、「何秒目から流すか」と「速さ」を決める。
 * 数字は Tools/Python/set_sword_body_anims.py で入れる
 */
USTRUCT(BlueprintType)
struct FSwordBodyAnim
{
	GENERATED_BODY()

	/** 流すアニメ(空なら流さない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	TObjectPtr<UAnimSequenceBase> Animation = nullptr;

	/** アニメの何秒目から流すか(0 = 最初から) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float StartTime = 0.0f;

	/** 流す速さ(1 = ふつう・2 = 2 倍速) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.05"))
	float PlayRate = 1.0f;

	/** 何秒流したら次のアニメ(構え・ガード)へもどすか(ゲームの秒。0 = アニメの最後まで) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float Duration = 0.0f;

	/** 前のアニメから、何秒かけて切りかえるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.1f;

	/** 終わるときに、何秒かけて次のアニメへ切りかえるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	// ===== 速さをゲームの時間に合わせる =====
	// Anim Hit Time を入れると、「アニメで剣が通る秒」が「ゲームで当たる瞬間」に重なるように、
	// C++ が流す瞬間に速さ(PlayRate)を計算する(上の Play Rate は使わない)。
	// → BP_Sword の振りかぶりの時間などを変えるだけで、アニメの速さもいっしょに変わる

	/** アニメで剣が通る秒(0 = 使わない。上の Play Rate のまま流す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float AnimHitTime = 0.0f;

	/** アニメの何秒目まで流すか(0 = 使わない。上の Duration のまま)。Anim Hit Time を使うときだけ効く */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float AnimEndTime = 0.0f;

	/**
	 * このアニメの間だけ、剣をくっつける体のソケット(空 = いつもの SwordSocket)。
	 * 体(SKEL_Mimi_A)にこの名前のソケットがなければ、いつもの SwordSocket のまま
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword")
	FName SocketName = NAME_None;

	// Q のジャンプ中のように、アニメが左手を剣からはなしているときに吸いつけると、腕が交差して不自然になる。
	// そこで「アニメの何秒目から吸いつけ始めるか」を決めて、その前は左手をアニメのままにする

	/** アニメの何秒目から、左手を柄に吸いつけ始めるか(アニメの秒。アニメのエディタのタイムラインの数字。0 = 最初からずっと吸いつける) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float LeftHandIKStartTime = 0.0f;

	/** 吸いつけ始めてから、何秒かけてぴったりにするか(これもアニメの秒。0 = すぐぴったり) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword", meta = (ClampMin = "0.0"))
	float LeftHandIKBlendTime = 0.2f;
};

UCLASS(Blueprintable)
class FPS_RM_API ASwordWeapon : public AWeaponBase
{
	GENERATED_BODY()

public:
	ASwordWeapon();

	// ===== 斬撃(左クリック) =====

	/** 飛ばす斬撃のクラス(初期値は C++ の ASwordSlashProjectile) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sword|Slash")
	TSubclassOf<ASwordSlashProjectile> SlashProjectileClass;

	/** 斬撃のダメージ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash", meta = (ClampMin = "0.0"))
	float SlashDamage = 60.0f;

	/** 斬撃の速さ(cm/秒。3000 = 1 秒に 30m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash", meta = (ClampMin = "100.0"))
	float SlashSpeed = 3000.0f;

	/** 斬撃が届く距離(cm。これだけ飛んだら消える) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash", meta = (ClampMin = "100.0"))
	float SlashRange = 2500.0f;

	/** 斬撃の当たり判定の大きさ(半径 cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash", meta = (ClampMin = "1.0"))
	float SlashRadius = 60.0f;

	/** 斬撃を出してから、次に出せるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash", meta = (ClampMin = "0.0"))
	float SlashCooldown = 0.8f;

	/**
	 * 振り方ごとの、斬撃のかたむき(度)
	 * [0] = ① 右上→左下・[1] = ② 左下→右上・[2] = ③ 左上→右下・[3] = ④ 右下→左上。0 = 横向き。
	 * ② ④ は ① ③ と同じ線を逆向きに振るので、180 度ずらして三日月のふくらみを反対にする。
	 * PIE で見ながら合わせる。足りない番号は 0(横向き)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Slash")
	TArray<float> SlashRollBySwing = { -35.0f, 145.0f, 35.0f, -145.0f };

	// ===== 画面のゆれ =====
	// 剣を振った人の画面だけがゆれる(ゆれの強さは、その人の設定画面の「画面のゆれ」もかかる。最初は 0 = ゆれない)。
	// 3 つの数字:Strength = 強さ(度)・Duration = 長さ(秒)・Frequency = 速さ(1 秒に何回)。Strength か Duration が 0 なら、その場面ではゆれない
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Screen Shake")
	FFPSScreenShake SlashScreenShake;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Screen Shake")
	FFPSScreenShake CleaveScreenShake;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Screen Shake")
	FFPSScreenShake WarpStrikeScreenShake;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Screen Shake")
	FFPSScreenShake GuardBlockScreenShake;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Screen Shake")
	FFPSScreenShake DuelPlantScreenShake;

	// ===== 剣の音 =====
	// 音の入れ物だけ。「いつ鳴らすか」は BP_Sword のノード(下の「合図のイベント」から)で決める。
	// 何も入れなければ鳴らない。音は銃声の音量がかかる。数字は 2 つ目 = この距離(m)までは大きく・3 つ目 = この距離(m)で聞こえなくなる
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound SwingSound = FFPSSound(EFPSSoundCategory::Weapon, 3.0f, 25.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound CleaveSound = FFPSSound(EFPSSoundCategory::Weapon, 4.0f, 35.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound WarpSound = FFPSSound(EFPSSoundCategory::Weapon, 4.0f, 40.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound WarpStrikeSound = FFPSSound(EFPSSoundCategory::Weapon, 4.0f, 35.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound AppearSound = FFPSSound(EFPSSoundCategory::Weapon, 2.0f, 15.0f);

	/**
	 * G の決闘で、剣が地面に刺さった瞬間の音。空なら、ガードの金属の音(GuardSparkSound)を鳴らす。
	 * この音だけは C++ が鳴らす(前から C++ で鳴らしていたので。ノードで鳴らすと 2 回鳴る)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Sound")
	FFPSSound DuelPlantSound = FFPSSound(EFPSSoundCategory::Weapon, 5.0f, 40.0f);

	// ===== ぶった切り(F キー) =====

	/** ぶった切りのダメージ(10000 = 一撃) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0"))
	float CleaveDamage = 10000.0f;

	/** ぶった切りが届く距離(cm。目の位置から) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "50.0"))
	float CleaveRange = 300.0f;

	/** ぶった切りの当たり判定の太さ(半径 cm。大きく振るので、突きより太くした) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "1.0"))
	float CleaveRadius = 80.0f;

	/** ぶった切ってから、次にぶった切れるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0"))
	float CleaveCooldown = 1.0f;

	// ----- 横振りの流れ -----
	// F → 振りかぶり(Cleave Wind Up Time)→ 横に振る(Cleave Swing Time。とちゅうでサーバーが当たり判定をする)
	//   → 止まる(Cleave Hold Time)→ 構えにもどる(Cleave Return Time)。左クリックの振り方と同じ考え方

	/** 振りかぶり:F を押してから、剣が振り始めの場所に着くまでの時間(秒)。大きく振りかぶるので、左クリックより長め */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0"))
	float CleaveWindUpTime = 0.5f;

	/** 横に振る:振り始めから振り終わりまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.01"))
	float CleaveSwingTime = 0.25f;

	/** 振っているあいだの、どこで当たり判定をするか(0 = 振り始め、0.5 = まん中、1 = 振り終わり) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CleaveHitRatio = 0.5f;

	/** 振り終わってから、その場所で止まっている時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0"))
	float CleaveHoldTime = 0.3f;

	/** 止まったあと、構えにもどるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave", meta = (ClampMin = "0.0"))
	float CleaveReturnTime = 0.4f;

	/**
	 * 【自分の画面用】横振りの形(右の横 → 前 → 左の横へ、自分を中心にぐるっと回す)。
	 * PIE 中は「FPSwordCleaveCenter」「FPSwordCleaveYaw」「FPSwordCleaveReach」「FPSwordCleaveBlade」で数字を変えて、
	 * 「FPSwordCleaveShow 1 0/1」(始まり / 終わりで止める)・「FPSwordCleaveAt 向き」(とちゅうの向きで止める)で見る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Cleave")
	FSwordCleaveArc FirstPersonCleaveArc;

	// ===== ガード(右クリック) =====

	/** ガードで守れる広さ(正面から左右に何度までを「前」とみなすか。60 なら正面の 120 度) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float GuardHalfAngle = 60.0f;

	/** ガード中に前から受けたダメージにかける数(0 = 無敵、0.3 = 7 割カット、1 = 守れない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GuardDamageMultiplier = 0.3f;

	/**
	 * true なら、右クリック(ガード)を押したままでも、斬撃・ぶった切り・ワープ・決闘を使える。
	 * false なら、右クリックをはなさないと使えない。
	 * どちらでも、剣を振っている途中(PoseTime 秒)はガードが効かない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard")
	bool bCanUseSwordWhileGuarding = false;

	// ----- ガードで弾を防いだときの火花と金属の音 -----
	// ガードでダメージが減ったとき(前から来た攻撃)に、刃の上の「撃ってきた人がわ」に火花を出して、金属の音を鳴らす

	/** 防いだときの火花のエフェクト(Niagara)。空なら出ない。最初は FreeStylizedLaserBeamVFX の NS_Hit_01 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard")
	TObjectPtr<UNiagaraSystem> GuardSparkEffect;

	/** 火花の大きさ(1 = そのまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard", meta = (ClampMin = "0.01"))
	float GuardSparkScale = 0.5f;

	/** 火花を出しておく時間(秒)。これがたつと止める */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard", meta = (ClampMin = "0.01"))
	float GuardSparkDuration = 0.4f;

	/** 火花を出す場所:にぎる所から、剣の先のほうへ何 cm か(刃のまん中くらいにする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard")
	float GuardSparkDistance = 45.0f;

	/** 防いだときの金属の音。何も入れなければ鳴らない(Python の import_freesound_sounds.py で入れる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Guard")
	FFPSSound GuardSparkSound = FFPSSound(EFPSSoundCategory::Weapon, 5.0f, 40.0f, 1.0f);

	// ===== ワープ(Q キー) =====

	/** ワープできる、いちばん遠い距離(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "100.0"))
	float WarpRange = 3000.0f;

	/** ワープしてから、次にワープできるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpCooldown = 8.0f;

	/**
	 * ワープ先の面の「上向きの強さ」がこれ以上なら、床とみなす(1 = 真上を向いた床、0.7 = 45 度くらいの坂まで、0 = 壁)。
	 * 壁や天井にはワープできないようにする
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarpMinFloorNormalZ = 0.7f;

	/**
	 * true なら、今いる所から「歩いて行ける所」にだけワープできる(ナビメッシュの上の道がつながっている所)。
	 * 透明な壁の外は、壁でナビメッシュが切れているので行けなくなる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp")
	bool bWarpRequiresWalkablePath = true;

	/**
	 * この名札(タグ)が付いた見えない壁(ブロッキングボリューム)は、ワープの線が通りぬける。
	 * 人は止まる。名札はエディタで、壁の詳細パネルの「アクタ → タグ」に入れる。空(None)なら、どの壁も通りぬけない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp")
	FName WarpThroughTag = TEXT("WarpThrough");

	/** ワープしたときに、出発点と到着点に出すエフェクト(Niagara)。空なら出ない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp")
	TObjectPtr<UNiagaraSystem> WarpEffect;

	// ----- ワープ斬り -----
	// Q → 低く振りかぶる(Warp Wind Up Time。歩ける・撃たれる)→ ワープ(行き先は Q を押した瞬間に決める)
	//   → 着いた所で大きく振り下ろす(Warp Strike Time。とちゅうでサーバーが当たり判定をする)
	//   → 止まる(Warp Strike Hold Time)→ 構えにもどる(Warp Strike Return Time)。F の横振りと同じ考え方
	// 行き先がふさがっていたらワープしない(待ち時間も始めない)。当たれば一撃(前にいる相手だけ。まわりへの範囲ダメージはなし)

	/** 振りかぶり:Q を押してから、ワープするまでの時間(秒)。このあいだも歩けるし、撃たれる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpWindUpTime = 0.4f;

	/** 振り下ろす:ワープしてから、振り終わるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.01"))
	float WarpStrikeTime = 0.2f;

	/** 振り下ろしているあいだの、どこで当たり判定をするか(0 = 振り始め、0.5 = まん中、1 = 振り終わり) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarpStrikeHitRatio = 0.5f;

	/** 振り下ろしてから、その場所で止まっている時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpStrikeHoldTime = 0.3f;

	/** 止まったあと、構えにもどるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpStrikeReturnTime = 0.4f;

	/** ワープ斬りのダメージ(10000 = 一撃。強すぎたら下げる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpStrikeDamage = 10000.0f;

	/** ワープ斬りの届く距離(cm。目から、照準の向きへ) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "50.0"))
	float WarpStrikeRange = 250.0f;

	/** ワープ斬りの当たり判定の太さ(半径 cm)。前へ球を動かして、最初に当たった相手 1 人だけに当てる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "1.0"))
	float WarpStrikeRadius = 60.0f;

	/**
	 * 【自分の画面用】振りかぶるときに、カメラ(目)を何 cm 下げるか(姿勢を低くする感じ。0 = 下げない)。
	 * 振りかぶりで下がって、振り下ろして止まるまでそのまま、構えにもどるときに元の高さへもどる。PIE 中は「FPSwordWarpCrouch 深さ」
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.0"))
	float WarpCrouchDepth = 25.0f;

	/**
	 * 【自分の画面用】ワープ斬りの振り方(左クリックの振り方と同じ入れ物)。
	 * 始まり = 高く振り上げた形、終わり = 前の下へ振り下ろした形。
	 * PIE 中は「FPSwordWarp 0/1 X Y Z」「FPSwordWarpAngle 0/1 角度」で変えて、「FPSwordWarpShow 1 0/1」で止めて見る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp")
	FSwordSwingShape FirstPersonWarpStrike;

	/**
	 * 【自分の画面用】ワープ斬りのときの腕(一人称用のマネキン)の場所と向き(カメラから見た cm と度)。
	 * 振り上げたときに腕が画面をふさがないように、腕ごと画面の左下などへずらす(手は IK で柄をにぎったまま)。
	 * ふだんの腕(FPSwordArms)とは、GetWarpPoseAlpha の割合でまぜる(ガードの腕と同じしくみ)。
	 * PIE 中は「FPSwordWarpArms X Y Z」「FPSwordWarpArmsRot ピッチ ヨー ロール」+「FPSwordWarpShow 1 0/1」で止めて見る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp")
	FTransform FirstPersonWarpArmsOffset = FTransform(FRotator(0.0f, -105.0f, 0.0f), FVector(15.0f, 16.0f, -169.0f));

	// ===== 決闘(G キー) =====

	/** 決闘に引きずりこめる、いちばん遠い距離(cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "100.0"))
	float DuelRange = 1500.0f;

	/** 照準の先の敵を探すときの、線の太さ(半径 cm。少し太くして、ねらいやすくする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "1.0"))
	float DuelAimRadius = 40.0f;

	/** 剣 1 本で、何回決闘できるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0"))
	int32 MaxDuelUses = 1;

	// ----- 決闘のアニメ:剣を地面に突き立てる-----
	// 手から外して、体の前の上へ持ち上げる(Duel Plant Raise Time)→ 剣先を下にして一気に突き刺す(Duel Plant Thrust Time)→ 刺さったまま。
	// 全員の PC で動く(キャラクターの StartDuelIntroVisuals から)。体の動き(両手で柄頭をおさえる)は 7 番で Mixamo のアニメにする

	/** 剣を突き立てる所:体のまん中から前へ何 cm か */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel")
	float DuelPlantForward = 70.0f;

	/** 剣先が地面に何 cm 刺さるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0.0"))
	float DuelPlantDepth = 25.0f;

	/** 突き刺す前に、刺さった形から何 cm 上に持ち上げるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0.0"))
	float DuelPlantRaiseHeight = 45.0f;

	/** 手から外して、上へ持ち上げるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0.01"))
	float DuelPlantRaiseTime = 0.45f;

	/** 上から一気に突き刺す時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0.01"))
	float DuelPlantThrustTime = 0.12f;

	/** 刺さった剣を、たての線のまわりに何度回すか(0 = 刃が体の向きにそう。90 = 刃の面が自分のほうを向く) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel")
	float DuelPlantYaw = 90.0f;

	/** 刺さった瞬間に、地面に火花を出す大きさ(ガードの火花と同じ素材。0 なら出さない) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (ClampMin = "0.0"))
	float DuelPlantSparkScale = 0.5f;

	// ----- 決闘のアニメ:剣を右手の届く所に刺して、相手から見た体の右手でにぎる-----
	// 体の前 70cm の地面に 25cm 刺すと、柄が地面から約 2m の高さになって、立ったポーズの手が届かない。
	// そこで「柄がどこに来るか」を先に決めて、深さはそこから自動で決める(柄を胸の高さにすると、約 1m 埋まる)。
	// 持ち上げて突き刺すあいだも、相手から見た体(みみ)の右手を IK で剣の柄へ引っぱる → 手で剣を持ち上げて、突き刺して、にぎったまま

	/** 刺す場所を「柄が Duel Plant Grip Offset の所に来る」で決めるか(OFF ならもう 1 つの方法 = Duel Plant Forward・Duel Plant Depth) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel")
	bool bDuelPlantAtHand = true;

	/**
	 * 刺さった剣の柄(にぎる所)の場所。体から見た X = 前・Y = 右・Z = 足元からの高さ(cm)。
	 * 立ったポーズ(GrabTorch の 108 コマ目)の右手のこぶしの所に合わせる。
	 * PIE 中は「TPSwordDuelPlantShow 1」で刺した形で止めて、「TPDuelHandIK 0」→「TPDuelGripCapture」で今の手の場所を写し取るか、「TPDuelGrip X Y Z」で合わせる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel", meta = (EditCondition = "bDuelPlantAtHand"))
	FVector DuelPlantGripOffset = FVector(50.0f, 20.0f, 130.0f);

	/** 相手から見た体の右手を、刺す剣の柄へ引っぱる(IK)か。みみのアニメーション BP(ABP_MimiFollow)の Two Bone IK が使う */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Duel")
	bool bDuelPlantHandIK = true;

	// ========== 相手から見た体の上半身のアニメ ==========
	// 体(見えないマネキン)のアニメーション BP(ABP_TP_Rifle)の「Slot」ノードに、剣を持っているあいだ上半身のアニメを流す。
	// 足は歩く・走るアニメ。みみはこのマネキンをまねするので、相手から見たみみも剣を振る。
	// 振る・F・Q・G は合図のとき(全員の PC)に 1 回流す。それ以外のときは構え・ガードのアニメをくり返す

	/** 相手から見た体に、上のアニメを流すか(OFF ならもう 1 つの方法 = 剣だけを回す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	bool bUseBodyAnims = true;

	/** アニメーション BP の Slot ノードの名前(Slot ノードを置いたときの最初の名前 DefaultSlot のまま) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FName BodyAnimSlotName = TEXT("DefaultSlot");

	/** 剣を持っているあいだ、くり返す構え */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyIdleAnim;

	/** 左クリックの 4 つの振り方(① = 0。自分の画面の First Person Swings と同じ順番) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	TArray<FSwordBodyAnim> BodySwingAnims;

	/** F のぐるっと横振り */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyCleaveAnim;

	/**
	 * F の振りかぶり(前半)のアニメ。Animation が空なら使わない(Body Cleave Anim を 1 本で流す)。
	 * Cleave Wind Up Time のあいだに、Start Time 〜 Anim End Time(0 = アニメの最後)を流しきる速さを C++ が計算する。
	 * そのあと Body Cleave Anim(後半)に切りかえる。後半は「振り始め 〜 当たる瞬間」に Anim Hit Time が重なる速さになる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyCleaveWindUpAnim;

	/** Q のワープ斬り(Q を押した瞬間から流す) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyWarpStrikeAnim;

	/** Q の振りかぶり(前半)のアニメ。使い方は Body Cleave Wind Up Anim と同じ(時間は Warp Wind Up Time)。Animation が空なら使わない */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyWarpWindUpAnim;

	/** G の決闘で、剣を地面に突き立てる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyDuelPlantAnim;

	/** 右クリックを押したとき:ガードの形になる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyGuardStartAnim;

	/** 右クリックを押しているあいだ、くり返す */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyGuardHoldAnim;

	/** 右クリックをはなしたとき:構えにもどる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Body Anim")
	FSwordBodyAnim BodyGuardEndAnim;

	/** 剣を地面に突き立てる動きを始める(全員の PC で。キャラクターが呼ぶ)。手(カメラ)から外す */
	void StartDuelPlant();

	/** 突き立てるのをやめる(このあとキャラクターが UpdateWeaponAttachment で手にもどす) */
	void StopDuelPlant();

	/** 決闘のアニメで、剣を地面に突き立てている途中か */
	bool IsDuelPlanted() const { return bDuelPlanted; }

	/**
	 * 決闘で剣を突き立てているあいだ、相手から見た体の右手を剣の柄へどれだけ引っぱるか(0〜1)。
	 * 持ち上げているあいだ(Duel Plant Raise Time)に 0 → 1 へ強くして、そのあとはずっと 1。突き立てていなければ 0
	 */
	float GetDuelPlantHandIKAlpha() const;

	/** 刺さる場所・形(DuelPlantTarget)を計算する。StartDuelPlant と、調整用のコマンド(TPDuelGrip など)が呼ぶ */
	void UpdateDuelPlantTarget();

	/** 【調整用】TPSwordDuelPlantShow:突き立てたまま、体のポーズも止めておくか */
	void SetDebugDuelPlantShow(bool bShow) { bDebugDuelPlantShow = bShow; }
	/** 【調整用】TPDuelHandIK 0:この画面だけ、右手を剣へ引っぱらない(アニメのままの手の場所を見る・写し取るため) */
	void SetDebugDuelPlantHandIKOff(bool bOff) { bDebugDuelPlantHandIKOff = bOff; }
	bool IsDebugDuelPlantHandIKOff() const { return bDebugDuelPlantHandIKOff; }

	/** 決闘の舞台へ飛ぶ瞬間に、2 人がいた所にワープのエフェクトを出す(サーバーだけ。GameMode が呼ぶ。全員の PC に出る) */
	void PlayDuelVanishEffect(const FVector& PullerLocation, const FVector& TargetLocation);

	/**
	 * この剣で、あと何回決闘できるか(-1 = まだ使っていない = Max Duel Uses 回)。
	 * 決めるのはサーバー。持ち主の PC にも送る(操作の表示で「のこり ○ 回」を出すため)
	 */
	UPROPERTY(Replicated)
	int32 DuelUsesLeft = -1;

	// ===== 操作の表示用(UControlHintsWidget が読む) =====

	/** ぶった切りが、あと何秒で使えるか(0 = 今使える)。持ち主の PC でも正しい値になる */
	float GetCleaveCooldownRemaining() const;

	/** ワープが、あと何秒で使えるか(0 = 今使える)。持ち主の PC でも正しい値になる */
	float GetWarpCooldownRemaining() const;

	/** あと何回決闘できるか(まだ使っていなければ Max Duel Uses) */
	int32 GetDuelUsesLeft() const;

	// ===== 剣の照準用(UCrosshairWidget が読む) =====

	/**
	 * 今、照準の先が「ワープできる場所」か。サーバーが WarpAimCheckInterval 秒ごとに調べて、持ち主の PC に送る。
	 * (ワープできるかはナビメッシュで調べるが、ナビメッシュはサーバーにしかないため)
	 */
	bool IsWarpAimValid() const { return bWarpAimValid; }

	/**
	 * 今、照準の先に「決闘キーを押すだけで決闘できる相手」がいるか(持ち主の PC で、毎フレーム呼ばれる)。
	 * PerformDuel の「照準の先に球を動かして相手を探す」所と、IsDuelTargetOK を使う。
	 * 回数が残っているかは、照準の側で調べるので、ここでは見なくてよい。
	 *
	 */
	bool IsAimingAtDuelTarget() const;

	/** ワープできる場所かを、サーバーが何秒ごとに調べるか(小さいほど照準の印が早く変わるが、サーバーが重くなる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Warp", meta = (ClampMin = "0.02"))
	float WarpAimCheckInterval = 0.1f;

	// ===== 見た目(数字で調整できる) =====

	/** 手に持ったときの剣の長さ(cm。モデルの長さをこれに合わせる) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "10.0"))
	float HeldLength = 110.0f;

	//剣の持つ位置を決める
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeldGripRatio = 0.155f;

	/** 刃の分厚さの倍率(横から見たときの厚さ。モデルのいちばん薄い向きだけを、この倍率で太くする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "0.1"))
	float BladeThicknessScale = 3.0f;

	/** 刃の幅の倍率(刃先から峰までの広さ。長さでも厚みでもない、のこりの向きだけを、この倍率で広くする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "0.1"))
	float BladeWidthScale = 1.0f;

	/**
	 * 自分の画面(一人称)の剣ぜんぶの大きさ(長さ・厚み・幅を同じだけ。にぎる所を中心に大きくなる)。
	 * 相手から見た大きさ(Third Person Scale)と同じにすると、自分と相手で同じ大きさに見える
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "0.1"))
	float FirstPersonScale = 1.0f;

	/** モデルの「先」と「手元」が逆になっていたら ON にする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look")
	bool bFlipSword = false;

	/** 剣を、長い向きのまわりに何度ひねるか(刃の平らな面の向きを変える) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look")
	float SwordRollDegrees = 0.0f;

	/** 斬撃のとき、剣を左右に振る角度(度) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look")
	float SwingAngle = 70.0f;

	/** 振る・振り下ろす動きにかかる時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look", meta = (ClampMin = "0.05"))
	float PoseTime = 0.25f;

	/** 【相手から見た体・ボット用】ぶった切りのとき、剣を左右に振る角度(度。右から左へ、横に振る) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look")
	float CleaveAngle = 75.0f;

	/** ワープのとき、剣を縦に振り下ろす角度(度。真上の近くから、前の下まで) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Look")
	float WarpSlashAngle = 80.0f;

	// ===== 左クリックの振り方 =====
	// 押す → 振りかぶり(Swing Wind Up Time)→ 振る(Swing Time。とちゅうでサーバーが斬撃を出す)
	//      → 止まる(Swing Hold Time)→ 構えにもどる(Swing Return Time)
	// 4 つの振り方(First Person Swings)を順番にくり返す。しばらく振らなければ ① にもどる

	/** 振りかぶり:押してから、剣が振り始めの場所に着くまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.0"))
	float SwingWindUpTime = 0.3f;

	/** 振る:振り始めから振り終わりまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.01"))
	float SwingTime = 0.2f;

	/** 振っているあいだの、どこで斬撃を出すか(0 = 振り始め、0.5 = まん中、1 = 振り終わり) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SwingHitRatio = 0.5f;

	/** 振り終わってから、その場所で止まっている時間(秒)。このあいだに押すと、次の振り方へつながる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.0"))
	float SwingHoldTime = 0.35f;

	/** 止まったあと、構えにもどるまでの時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.0"))
	float SwingReturnTime = 0.3f;

	/** 振り終わってから、この秒数より長く押さなかったら、次は ① から振る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing", meta = (ClampMin = "0.0"))
	float ComboResetTime = 0.6f;

	/** 【自分の画面用】振っているまん中で、剣を前へ押し出す長さ(cm。まっすぐ動くと平らに見えるので、弧にする) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing")
	float SwingArcPush = 15.0f;

	/**
	 * 【自分の画面用】4 つの振り方(上から ①②③④ の順にくり返す)。
	 * ① 右上→左下 ② 左下→右上 ③ 左上→右下 ④ 右下→左上。PIE 中は「FPSwordSwing」「FPSwordSwingAngle」「FPSwordSwingShow」で合わせる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing")
	TArray<FSwordSwingShape> FirstPersonSwings;

	/**
	 * 【自分の画面用】ON なら、左クリックの振り方を「弧で振る」形にする。
	 * 手が肩のあたりを中心に弧を描いて、剣は腕の先にのびたまま回る(手首だけで回しているように見えない)。
	 * OFF なら、もう 1 つの形(上の FirstPersonSwings。始まりと終わりの場所・角度をつなぐ)にもどる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing")
	bool bUseSwingArcs = true;

	/**
	 * 【自分の画面用】左クリックのななめの弧 2 本。形は F の横振りと同じ入れ物(傾き PlaneTilt を使う)。
	 * [0] = ① 右上 → 左下(② はその逆向き)・[1] = ③ 左上 → 右下(④ はその逆向き)。逆向きは MakeReversedArc で作る。
	 * PIE 中は「FPSwordArcEdit 1」(または 2)のあとに、FPSwordCleave〜 のコマンドで数字を変える
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Swing")
	TArray<FSwordCleaveArc> FirstPersonSwingArcs;

	/** 振り方の番号(0〜3)の弧を答える。0・2 番はリストの弧そのまま、1・3 番はその逆向き(リストが足りなければ F の弧) */
	FSwordCleaveArc GetFirstPersonSwingArc(int32 SwingIndex) const;

	/** 弧(Arc)を逆向きに振る弧を作って答える(① → ②、③ → ④) */
	static FSwordCleaveArc MakeReversedArc(const FSwordCleaveArc& Arc);

	/** 【調整用】FPSwordCleave〜 のコマンドで変える弧(Target:0 = F の横振り・1 = ななめの弧 [0]・2 = ななめの弧 [1])。なければ nullptr */
	FSwordCleaveArc* GetArcForTuning(int32 Target);

	// ===== 一人称の構えと両手 =====
	// 自分の画面では、剣をカメラにくっつけて、一人称の腕(マネキン)の両手を、剣の柄に IK で引っぱる。
	// 「にぎる所(Held Grip Ratio の所)」を (0, 0, 0) として、剣の先の向きを X(前)にした場所で考える
	//   → X をプラスにすると剣の先のほうへ、マイナスにすると柄頭(つかがしら)のほうへずれる

	/**
	 * 【自分の画面用】構えたときの剣の場所と向き。カメラから見た cm と度(X = 前、Y = 右、Z = 上)。
	 * 両手とも左下・刃先が右上 になるように合わせる。PIE 中は「FPSwordStance X Y Z」「FPSwordStanceRot ピッチ ヨー ロール」で変えられる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FTransform FirstPersonStanceOffset = FTransform(FRotator(40.0f, 25.0f, 0.0f), FVector(40.0f, -12.0f, -28.0f));

	/** 【自分の画面用】右手でにぎる場所と向き(にぎる所から見た cm と度)。PIE 中は「FPSwordRightHand X Y Z」「FPSwordRightHandRot ピッチ ヨー ロール」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FTransform FirstPersonRightHandGrip = FTransform(FVector(4.0f, 0.0f, 0.0f));

	/** 【自分の画面用】左手でにぎる場所と向き(にぎる所から見た cm と度)。PIE 中は「FPSwordLeftHand X Y Z」「FPSwordLeftHandRot ピッチ ヨー ロール」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FTransform FirstPersonLeftHandGrip = FTransform(FVector(-7.0f, 0.0f, 0.0f));

	// ===== 一人称のガードの形 =====
	// 右クリック中は、構えからガードの形へ 0.12 秒で動く(GuardAlpha の割合でまぜる)。
	// 右手は柄をにぎったまま、左手は刃の平らな面に当てる。形の決め方は 4 つの振り方と同じ(場所 + 構えの剣を画面の上で回す角度)

	/** 【自分の画面用】ガードのときの剣の場所(カメラから見た cm。X 前・Y 右・Z 上)。PIE 中は「FPSwordGuard X Y Z」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FVector FirstPersonGuardLocation = FVector(45.0f, 15.0f, -18.0f);

	/** 【自分の画面用】ガードのときの角度(構えの剣を画面の上で回す度。プラス = 時計回り)。PIE 中は「FPSwordGuardAngle 角度」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	float FirstPersonGuardAngle = -110.0f;

	/**
	 * 【自分の画面用】ガードの形で、さらに剣そのものを回す向き(ピッチ・ヨー・ロール。剣から見た回し方)。
	 * 角度(画面の上で回す)だけでは、刃を前へ向けられないため。ロール = 剣の長い向きを軸にくるっと回す(刃の向きが変わる)。
	 * PIE 中は「FPSwordGuardRot ピッチ ヨー ロール」
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FRotator FirstPersonGuardRotation = FRotator::ZeroRotator;

	/** 【自分の画面用】ガードのときに左手を当てる場所と向き(にぎる所から見た cm と度。X プラス = 剣の先のほう)。PIE 中は「FPSwordGuardLeftHand X Y Z」「FPSwordGuardLeftHandRot ピッチ ヨー ロール」 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FTransform FirstPersonGuardLeftHandGrip = FTransform(FRotator(-90.0f, 30.0f, 180.0f), FVector(33.0f, -18.0f, 8.0f));

	/**
	 * 【自分の画面用】ガードのときの腕(一人称用のマネキン)の場所と向き(カメラから見た cm と度)。
	 * 腕ごと剣のほうへ寄せるので、剣を見やすい所に置いても右手が届く。ふだんの腕(FPSwordArms)とは、GuardAlpha の割合でまぜる。
	 * PIE 中は「FPSwordGuardArms X Y Z」「FPSwordGuardArmsRot ピッチ ヨー ロール」
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|First Person")
	FTransform FirstPersonGuardArmsOffset = FTransform(FRotator(0.0f, -105.0f, 0.0f), FVector(15.0f, 16.0f, -169.0f));

	/** 今のガードの構えの割合(0 = 構えていない、1 = 構えきった)。キャラクターが腕をまぜるのに使う */
	float GetGuardAlpha() const { return GuardAlpha; }

	/** 今くっつけたい体のソケット。アニメの間だけのソケット(BodySocketOverride)があればそれ、なければ SwordSocket */
	virtual FName GetCurrentBodySocketName() const override { return BodySocketOverride.IsNone() ? BodySocketName : BodySocketOverride; }

	/** カメラにくっつけた構え(自分の画面)を使っているか */
	bool IsFirstPersonStanceActive() const { return bFirstPersonStanceActive; }

	/**
	 * 【自分の画面用】今の左手の場所と向き(にぎる所から見た場所)。ふだんの左手とガードの左手を、GuardAlpha の割合でまぜる。
	 * 両手の IK(キャラクターの GetFirstPersonSwordHandIKTransform)が使う。
	 *
	 */
	FTransform GetFirstPersonLeftHandGrip() const;

	/**
	 * 今の「にぎる所」の、世界の中での場所と向き(X = 剣の先の向き)。
	 * 振る・振り下ろす・ガードの動き(Tick)も入っているので、剣を振ると両手もついてくる
	 */
	UFUNCTION(BlueprintPure, Category = "Sword|First Person")
	FTransform GetGripWorldTransform() const;

	/**
	 * 自分の画面で「カメラにくっつけた構え」を使っているかを、キャラクターが教える(UpdateWeaponAttachment から)。
	 * true のあいだは、剣の Tick が毎フレーム、カメラから見た剣の場所を決める(左クリックの 4 つの振り方)
	 */
	void SetFirstPersonStanceActive(bool bActive) { bFirstPersonStanceActive = bActive; }

	/**
	 * 【調整用】振り方の「始まり」か「終わり」の形で、剣を止めて見せる(FPSwordSwingShow から)。
	 * SwingIndex = 0〜3(① = 0)。-1 で止めるのをやめる。bEnd = true なら終わり、false なら始まり
	 */
	void SetDebugShowSwing(int32 SwingIndex, bool bEnd) { DebugSwingIndex = SwingIndex; bDebugSwingEnd = bEnd; }

	/** 【調整用】右クリックを押さなくても、ガードの形で止めて見せる(FPSwordGuardShow から) */
	void SetDebugShowGuard(bool bShow) { bDebugShowGuard = bShow; }

	// ===== 相手から見た体のガードの左手 =====

	/**
	 * 【相手から見た体用】ガードのときに左手でにぎる場所(剣のにぎる所 = 右手の場所から見た cm)。
	 * ふだんの左手(Weapon → Third Person → Third Person Left Hand Location)とは、GuardAlpha の割合でまぜる。
	 * PIE 中は「TPSwordGuardShow 1」でガードの形で止めて、「TPGuardLeftHand X Y Z」で合わせる。決めた数字は Tools/Python/set_tp_left_hand.py の GUARD
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Third Person")
	FVector ThirdPersonGuardLeftHandLocation = FVector(-8.0f, 2.0f, -1.5f);

	/** ふだんの左手とガードの左手を、GuardAlpha の割合でまぜて答える */
	virtual FVector GetThirdPersonLeftHandLocation() const override;

	/**
	 * 【相手から見た体用】ガードのときの左手の向き(剣のにぎる所から見た向き)。
	 * ふだんの向き(Weapon → Third Person → Third Person Left Hand Rotation)とは、GuardAlpha の割合でまぜる。
	 * PIE 中は「TPSwordGuardShow 1」→「TPLeftHandRotCapture 1」→「TPGuardLeftHandRotAdd P Y R」で合わせる。決めた数字は set_tp_left_hand.py の GUARD_ROTATION
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sword|Third Person")
	FRotator ThirdPersonGuardLeftHandRotation = FRotator::ZeroRotator;

	/** ふだんの左手の向きとガードの左手の向きを、GuardAlpha の割合でまぜて答える */
	virtual FQuat GetThirdPersonLeftHandRotation() const override;

	/**
	 * 相手から見た体の左手の IK を、今どれだけ効かせるか(0〜1)。
	 * 今流しているアニメの Left Hand IK Start Time より前なら 0(左手はアニメのまま)、そこから Left Hand IK Blend Time かけて 1 へ。
	 * キャラクターの GetThirdPersonLeftHandIKAlpha がこの数をかける
	 */
	virtual float GetThirdPersonLeftHandIKScale() const override;

	/** 今体に流しているアニメの、何秒目か(アニメの秒)。何も流していなければ -1 */
	float GetCurrentBodyAnimTime() const;

	/** 【調整用】右クリックを押していなくても、相手から見た体をガードの形で止めて見せる(TPSwordGuardShow から) */
	void SetDebugShowBodyGuard(bool bShow) { bDebugShowBodyGuard = bShow; }

	/**
	 * 【調整用】横振りの形で、剣を止めて見せる(FPSwordCleaveShow・FPSwordCleaveAt から)。
	 * Mode = -1 やめる・0 始まり・1 終わり・2 Yaw の向き(とちゅう)
	 */
	void SetDebugShowCleave(int32 Mode, float Yaw = 0.0f, int32 ArcTarget = 0) { DebugCleaveShow = Mode; DebugCleaveYaw = Yaw; DebugArcTarget = ArcTarget; }

	/**
	 * 【調整用】ワープ斬りの形で、剣を止めて見せる(FPSwordWarpShow から)。
	 * Mode = -1 やめる・0 始まり(振り上げた形)・1 終わり(振り下ろした形)。止めているあいだは、カメラも下げたままにする
	 */
	void SetDebugShowWarp(int32 Mode) { DebugWarpShow = Mode; }

	/**
	 * 【自分の画面用】今、カメラ(目)を何 cm 下げるか(ワープ斬りの振りかぶりで、姿勢を低くする)。
	 * ワープ斬りをしていなければ 0。キャラクターが毎フレーム読んで、カメラを動かす
	 */
	float GetFirstPersonCameraDip() const;

	/**
	 * 【自分の画面用】今、ワープ斬りの形にどれだけなっているか。
	 * 振りかぶりで 0 → 1、振り下ろして止まるまで 1、構えにもどるときに 1 → 0。ワープ斬りをしていなければ 0。
	 * キャラクターが毎フレーム読んで、腕をワープ斬り用の場所(FirstPersonWarpArmsOffset)へまぜる
	 */
	float GetWarpPoseAlpha() const;

	/**
	 * この PC で、ガードで防いだときの火花と金属の音を出す(MulticastGuardBlocked と、調整用の FPSwordGuardSpark から)。
	 * AttackFrom = 撃ってきた物の場所(刃の上の、そちらがわに火花を出す)
	 */
	void PlayGuardBlockedEffects(const FVector& AttackFrom);

	/**
	 * 全員の PC で、ガードで防いだときの火花と金属の音を出す。
	 * サーバーのキャラクターの TakeDamage から呼ぶ。AttackFrom = 撃ってきた物の場所
	 * (キャラクターから呼ぶので public に置く。ほかの Multicast は剣の中からだけ呼ぶので protected)
	 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastGuardBlocked(FVector_NetQuantize AttackFrom);

	// ===== ほかのクラスから呼ばれる =====

	/** ぶった切り(F キー)。サーバーで呼ぶ(キャラクターの SwordCleave から)。振りかぶり → 横に振る → 刃が通った瞬間に CleaveHitNow で当てる */
	void PerformCleave();

	/**
	 * ワープ斬り(Q キー)。サーバーで呼ぶ(キャラクターの SwordWarp から)。
	 * 行き先を決めて振りかぶる → WarpTeleportNow でワープ → 刃が通った瞬間に WarpStrikeHitNow で当てる
	 */
	void PerformWarp();

	/** 決闘(G キー)。照準の先の敵を、決闘の舞台に引きずりこむ。サーバーで呼ぶ(キャラクターの SwordDuel から) */
	void PerformDuel();

	/**
	 * 決闘に引きずりこめる相手か。Distance = 自分の目から相手までの距離(cm)、bSameTeam = 相手が味方なら true。
	 * 距離が DuelRange 以内で、味方でなければ true。
	 *
	 */
	bool IsDuelTargetOK(float Distance, bool bSameTeam) const;

	/**
	 * ガード中に、AttackFrom(攻撃してきた物の場所)から攻撃を受けたときにかける倍率を返す(サーバー)。
	 * ガードしていない・うしろからの攻撃なら 1(そのまま)
	 */
	float GetGuardMultiplierFor(const FVector& AttackFrom) const;

	/**
	 * 攻撃が「正面から何度ずれた方向」から来たか(AttackAngleDegrees)から、ダメージにかける数を決める。
	 * 正面から GuardHalfAngle 度以内なら GuardDamageMultiplier、それより外(横・うしろ)なら 1。
	 *
	 */
	float GetGuardDamageMultiplier(float AttackAngleDegrees) const;

	/**
	 * ワープ先として使える面か。FloorNormalZ = 面の上向きの強さ(1 = 真上の床、0 = 壁)、Distance = 自分の目からの距離(cm)。
	 * 距離が WarpRange 以内で、上向きの強さが WarpMinFloorNormalZ 以上なら true。
	 *
	 */
	bool IsWarpSurfaceOK(float FloorNormalZ, float Distance) const;

	/**
	 * 剣のモデル(Mesh)の大きさと向きを合わせる(剣の拾い武器でも使う)。
	 * いちばん長い向きを「剣の長さ」とみなして、TipDirection(先が向く方向)に向け、長さを TargetLength にする。
	 * 部品の場所(0, 0, 0)が、手元から GripRatio(0 = 手元のはし、1 = 先)の所に来る
	 */
	static void FitSwordMesh(UStaticMeshComponent* MeshComponent, float TargetLength, const FVector& TipDirection,
		bool bFlip, float RollDegrees, float GripRatio, float ThicknessScale = 1.0f, float WidthScale = 1.0f);

	/** 【調整用】相手から見た大きさ(Third Person Scale)・厚み・幅の倍率を変えて、モデルを合わせ直す(FPSwordSize から呼ぶ) */
	void ApplySwordSize(float NewThirdPersonScale, float NewThicknessScale, float NewWidthScale);

	/** 左クリック:斬撃を出す(サーバー。キャラクターの StartFire から呼ばれる) */
	virtual void StartFire() override;

	/** 左クリックをはなした:剣は何もしない */
	virtual void StopFire() override;

	virtual void CancelAllActions() override;

	// ===== 合図のイベント =====
	// 中身は BP_Sword のノードで作る(音・エフェクト用)。全員の PC で呼ばれる(見た目と音は、それぞれの PC で出すため)。
	// 「Time To 〜」は、合図が来てから、その瞬間まであと何秒か。ノードの Delay にそのままつなぐと、その瞬間に鳴らせる
	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordSwingStarted(int32 SwingIndex, float TimeToHit);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordCleaveStarted(float TimeToHit);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordWarpStrikeStarted(float TimeToWarp, float TimeToHit);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordWarped(FVector From, FVector To, bool bIsDuel);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordDuelPlantImpact(FVector GroundLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordGuardBlocked(FVector SparkLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "Sword|Events")
	void OnSwordAppeared();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** どの変数を、だれの PC に送るかを Unreal に教える */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 全員の PC で、振る / 振り下ろす見た目を出す */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayPose(ESwordPose NewPose);

	/** 全員の PC で、左クリックの振り方(SwingIndex = 0〜3。① = 0)の見た目を始める */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlaySwing(int32 SwingIndex);

	/** 全員の PC で、ワープの見た目(出発点と到着点の光)を出す */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastWarpEffect(FVector From, FVector To, bool bIsDuel);

	/** サーバーの今の時刻(クライアントでも、サーバーとのずれを直した時刻。待ち時間の残りの計算に使う) */
	float GetServerNow() const;

	/** ガードが効いているか(右クリックを押していて、剣を振っている途中ではない) */
	bool IsGuarding() const;

	/** 持ち主が右クリック(ガードのボタン)を押しているか。倒れていたら false。振っている途中でも true */
	bool IsGuardButtonHeld() const;

	/** 剣を振っている途中か(体勢を始めてから GetCurrentPoseDuration 秒のあいだ) */
	bool IsSwinging() const;

	/**
	 * 今の体勢の「振っている途中」の長さ(秒)。左クリック(Swing)なら 振りかぶり + 振る、ぶった切り(Cleave)なら その振りかぶり + 振る、
	 * ワープ斬り(WarpStrike)なら その振りかぶり + 振り下ろす、決闘の振り下ろし(WarpSlash)なら PoseTime。
	 *
	 */
	float GetCurrentPoseDuration() const;

private:

	/** モデルの大きさと向きを合わせたあとの、ふだんの場所と向き(振る・振り下ろすの見た目の基準) */
	FTransform MeshBaseTransform;

	/** 今の「にぎる所」の、剣(このアクター)から見た場所と向き。Tick で振る・ガードの動きを入れて、毎フレーム書きかえる */
	FTransform CurrentGripTransform;

	// ----- 決闘のアニメ:剣を地面に突き立てる-----

	/** 突き立てている途中か */
	bool bDuelPlanted = false;
	/** 突き立てるのを始めた時刻(この PC の時刻) */
	float DuelPlantStartTime = 0.0f;
	/** 始めたときの剣の場所(世界の中)。ここから持ち上げる */
	FTransform DuelPlantFrom;
	/** 刺さったときの剣の場所(世界の中) */
	FTransform DuelPlantTarget;
	/** 剣先が地面に当たる所(火花を出す所) */
	FVector DuelPlantGround = FVector::ZeroVector;
	/** 刺さったときの火花と音を、もう出したか */
	bool bDuelPlantImpactPlayed = false;

	/** 毎フレーム:突き立てる動き(Tick から呼ぶ) */
	void UpdateDuelPlant();

	/** 今の体勢と、始めた時刻(この PC の時刻) */
	ESwordPose CurrentPose = ESwordPose::Idle;
	float PoseStartTime = 0.0f;

	/** ガードの構えの進み具合(0 = 構えていない、1 = 構えきった) */
	float GuardAlpha = 0.0f;

	/**
	 * 最後に斬撃・ぶった切り・ワープを使った時刻(サーバーの時刻。待ち時間の計算に使う)。
	 * ぶった切りとワープは、持ち主の PC にも送る(操作の表示で「あと ○ 秒」を出すため)
	 */
	float LastSlashTime = -1000.0f;
	UPROPERTY(Replicated)
	float LastCleaveTime = -1000.0f;
	UPROPERTY(Replicated)
	float LastWarpTime = -1000.0f;

	// ===== 剣の照準用 =====

	/** 照準の先が、ワープできる場所か(サーバーが調べて、持ち主の PC だけに送る) */
	UPROPERTY(Replicated)
	bool bWarpAimValid = false;

	/** 次にワープできる場所かを調べる時刻(サーバーの時刻) */
	float NextWarpAimCheckTime = 0.0f;

	/**
	 * 照準の先に、ワープできる場所があるか調べる(サーバー)。あれば true を返して、OutNavLocation にナビメッシュの上の場所を入れる。
	 * PerformWarp(本当にワープする)と、照準の印の両方で使う
	 */
	bool FindWarpDestination(FVector& OutNavLocation) const;

	/**
	 * 名札 WarpThroughTag が付いた見えない壁を全部さがして、ワープの線の「当てない物」のリスト(Params)に入れる。
	 * 入れた壁の数を返す
	 */
	int32 AddWarpThroughIgnores(FCollisionQueryParams& Params) const;

	/** 【サーバーで呼ぶ】剣の持ち主(人間)の PC に「画面をゆらして」と合図を送る */
	void PlayOwnerScreenShake(const FFPSScreenShake& Shake) const;

	// ===== 左クリックの振り方 =====

	/** 【サーバー】次に振る振り方の番号(0〜3。① = 0) */
	int32 NextSwingIndex = 0;

	/** 【サーバー】最後に振り終わる(振り終わった)時刻。しばらく押さなかったら ① にもどすのに使う */
	float LastSwingEndTime = -1000.0f;

	/** 【サーバー】「刃が通った瞬間に斬撃を出す」タイマーの番号札 */
	FTimerHandle SlashHitTimer;

	/** 【サーバー】タイマーで出す斬撃が、どの振り方のものか(かたむきを決めるのに使う) */
	int32 PendingSlashSwingIndex = 0;

	/** 【サーバー】刃が通った瞬間に、タイマーから呼ばれて斬撃を出す(照準の向きは、この瞬間の向き) */
	void SpawnSlashNow();

	/** 【サーバー】「刃が通った瞬間にぶった切りを当てる」タイマーの番号札 */
	FTimerHandle CleaveHitTimer;

	/** 【サーバー】刃が通った瞬間に、タイマーから呼ばれて、目の前の敵に当てる(照準の向きは、この瞬間の向き) */
	void CleaveHitNow();

	// ===== ワープ斬り =====

	/** 【サーバー】Q を押した瞬間に決めた、ワープの行き先(体のまん中の場所)。振りかぶりが終わったら、ここへワープする */
	FVector PendingWarpDestination = FVector::ZeroVector;

	/** 【サーバー】「振りかぶりが終わったらワープする」タイマーの番号札 */
	FTimerHandle WarpTeleportTimer;

	/** 【サーバー】「刃が通った瞬間にワープ斬りを当てる」タイマーの番号札 */
	FTimerHandle WarpStrikeHitTimer;

	/** 【サーバー】振りかぶりが終わったときに、タイマーから呼ばれてワープする。できなければ、振りかぶりをやめる */
	void WarpTeleportNow();

	/** 【サーバー】刃が通った瞬間に、タイマーから呼ばれて、前にいる相手 1 人に当てる(照準の向きは、この瞬間の向き) */
	void WarpStrikeHitNow();

	/** 【調整用】ワープ斬りの形で止めて見せるか(-1 = 止めない・0 = 始まり・1 = 終わり。FPSwordWarpShow) */
	int32 DebugWarpShow = -1;

	/** 【全員の PC】今見せている振り方の番号(MulticastPlaySwing で入る) */
	int32 CurrentSwingIndex = 0;

	/** 【自分の画面】振りかぶりを始めたときの、カメラから見た剣の場所と向き(前の振り方の終わりから、なめらかにつなぐため) */
	FTransform SwingFromTransform;

	/** 自分の画面で「カメラにくっつけた構え」を使っているか(キャラクターが SetFirstPersonStanceActive で入れる) */
	bool bFirstPersonStanceActive = false;

	/** 【調整用】止めて見せる振り方の番号(-1 = 止めない)と、終わりの形か */
	int32 DebugSwingIndex = -1;
	bool bDebugSwingEnd = false;

	/** 【調整用】右クリックを押さなくても、ガードの形で止めて見せるか(FPSwordGuardShow) */
	bool bDebugShowGuard = false;

	bool bDebugShowBodyGuard = false;

	bool bDebugDuelPlantShow = false;
	bool bDebugDuelPlantHandIKOff = false;

	/** 【調整用】横振りの形で止めて見せるか(-1 = 止めない・0 = 始まり・1 = 終わり・2 = DebugCleaveYaw の向き。FPSwordCleaveShow・FPSwordCleaveAt) */
	int32 DebugCleaveShow = -1;

	/** 【調整用】FPSwordCleaveAt で止めて見せる向き(度) */
	float DebugCleaveYaw = 0.0f;

	/** 【調整用】FPSwordCleaveShow・FPSwordCleaveAt で見せる弧(0 = F の横振り・1 / 2 = ななめの弧) */
	int32 DebugArcTarget = 0;

	/** 【自分の画面】ガードの形の、カメラから見た剣の場所と向き(FirstPersonGuardLocation と FirstPersonGuardAngle から作る) */
	FTransform GetFirstPersonGuardTransform() const;

	/**
	 * 【自分の画面】振っていないときの、カメラから見た剣の場所と向き。構えとガードの形を、GuardAlpha の割合でまぜる。
	 *
	 */
	FTransform GetFirstPersonRestTransform() const;

	/**
	 * 【自分の画面】カメラから見た場所と「画面の上で回す角度」から、剣の場所・向きを作る(構えの向きを、画面の上で回す)。
	 * ExtraRotation = さらに剣そのものを回す向き(書かなければ 0・0・0 = 回さない)
	 */
	FTransform MakeSwingTransform(const FVector& Location, float Angle, const FRotator& ExtraRotation = FRotator::ZeroRotator) const;

	/** 【自分の画面】今の時刻の、カメラから見た剣の場所と向き(構え・振りかぶり・振る・止まる・もどる) */
	FTransform GetFirstPersonSwordTransform() const;

	/**
	 * 【自分の画面】振り方(Shape)を始めてから Elapsed 秒たったときの、カメラから見た剣の場所と向き。
	 * 振りかぶり → 振る → 止まる → もどる の 4 つの時間を材料でもらうので、左クリックの振り方にも、F の横振りにも使える
	 */
	FTransform EvaluateFirstPersonSwing(const FSwordSwingShape& Shape, float Elapsed,
		float WindUpTime, float SwingDuration, float HoldTime, float ReturnTime) const;

	/**
	 * 【自分の画面】弧(Arc)の上で、向きが Yaw 度のときの、カメラから見た剣の場所と向き(腕の長さも向きから決める)。
	 * F の横振りだけでなく、左クリックのななめの弧にも使えるように、弧を材料でもらう
	 */
	FTransform MakeArcTransform(const FSwordCleaveArc& Arc, float Yaw) const;

	/**
	 * 【自分の画面】弧(Arc)で振り始めてから Elapsed 秒たったときの、カメラから見た剣の場所と向き(振りかぶり → 弧で振る → 止まる → もどる)。
	 * 弧と 4 つの時間を材料でもらう形(F の横振りにも、左クリックにも使う)
	 */
	FTransform EvaluateArcSwing(const FSwordCleaveArc& Arc, float Elapsed,
		float WindUpTime, float SwingDuration, float HoldTime, float ReturnTime) const;

	/** 【調整用】FPSwordCleaveShow・FPSwordCleaveAt で見せる弧(DebugArcTarget の弧。なければ F の横振り) */
	FSwordCleaveArc GetDebugArc() const;

	// ========== 相手から見た体の上半身のアニメ ==========

	/** 持ち主の体(見えないマネキン)のアニメーション BP の中身。なければ nullptr */
	UAnimInstance* GetBodyAnimInstance() const;

	/** 体のアニメを流すべきか(使う設定で、持ち主がいて、この剣を手に持っていて、倒れていない) */
	bool ShouldDriveBody() const;

	/** Anim を体の上半身に流す(bLoop = true ならくり返す)。流せたら true */
	bool PlayBodyAnim(const FSwordBodyAnim& Anim, bool bLoop);

	/**
	 * 1 回だけの動きを流す。終わるまでは UpdateBodyAnim がじゃましない。
	 * GameHitTime を渡すと、アニメの Anim Hit Time がその瞬間に重なるように速さを決める。
	 * GameTotalTime を渡すと、Anim End Time がないときの長さ(Duration)にする(左クリックの振り方用)
	 * WindUpAnim(前半のアニメ)と GameWindUpTime(ゲームの振りかぶりの秒)を渡すと、
	 * 前半を GameWindUpTime のあいだに流しきってから、Anim(後半)に切りかえる
	 */
	void PlayBodyAction(const FSwordBodyAnim& Anim, float GameHitTime = 0.0f, float GameTotalTime = 0.0f,
		const FSwordBodyAnim* WindUpAnim = nullptr, float GameWindUpTime = 0.0f);

	/** 前半なしで、Anim を今すぐ流す(PlayBodyAction の後半・前半を使わないとき) */
	void StartBodyActionNow(const FSwordBodyAnim& Anim, float GameHitTime, float GameTotalTime);

	/** 前半(振りかぶり)が終わる時刻になったら、後半を始める(毎フレーム) */
	void UpdatePendingBodyAction();

	/** Anim をコピーして、剣が通る瞬間が GameHitTime に重なる速さ・長さを入れて返す */
	FSwordBodyAnim MakeSyncedBodyAnim(const FSwordBodyAnim& Anim, float GameHitTime) const;

	/** 体のソケットを NewSocket にする(NAME_None = いつもの SwordSocket)。変わったら持ち主にくっつけ直してもらう */
	void SetBodySocketOverride(FName NewSocket);

	/** くり返すアニメ(構え・ガードしたまま)を流す。もう同じものを流していれば何もしない */
	void PlayBodyLoop(const FSwordBodyAnim& Anim);

	/** 体のアニメを全部止める(足と同じ、ふつうのアニメにもどる) */
	void StopBodyAnims();

	/** 1 回だけの動き(振る・F・Q・G・ガードの始め / 終わり)を流している途中か */
	bool IsBodyActionPlaying() const;

	/** 右クリックを押した瞬間・はなした瞬間に、ガードを始める / やめるアニメを 1 回流す(毎フレーム) */
	void UpdateGuardBodyTransition();

	/** 今、体にどのアニメを流しておくべきかを決める(毎フレーム) */
	void UpdateBodyAnim();

	/** 1 回だけの動きが終わる時刻(ゲームの秒)。この時刻までは IsBodyActionPlaying が true */
	float BodyActionEndTime = -1.0f;

	/** 前半(振りかぶり)のあとに流す後半のアニメ(BodyCleaveAnim などを指す。待っていなければ nullptr) */
	const FSwordBodyAnim* PendingBodyAnim = nullptr;

	/** 後半を始める時刻(ゲームの秒) */
	float PendingBodyStartTime = -1.0f;

	/** 後半の「ゲームで当たる秒」「ゲームの動き全部の秒」(後半が始まった瞬間から数える) */
	float PendingGameHitTime = 0.0f;
	float PendingGameTotalTime = 0.0f;

	/** 今くり返しているアニメ(BodyIdleAnim か BodyGuardHoldAnim を指す。何もくり返していなければ nullptr) */
	const FSwordBodyAnim* CurrentBodyLoop = nullptr;

	/** 体のアニメを流しているか(止めるときに使う) */
	bool bBodyAnimActive = false;

	/** 体がガードの形か(右クリックを押した / はなした瞬間を見つけるのに使う) */
	bool bBodyGuardShown = false;

	/** 今の 1 回だけの動きが、ガードの始め / 終わりか(それなら、右クリックの押す / はなすで、すぐ切りかえてよい) */
	bool bBodyActionIsGuard = false;

	/** 最後にアニメを流した体(剣を落として持ち主がいなくなっても、止められるように覚えておく) */
	TWeakObjectPtr<UAnimInstance> LastBodyAnimInstance;

	// ===== 今流しているアニメ(左手をいつから吸いつけるか、に使う) =====

	/** 今体に流しているアニメの数字(PlayBodyAnim で流したときにコピーしておく) */
	FSwordBodyAnim CurrentBodyAnimInfo;

	/** 今体に流しているモンタージュ(PlaySlotAnimationAsDynamicMontage が作ったもの) */
	TWeakObjectPtr<UAnimMontage> CurrentBodyMontage;

	/** 今のアニメの間だけ使う体のソケット(NAME_None = いつもの SwordSocket) */
	FName BodySocketOverride = NAME_None;
};
