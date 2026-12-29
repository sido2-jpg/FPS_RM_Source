// FPSRoundHUDWidget.h
// 試合中の画面(HUD)の親クラス。WBP_RoundHUD の親をこのクラスにして、
// 下の名前の部品(Text など)をデザイナーで置いておくと、中身が自動で入る。
// 置かなかった部品は、ただ使われないだけ(エラーにはならない)。
//
//   画面の上(左右対称):
//     AllyTeamList  AllyScoreText   RoundText   EnemyScoreText  EnemyTeamList
//     (味方の■)     (味方のスコア)  (ROUND 3)   (相手のスコア)  (相手の■)
//       ■ = 生きている人、うすい■ = 倒れた人。味方の■の下には、小さい HP バー
//   左下:HealthBar(HP バー)、HealthText(HP の数字)
//   右下:WeaponNameText(武器の名前)、AmmoText(弾の数。リロード中は「リロード中」)
//   まん中:HitMarker(当てたら一瞬出る ×)、DamageIndicator(撃たれた方向の矢印。まん中を中心にくるっと回る)
//   右上:KillFeedList(キルログを並べる Vertical Box。中身は C++ が自動で作る)

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FPSRoundGameState.h"
#include "FPSRoundHUDWidget.generated.h"

class UTextBlock;
class UProgressBar;
class UPanelWidget;
class UBorder;

UCLASS(Abstract)
class FPS_RM_API UFPSRoundHUDWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

	// ===== まん中:ヒットマーカー・撃たれた方向 =====

	/**
	 * 当てたら一瞬出る ×(Text でも Image でもよい)。照準と同じ、画面のまん中に置く。
	 * ふだんは見えない。当てたら白、倒したら赤くなって、少しずつ消える
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Hit", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HitMarker;

	/**
	 * 撃たれた方向の矢印をのせた箱(Size Box など)。画面のまん中に置いて、矢印は箱の「上のまん中」に置く。
	 * C++ がこの箱をまん中を中心に回すので、矢印が撃たれた方向を指す
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Hit", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> DamageIndicator;

	/**
	 * 黒い丸のスコープの画面(全画面)。レールガンのように「黒い丸のスコープ」の武器でのぞききったときだけ、C++ が出す。
	 * 中身はデザイナーで作る(まん中が丸くすけた黒い絵など)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Scope", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ScopeOverlay;

	// ===== まん中の少し下:拾い武器 =====

	/**
	 * 拾える武器の近くにいるときだけ出る文(「[E] レールガンを拾う」)。画面のまん中より少し下に置く。
	 * 中身と、出す / 隠すは C++ が決める
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Pickup", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PickupPromptText;

	/** ヒットマーカーを出しておく時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit", meta = (ClampMin = "0.05"))
	float HitMarkerDuration = 0.25f;

	/** 当てたときのヒットマーカーの色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit")
	FLinearColor HitMarkerColor = FLinearColor::White;

	/** 倒したときのヒットマーカーの色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit")
	FLinearColor KillMarkerColor = FLinearColor(1.0f, 0.1f, 0.1f);

	/** 頭に当てたときのヒットマーカーの色(キルログの頭の印もこの色) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit")
	FLinearColor HeadshotMarkerColor = FLinearColor(1.0f, 0.75f, 0.0f);

	/** 倒したときのヒットマーカーの大きさ(1.0 = ふつう) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit", meta = (ClampMin = "0.1"))
	float KillMarkerScale = 1.4f;

	/** 撃たれた方向の矢印を出しておく時間(秒)。だんだん消える */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Hit", meta = (ClampMin = "0.1"))
	float DamageIndicatorDuration = 1.2f;

	// ===== 右上:キルログ =====

	/** キルログを上から並べる箱(Vertical Box)。中身は C++ が自動で作る */
	UPROPERTY(BlueprintReadOnly, Category = "HUD|Kill Feed", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> KillFeedList;

	/** キルログ 1 行を出しておく時間(秒) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Kill Feed", meta = (ClampMin = "0.5"))
	float KillFeedDuration = 5.0f;

	/** キルログに同時に出す行の数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Kill Feed", meta = (ClampMin = "1"))
	int32 KillFeedMaxLines = 5;

	/** キルログの文字の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Kill Feed", meta = (ClampMin = "8"))
	int32 KillFeedFontSize = 18;

	/** 頭で倒したときに、キルログの武器の名前のうしろに出す印(色は Headshot Marker Color) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Kill Feed")
	FString KillFeedHeadshotText = TEXT("◎");

	// ===== 画面の上 =====

	/** ラウンド番号(例:「ROUND 3」「ROUND 21 延長戦」) */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoundText;

	/** 自分のチームのスコア */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AllyScoreText;

	/** 相手のチームのスコア */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyScoreText;

	/** 味方の■を並べる箱(Horizontal Box)。中身は C++ が自動で作る */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> AllyTeamList;

	/** 相手の■を並べる箱(Horizontal Box)。中身は C++ が自動で作る */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> EnemyTeamList;

	/**
	 * まん中の文字(カウントダウンなど)。名前を「StatusText」にしておくと、
	 * 準備画面のあいだだけ C++ が消す(準備画面の文字は WBP_Ready の LobbyStatusText に出すので、重ならないように)
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> StatusText;

	// ===== 左下:自分の HP =====

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	// ===== 右下:武器 =====

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AmmoText;

	// ===== 見た目の調整 =====

	/** 味方の色(■と HP バー) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look")
	FLinearColor AllyColor = FLinearColor(0.1f, 0.5f, 1.0f);

	/** 相手の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look")
	FLinearColor EnemyColor = FLinearColor(1.0f, 0.15f, 0.1f);

	/** 倒れた人の■の色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look")
	FLinearColor DeadColor = FLinearColor(0.3f, 0.3f, 0.3f, 0.5f);

	/** ■の大きさ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look")
	FVector2D PlayerIconSize = FVector2D(32.0f, 32.0f);

	/** 味方の■の下の HP バーの高さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look")
	float AllyHealthBarHeight = 6.0f;

	/** 自分の HP がこの割合(0.0〜1.0)以下になったら、HP バーを赤くする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD|Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LowHealthPercent = 0.3f;

private:
	/** チームの■1つぶんの部品 */
	struct FTeamSlotWidgets
	{
		TWeakObjectPtr<UBorder> Icon;
		TWeakObjectPtr<UProgressBar> HealthBar;   // 相手の■には HP バーはない
	};

	void UpdateTopBar();
	void UpdateHealth();
	void UpdateWeapon();
	void UpdateHitMarker();
	void UpdateDamageIndicator();
	void UpdateKillFeed();
	void UpdatePickupPrompt();

	/** GameState からキルログが届いたとき */
	void HandleKillFeed(const FKillFeedEntry& Entry);

	/** キルログ 1 行ぶん(画面の部品と、出した時刻) */
	struct FKillFeedLine
	{
		TWeakObjectPtr<UWidget> Widget;
		float AddedTime = 0.0f;
	};
	TArray<FKillFeedLine> KillFeedLines;

	/** GameState のキルログにつないだか(クライアントでは GameState が少し遅れて届くので、届いてからつなぐ) */
	TWeakObjectPtr<AFPSRoundGameState> BoundGameState;
	FDelegateHandle KillFeedHandle;

	/** 箱(List)の中に、■を Count 個作る */
	void BuildTeamSlots(UPanelWidget* List, int32 Count, bool bWithHealthBar, TArray<FTeamSlotWidgets>& OutSlots);

	/** ■の色と HP バーを、そのチームの「生きている人の HP の割合」に合わせる(生きている人が左から並ぶ) */
	void ApplyTeamSlots(TArray<FTeamSlotWidgets>& Slots, TArray<float> AliveHealthPercents, const FLinearColor& AliveColor);

	TArray<FTeamSlotWidgets> AllySlots;
	TArray<FTeamSlotWidgets> EnemySlots;

	/** ■を作ったときの人数(変わったら作り直す) */
	int32 BuiltTeamSize = -1;
};
