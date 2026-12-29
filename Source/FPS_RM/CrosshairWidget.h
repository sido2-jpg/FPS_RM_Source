// CrosshairWidget.h
// 画面のまん中の照準(クロスヘア)を描く Widget。
//   - 種類:十字 / すき間のある十字 / ドット(VALORANT のクロスヘアを参考にした 3 種類)
//   - 色:白・緑・黄・シアン・ピンク・赤(設定画面で選ぶ)
//   - 大きさ:0.5〜3.0 倍(設定画面のスライダー)
//   - 黒いふち(明るい背景でも見えやすい)の ON / OFF
//   設定は FPSPlayerController が持っていて、PC ごとに保存する。この Widget は毎回それを読んで描く
//
// 画像を使わず、C++ で四角を描いている(NativePaint)。WBP_Crosshair の親をこのクラスにすると、
// WBP の中の画像は隠して、この照準を描く。
// 設定画面の「見本」にも、このクラスを使う(bAlwaysVisible = true)。
//
// 場面で照準が変わる:
//   - 腰うち(のぞいていない):上下左右の白い線 4 本。武器のブレに合わせて広がる(全員同じ。設定では変えられない)
//   - スコープをのぞいている:上の「設定で選んだ照準」(種類・色・大きさ)
//   - 剣を持っている:横線 2 本。決闘できる相手をねらうと赤、ワープできる場所をねらうと下に紫のひし形

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CrosshairWidget.generated.h"

/** 照準の種類 */
UENUM(BlueprintType)
enum class ECrosshairType : uint8
{
	Cross		UMETA(DisplayName = "十字"),				// まん中がつながった小さい十字
	GapCross	UMETA(DisplayName = "すき間のある十字"),	// まん中にすき間がある十字
	Dot			UMETA(DisplayName = "ドット"),			// 小さい点だけ
	Count		UMETA(Hidden)
};

/** 照準の設定(PC ごとに保存する) */
USTRUCT(BlueprintType)
struct FCrosshairSettings
{
	GENERATED_BODY()

	/** 種類 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair")
	ECrosshairType Type = ECrosshairType::GapCross;

	/** 色の番号(UCrosshairWidget::GetColorCount の数だけある。0 = 白) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair")
	int32 ColorIndex = 1;

	/** 大きさ(1.0 = ふつう) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair")
	float Size = 1.0f;

	/** 黒いふちを付けるか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair")
	bool bOutline = true;
};

UCLASS(Blueprintable)
class FPS_RM_API UCrosshairWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** true なら、スコープをのぞいている・倒れている、などでも隠さない(設定画面の見本用) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair")
	bool bAlwaysVisible = false;

	// ===== 腰うちの照準(全員同じ。設定画面では変えられない) =====
	// 上下左右に短い線が 4 本。線の内側のはしが「弾が飛ぶ範囲のふち」になるように、ブレに合わせて広がる
	// 大きさの数字は、1920×1080 の画面のときのピクセルの数

	/** 線の長さ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Hip")
	float HipLineLength = 12.0f;

	/** 線の太さ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Hip")
	float HipLineThickness = 3.0f;

	/** まん中から線までの、いちばん小さい間かく(ブレがとても小さくても、線がまん中でくっつかないように) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Hip")
	float HipMinGap = 6.0f;

	/** 線の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Hip")
	FLinearColor HipColor = FLinearColor(0.95f, 0.95f, 0.95f);

	// ===== 剣の照準 =====
	// 横線 2 本 + まん中の小さい点。決闘できる相手をねらうと赤、ワープできる場所をねらうと下に紫のひし形

	/** 横線 1 本の長さ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	float SwordLineLength = 18.0f;

	/** まん中から横線までの間かく */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	float SwordGap = 8.0f;

	/** ふつうのときの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	FLinearColor SwordColor = FLinearColor(0.95f, 0.95f, 0.95f);

	/** 決闘できる相手をねらっているときの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	FLinearColor DuelTargetColor = FLinearColor(1.0f, 0.1f, 0.1f);

	/** ワープできる場所の印(ひし形)の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	FLinearColor WarpMarkColor = FLinearColor(0.6f, 0.3f, 1.0f);

	/** ワープの印の大きさ(まん中から角まで) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	float WarpMarkSize = 6.0f;

	/** 照準のまん中から、ワープの印のまん中までの下への距離 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crosshair|Sword")
	float WarpMarkOffset = 22.0f;

	// ===== 色・種類の名前(設定画面で使う) =====

	/** 選べる色の数 */
	static int32 GetColorCount();

	/** 色の番号から、色 */
	static FLinearColor GetColor(int32 ColorIndex);

	/** 色の番号から、色の名前(例:緑) */
	static FString GetColorName(int32 ColorIndex);

	/** 種類の名前(例:すき間のある十字) */
	static FString GetTypeName(ECrosshairType Type);

	/**
	 * 照準を描く(この Widget と、設定画面の見本で使う)。
	 * Center = 描くまん中(Widget の中の位置)
	 */
	static int32 PaintCrosshair(const FCrosshairSettings& Settings, const FGeometry& AllottedGeometry,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FVector2D& Center);

protected:
	/** WBP の中に画像などがあれば隠す(この Widget が自分で照準を描くので) */
	virtual void NativeConstruct() override;

	/** 照準を描く */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** 今、照準を出してよいか(黒い丸のスコープをのぞいている・倒れている・観戦中 なら出さない) */
	bool ShouldDraw() const;

	/** 使う設定(PlayerController が持っている設定。なければ初期値) */
	FCrosshairSettings GetSettings() const;

	// ===== 場面ごとの照準 =====

	/** 画面に映っているキャラクター(ふつうは自分。一人称で観戦しているときは、その味方) */
	class AFPSCharacterBase* GetViewedCharacter() const;

	/**
	 * 腰うちの照準を描く。SpreadDegrees = 弾が散らばる大きさ(度)、FOVDegrees = 今の視野(横の角度)。
	 * 画面の上で「ブレの角度がどれくらいの長さになるか」を計算して、その外側に 4 本の線を描く
	 */
	int32 PaintHipCrosshair(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		float SpreadDegrees, float FOVDegrees) const;

	/** 剣の照準を描く。bDuelTarget = 赤くするか、bWarpMark = ワープの印を出すか */
	int32 PaintSwordCrosshair(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		bool bDuelTarget, bool bWarpMark) const;
};
