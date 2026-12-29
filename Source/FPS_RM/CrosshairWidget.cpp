// CrosshairWidget.cpp

#include "CrosshairWidget.h"
#include "FPSPlayerController.h"
#include "FPSPlayerCameraManager.h"
#include "FPSCharacterBase.h"
#include "WeaponBase.h"
#include "SwordWeapon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"

namespace
{
	/** 選べる色(名前と色)。ここに 1 行足せば、設定画面の色も増える */
	struct FCrosshairColorEntry
	{
		const TCHAR* Name;
		FLinearColor Color;
	};

	const FCrosshairColorEntry CrosshairColors[] =
	{
		{ TEXT("白"),		FLinearColor(1.0f, 1.0f, 1.0f) },
		{ TEXT("緑"),		FLinearColor(0.0f, 1.0f, 0.0f) },
		{ TEXT("黄"),		FLinearColor(1.0f, 1.0f, 0.0f) },
		{ TEXT("シアン"),	FLinearColor(0.0f, 1.0f, 1.0f) },
		{ TEXT("ピンク"),	FLinearColor(1.0f, 0.2f, 1.0f) },
		{ TEXT("赤"),		FLinearColor(1.0f, 0.1f, 0.1f) },
	};

	// 大きさ 1.0 のときの形(画面の点 = ピクセルの数。1920×1080 の画面のとき)
	constexpr float LineThickness = 2.0f;	// 線の太さ
	constexpr float LineLength = 6.0f;		// 線の長さ(まん中から外へ)
	constexpr float CenterGap = 4.0f;		// すき間のある十字の、まん中のすき間(まん中から線の始まりまで)
	constexpr float DotSize = 4.0f;			// ドットの大きさ

	/** ピクセルの数に丸める(最低 1) */
	int32 ToPixels(float Value)
	{
		return FMath::Max(1, FMath::RoundToInt(Value));
	}

	/** 白い四角を描くための、ただの白い「筆」 */
	const FSlateBrush* GetWhiteBrush()
	{
		static const FSlateColorBrush WhiteBrush(FLinearColor::White);
		return &WhiteBrush;
	}

	/** 黒いふちの色 */
	const FLinearColor OutlineColor(0.0f, 0.0f, 0.0f, 0.85f);

	/**
	 * 画面のピクセルで決めた四角(Boxes)を描く。bOutline なら、うしろに 1 ピクセル大きい黒い四角(ふち)も描く。
	 * どの照準(設定の照準・腰うち・剣)も、これで描く
	 */
	int32 DrawPixelBoxes(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		TArrayView<const FIntRect> Boxes, const FLinearColor& Color, bool bOutline, float DpiScale)
	{
		// ピクセルの四角を、この Widget の中の位置に直して描く
		auto DrawBox = [&](const FIntRect& Rect, int32 Layer, const FLinearColor& BoxColor)
		{
			const FVector2D LocalTopLeft = AllottedGeometry.AbsoluteToLocal(FVector2D(Rect.Min));
			const FVector2D LocalSize = FVector2D(Rect.Size()) / FMath::Max(DpiScale, 0.01f);
			FSlateDrawElement::MakeBox(OutDrawElements, Layer,
				AllottedGeometry.ToPaintGeometry(FVector2f(LocalSize), FSlateLayoutTransform(FVector2f(LocalTopLeft))),
				GetWhiteBrush(), ESlateDrawEffect::None, BoxColor);
		};

		// 1) 黒いふち(線より 1 ピクセルずつ大きい黒い四角を、うしろに描く)
		if (bOutline)
		{
			const int32 O = ToPixels(DpiScale);
			for (const FIntRect& Rect : Boxes)
			{
				DrawBox(FIntRect(Rect.Min - FIntPoint(O, O), Rect.Max + FIntPoint(O, O)), LayerId, OutlineColor);
			}
		}

		// 2) 色の付いた線
		for (const FIntRect& Rect : Boxes)
		{
			DrawBox(Rect, LayerId + 1, Color);
		}
		return LayerId + 1;
	}

	/** Widget のまん中を、画面のピクセルの位置で返す(半分のピクセルにかかると線がぼやけるので、整数にそろえる) */
	FIntPoint GetPixelCenter(const FGeometry& AllottedGeometry)
	{
		const FVector2D AbsCenter = AllottedGeometry.LocalToAbsolute(FVector2D(AllottedGeometry.GetLocalSize()) * 0.5);
		return FIntPoint(FMath::RoundToInt(AbsCenter.X), FMath::RoundToInt(AbsCenter.Y));
	}
}

// ========== 色・種類の名前 ==========

int32 UCrosshairWidget::GetColorCount()
{
	return static_cast<int32>(UE_ARRAY_COUNT(CrosshairColors));
}

FLinearColor UCrosshairWidget::GetColor(int32 ColorIndex)
{
	return CrosshairColors[FMath::Clamp(ColorIndex, 0, GetColorCount() - 1)].Color;
}

FString UCrosshairWidget::GetColorName(int32 ColorIndex)
{
	return CrosshairColors[FMath::Clamp(ColorIndex, 0, GetColorCount() - 1)].Name;
}

FString UCrosshairWidget::GetTypeName(ECrosshairType Type)
{
	switch (Type)
	{
	case ECrosshairType::Cross:		return TEXT("十字");
	case ECrosshairType::GapCross:	return TEXT("すき間のある十字");
	case ECrosshairType::Dot:		return TEXT("ドット");
	default:						return TEXT("?");
	}
}

// ========== 描く ==========

int32 UCrosshairWidget::PaintCrosshair(const FCrosshairSettings& Settings, const FGeometry& AllottedGeometry,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FVector2D& Center)
{
	// 画面の拡大率(4K の画面などでは 2 倍になる)。これをかけて、どの画面でも同じくらいの大きさに見えるようにする
	const float DpiScale = AllottedGeometry.GetAccumulatedLayoutTransform().GetScale();
	const float Scale = FMath::Clamp(Settings.Size, 0.25f, 5.0f) * DpiScale;

	// まん中を、画面のピクセルの角にそろえる(半分のピクセルにかかると、線がぼやけるため)
	const FVector2D AbsCenter = AllottedGeometry.LocalToAbsolute(Center);
	const FIntPoint C(FMath::RoundToInt(AbsCenter.X), FMath::RoundToInt(AbsCenter.Y));

	// 描く四角を、画面のピクセルで決める(X, Y = 左上、W, H = 横と縦の長さ)
	TArray<FIntRect, TInlineAllocator<4>> Boxes;
	auto AddBox = [&Boxes](int32 X, int32 Y, int32 W, int32 H)
	{
		Boxes.Add(FIntRect(X, Y, X + W, Y + H));
	};

	const int32 T = ToPixels(LineThickness * Scale);		// 線の太さ
	const int32 Half = T / 2;								// まん中から線のはしまで
	switch (Settings.Type)
	{
	case ECrosshairType::Cross:
	{
		// まん中がつながった十字:横の線 1 本 + 縦の線 1 本
		const int32 Arm = ToPixels(LineLength * Scale);
		const int32 Full = Arm * 2 + T;
		AddBox(C.X - Half - Arm, C.Y - Half, Full, T);		// 横
		AddBox(C.X - Half, C.Y - Half - Arm, T, Full);		// 縦
		break;
	}
	case ECrosshairType::GapCross:
	{
		// まん中にすき間のある十字:上下左右に 4 本
		const int32 Arm = ToPixels(LineLength * Scale);
		const int32 Gap = ToPixels(CenterGap * Scale);
		AddBox(C.X + Gap, C.Y - Half, Arm, T);				// 右
		AddBox(C.X - Gap - Arm, C.Y - Half, Arm, T);		// 左
		AddBox(C.X - Half, C.Y + Gap, T, Arm);				// 下
		AddBox(C.X - Half, C.Y - Gap - Arm, T, Arm);		// 上
		break;
	}
	case ECrosshairType::Dot:
	default:
	{
		const int32 D = ToPixels(DotSize * Scale);
		AddBox(C.X - D / 2, C.Y - D / 2, D, D);
		break;
	}
	}

	// 四角を描く(黒いふち → 色の付いた線)
	return DrawPixelBoxes(AllottedGeometry, OutDrawElements, LayerId, Boxes, GetColor(Settings.ColorIndex), Settings.bOutline, DpiScale);
}

int32 UCrosshairWidget::PaintHipCrosshair(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, float SpreadDegrees, float FOVDegrees) const
{
	const float DpiScale = AllottedGeometry.GetAccumulatedLayoutTransform().GetScale();
	const FIntPoint C = GetPixelCenter(AllottedGeometry);

	// --- ブレの角度が、画面の上で何ピクセルになるか ---
	// 視野(横の角度)の半分が、画面の横はばの半分に映る。
	// 「tan(ブレ) ÷ tan(視野の半分)」が、画面の横はばの半分に対する割合になる
	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;
	if (const APlayerController* PC = GetOwningPlayer())
	{
		PC->GetViewportSize(ViewportWidth, ViewportHeight);
	}
	if (ViewportWidth <= 0)
	{
		ViewportWidth = FMath::RoundToInt(AllottedGeometry.GetAbsoluteSize().X);
	}
	const float HalfFOVRadians = FMath::DegreesToRadians(FMath::Clamp(FOVDegrees, 1.0f, 170.0f) * 0.5f);
	const float SpreadRadians = FMath::DegreesToRadians(FMath::Clamp(SpreadDegrees, 0.0f, 45.0f));
	const float SpreadPixels = FMath::Tan(SpreadRadians) / FMath::Tan(HalfFOVRadians) * (ViewportWidth * 0.5f);

	// --- 4 本の線を決める ---
	const int32 T = ToPixels(HipLineThickness * DpiScale);
	const int32 Half = T / 2;
	const int32 L = ToPixels(HipLineLength * DpiScale);
	const int32 Gap = FMath::Max(ToPixels(HipMinGap * DpiScale), FMath::RoundToInt(SpreadPixels));

	TArray<FIntRect, TInlineAllocator<4>> Boxes;
	Boxes.Add(FIntRect(C.X - Half, C.Y - Gap - L, C.X - Half + T, C.Y - Gap));
	Boxes.Add(FIntRect(C.X - Half, C.Y + Gap, C.X - Half + T, C.Y + Gap + L));
	Boxes.Add(FIntRect(C.X - Gap - L, C.Y - Half, C.X - Gap, C.Y - Half + T));
	Boxes.Add(FIntRect(C.X + Gap, C.Y - Half, C.X + Gap + L, C.Y - Half + T));

	return DrawPixelBoxes(AllottedGeometry, OutDrawElements, LayerId, Boxes, HipColor, true, DpiScale);
}

int32 UCrosshairWidget::PaintSwordCrosshair(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, bool bDuelTarget, bool bWarpMark) const
{
	const float DpiScale = AllottedGeometry.GetAccumulatedLayoutTransform().GetScale();
	const FIntPoint C = GetPixelCenter(AllottedGeometry);

	const int32 T = ToPixels(LineThickness * DpiScale);
	const int32 Half = T / 2;
	const int32 L = ToPixels(SwordLineLength * DpiScale);
	const int32 Gap = ToPixels(SwordGap * DpiScale);

	TArray<FIntRect, TInlineAllocator<4>> Boxes;
	Boxes.Add(FIntRect(C.X - Gap - L, C.Y - Half, C.X - Gap, C.Y - Half + T));
	Boxes.Add(FIntRect(C.X + Gap, C.Y - Half, C.X + Gap + L, C.Y - Half + T));
	Boxes.Add(FIntRect(C.X - Half, C.Y - Half, C.X - Half + T, C.Y - Half + T));

	const FLinearColor Color = bDuelTarget ? DuelTargetColor : SwordColor;
	int32 MaxLayer = DrawPixelBoxes(AllottedGeometry, OutDrawElements, LayerId, Boxes, Color, true, DpiScale);

	if (bWarpMark)
	{
		// ひし形は「線を順番につなぐ」形で描く(位置は Widget の中の位置。拡大率は Unreal が自動でかける)
		const FVector2f Center = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f + FVector2f(0.0f, WarpMarkOffset);
		const float S = WarpMarkSize;
		TArray<FVector2f> Points;
		Points.Add(Center + FVector2f(0.0f, -S));
		Points.Add(Center + FVector2f(S, 0.0f));
		Points.Add(Center + FVector2f(0.0f, S));
		Points.Add(Center + FVector2f(-S, 0.0f));
		Points.Add(Center + FVector2f(0.0f, -S));

		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 1, AllottedGeometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, OutlineColor, true, 4.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, MaxLayer + 2, AllottedGeometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, WarpMarkColor, true, 2.0f);
		MaxLayer += 2;
	}
	return MaxLayer;
}

void UCrosshairWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 照準はクリックを受け取らない(うしろのボタンなどが押せるように)
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// WBP_Crosshair の中にある、前の照準の画像を隠す(この Widget が自分で描くので)
	if (WidgetTree)
	{
		WidgetTree->ForEachWidget([](UWidget* Widget)
		{
			if (UImage* OldImage = Cast<UImage>(Widget))
			{
				OldImage->SetVisibility(ESlateVisibility::Collapsed);
			}
		});
	}
}

int32 UCrosshairWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Center = FVector2D(AllottedGeometry.GetLocalSize()) * 0.5;

	// 設定画面の見本:いつも「設定で選んだ照準」を描く
	if (bAlwaysVisible)
	{
		return FMath::Max(MaxLayer, PaintCrosshair(GetSettings(), AllottedGeometry, OutDrawElements, MaxLayer + 1, Center));
	}
	if (!ShouldDraw())
	{
		return MaxLayer;
	}

	// ===== 場面で照準を切りかえる =====
	const AFPSCharacterBase* Viewed = GetViewedCharacter();
	AWeaponBase* Weapon = Viewed ? Viewed->CurrentWeapon.Get() : nullptr;
	int32 NewLayer = MaxLayer;

	if (ASwordWeapon* Sword = Cast<ASwordWeapon>(Weapon))
	{
		// 赤・ワープの印は、自分の剣のときだけ(観戦中の味方の剣は、決闘やワープの情報が届かないので出さない)
		const APlayerController* PC = GetOwningPlayer();
		const bool bMine = PC && Viewed == PC->GetPawn();
		const bool bDuelTarget = bMine && Sword->GetDuelUsesLeft() > 0 && Sword->IsAimingAtDuelTarget();
		const bool bWarpMark = bMine && Sword->GetWarpCooldownRemaining() <= 0.0f && Sword->IsWarpAimValid();
		NewLayer = PaintSwordCrosshair(AllottedGeometry, OutDrawElements, MaxLayer + 1, bDuelTarget, bWarpMark);
	}
	else if (Weapon && Weapon->IsOwnerAiming())
	{
		NewLayer = PaintCrosshair(GetSettings(), AllottedGeometry, OutDrawElements, MaxLayer + 1, Center);
	}
	else
	{
		const float Spread = Weapon ? Weapon->GetEffectiveSpread() : 0.0f;
		float FOV = 90.0f;
		const APlayerController* PC = GetOwningPlayer();
		if (PC && PC->PlayerCameraManager)
		{
			FOV = PC->PlayerCameraManager->GetFOVAngle();
		}
		NewLayer = PaintHipCrosshair(AllottedGeometry, OutDrawElements, MaxLayer + 1, Spread, FOV);
	}
	return FMath::Max(MaxLayer, NewLayer);
}

AFPSCharacterBase* UCrosshairWidget::GetViewedCharacter() const
{
	const APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return nullptr;
	}
	if (PC->PlayerCameraManager)
	{
		if (AFPSCharacterBase* Target = Cast<AFPSCharacterBase>(PC->PlayerCameraManager->GetViewTargetPawn()))
		{
			return Target;
		}
	}
	return Cast<AFPSCharacterBase>(PC->GetPawn());
}

bool UCrosshairWidget::ShouldDraw() const
{
	const APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		return true;
	}

	if (const AFPSPlayerCameraManager* Camera = Cast<AFPSPlayerCameraManager>(PC->PlayerCameraManager))
	{
		// 味方を肩のうしろから(三人称で)観戦しているときは出さない。
		// 一人称の観戦(味方の目の位置から見る)なら、照準を出す
		if ((Camera->IsSpectatingOther() && !Camera->IsSpectatingInFirstPerson()))
		{
			return false;
		}
	}

	// 倒れているときは出さない
	if (const AFPSCharacterBase* MyCharacter = Cast<AFPSCharacterBase>(PC->GetPawn()))
	{
		if (MyCharacter->IsDead())
		{
			return false;
		}
	}
	return true;
}

FCrosshairSettings UCrosshairWidget::GetSettings() const
{
	if (const AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer()))
	{
		return PC->GetCrosshairSettings();
	}
	return FCrosshairSettings();
}
