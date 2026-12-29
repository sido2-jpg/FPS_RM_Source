// AirstrikeSelectWidget.cpp

#include "AirstrikeSelectWidget.h"
#include "AirstrikeArea.h"
#include "FPSPlayerController.h"
#include "FPSPlayerState.h"
#include "FPSRoundGameState.h"
#include "FPSUIHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "InputCoreTypes.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/Level.h"
#include "Engine/World.h"

namespace
{
	/** 地点ごとの印の色(地点 1 = 黄色、地点 2 = 水色 …) */
	const FLinearColor SlotColors[] = {
		FLinearColor(1.0f, 0.85f, 0.2f),
		FLinearColor(0.3f, 0.9f, 1.0f),
		FLinearColor(1.0f, 0.4f, 0.8f),
		FLinearColor(0.5f, 1.0f, 0.4f)
	};

	/** 縦に並べる箱に、すき間付きで足す */
	UVerticalBoxSlot* AddSelectRow(UVerticalBox* Into, UWidget* Widget, const FMargin& Padding)
	{
		UVerticalBoxSlot* RowSlot = Into->AddChildToVerticalBox(Widget);
		if (RowSlot)
		{
			RowSlot->SetPadding(Padding);
		}
		return RowSlot;
	}
}

void UAirstrikeSelectWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
}

TSharedRef<SWidget> UAirstrikeSelectWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		WidgetTree = NewObject<UWidgetTree>(this, TEXT("WidgetTree"), RF_Transient);
	}
	if (WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	// 画面の形:
	//   Border(画面いっぱいの黒。中身はまん中)
	//   └ Vertical Box
	//      ├ 上の文字(残り時間・次に置く地点)・操作の説明
	//      └ Horizontal Box
	//         ├ SizeBox(地図の大きさ)└ Overlay ├ 地図の絵 └ 印を置く板
	//         └ Vertical Box(地点ごとの行:状態の文字・秒数のスライダー・秒数の文字)
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
	Background->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	Background->SetHorizontalAlignment(HAlign_Center);
	Background->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Background;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Background->SetContent(Column);

	TitleText = FPSUI::MakeText(WidgetTree, TEXT("空爆の地点を選んでください"), 30, FLinearColor::White, ETextJustify::Center);
	AddSelectRow(Column, TitleText, FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	AddSelectRow(Column, FPSUI::MakeText(WidgetTree, TEXT("左クリック:地点を置く   右クリック:いちばん近い地点を消す   何も置かなければ辞退"),
		16, FLinearColor(0.7f, 0.7f, 0.7f), ETextJustify::Center), FMargin(0.0f, 0.0f, 0.0f, 12.0f));

	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	AddSelectRow(Column, Body, FMargin(0.0f));

	// --- 左:地図 ---
	USizeBox* MapSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	MapSize->SetWidthOverride(MapDisplaySize);
	MapSize->SetHeightOverride(MapDisplaySize);
	Body->AddChildToHorizontalBox(MapSize);

	MapOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	MapSize->SetContent(MapOverlay);

	MapImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MapImage"));
	MapImage->SetColorAndOpacity(FLinearColor::White);
	if (UOverlaySlot* ImageSlot = MapOverlay->AddChildToOverlay(MapImage))
	{
		ImageSlot->SetHorizontalAlignment(HAlign_Fill);
		ImageSlot->SetVerticalAlignment(VAlign_Fill);
	}

	MarkerCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MarkerCanvas"));
	MarkerCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UOverlaySlot* CanvasSlot = MapOverlay->AddChildToOverlay(MarkerCanvas))
	{
		CanvasSlot->SetHorizontalAlignment(HAlign_Fill);
		CanvasSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// 「味方スポーン」「敵スポーン」の文字(場所は UpdateMapOrientation で決める)
	auto MakeSpawnLabel = [this](const TCHAR* Text, const FLinearColor& Color) -> UTextBlock*
	{
		UTextBlock* Label = FPSUI::MakeText(WidgetTree, Text, 18, Color, ETextJustify::Center);
		Label->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* LabelSlot = MarkerCanvas->AddChildToCanvas(Label))
		{
			LabelSlot->SetAutoSize(true);
			LabelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		}
		return Label;
	};
	OwnSpawnLabel = MakeSpawnLabel(TEXT("▼ 味方スポーン"), FLinearColor(0.3f, 0.7f, 1.0f));
	EnemySpawnLabel = MakeSpawnLabel(TEXT("▲ 敵スポーン"), FLinearColor(1.0f, 0.3f, 0.3f));

	// --- 右:地点ごとの行 ---
	UVerticalBox* SlotColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	if (UHorizontalBoxSlot* ColumnSlot = Body->AddChildToHorizontalBox(SlotColumn))
	{
		ColumnSlot->SetPadding(FMargin(24.0f, 0.0f, 0.0f, 0.0f));
		ColumnSlot->SetVerticalAlignment(VAlign_Center);
	}

	for (int32 i = 0; i < MaxSlots; ++i)
	{
		// 地図の上の印(例:「◎1」)
		UTextBlock* Marker = FPSUI::MakeText(WidgetTree, FString::Printf(TEXT("◎%d"), i + 1), 26, SlotColors[i], ETextJustify::Center);
		Marker->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* MarkerSlot = MarkerCanvas->AddChildToCanvas(Marker))
		{
			MarkerSlot->SetAutoSize(true);
			MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		}
		Markers.Add(Marker);

		// 右の行:状態の文字・スライダー・秒数の文字
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* Status = FPSUI::MakeText(WidgetTree, TEXT(""), 20, SlotColors[i]);
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, Status, 230.0f));

		USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
		Slider->SetStepSize(1.0f);
		if (UHorizontalBoxSlot* SliderSlot = Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, Slider, 220.0f)))
		{
			SliderSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* DelayText = FPSUI::MakeText(WidgetTree, TEXT(""), 20, FLinearColor::White, ETextJustify::Right);
		Row->AddChildToHorizontalBox(FPSUI::WrapWidth(WidgetTree, DelayText, 100.0f));

		AddSelectRow(SlotColumn, Row, FMargin(0.0f, 8.0f));
		SlotRows.Add(Row);
		SlotStatusTexts.Add(Status);
		DelaySliders.Add(Slider);
		DelayTexts.Add(DelayText);
	}

	return Super::RebuildWidget();
}

void UAirstrikeSelectWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 地点ごとの入れ物を、いちばん多い数ぶん用意する
	Points.Init(FVector2D(0.5f, 0.5f), MaxSlots);
	bHasPoint.Init(false, MaxSlots);
	LastDelays.Init(-1.0f, MaxSlots);
	NextSlot = 0;

	// スライダーの範囲を、GameState の秒数の範囲(5〜30 秒)にする
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const FVector2D Range = RoundState ? RoundState->AirstrikeDelayRange : FVector2D(5.0f, 30.0f);
	for (USlider* Slider : DelaySliders)
	{
		Slider->SetMinValue(Range.X);
		Slider->SetMaxValue(Range.Y);
		Slider->SetValue(Range.X);
	}

	// 今のマップの、空爆の範囲の箱を探して、地図を撮る
	if (World)
	{
		for (TActorIterator<AAirstrikeArea> It(World); It; ++It)
		{
			const ULevel* Level = It->GetLevel();
			if (Level && Level->bIsVisible)
			{
				Area = *It;
				break;
			}
		}
	}
	if (AAirstrikeArea* MapArea = Area.Get())
	{
		MapImage->SetBrushResourceObject(MapArea->CaptureMapImage());
	}
	else
	{
		MapImage->SetColorAndOpacity(FLinearColor(0.1f, 0.1f, 0.1f));
		UE_LOG(LogTemp, Warning, TEXT("空爆:今のマップに Airstrike Area(空爆の範囲)が見つかりません"));
	}

	UpdateMarkers();
}

void UAirstrikeSelectWidget::NativeDestruct()
{
	if (bDirty)
	{
		SendTargets();
	}
	if (AAirstrikeArea* MapArea = Area.Get())
	{
		MapArea->StopMapCapture();
	}
	Super::NativeDestruct();
}

int32 UAirstrikeSelectWidget::GetSlotCount() const
{
	const APlayerController* PC = GetOwningPlayer();
	const AFPSPlayerState* FPSState = PC ? PC->GetPlayerState<AFPSPlayerState>() : nullptr;
	return FPSState ? FMath::Clamp(FPSState->AirstrikeSlots, 0, MaxSlots) : 0;
}

void UAirstrikeSelectWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bOrientationReady)
	{
		bOrientationReady = UpdateMapOrientation();
	}

	const int32 SlotCount = GetSlotCount();
	if (SlotCount > 0 && NextSlot >= SlotCount)
	{
		NextSlot = 0;
	}

	// --- 上の文字:残り時間と、次に置く地点 ---
	const UWorld* World = GetWorld();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const int32 Remaining = RoundState ? FMath::CeilToInt(RoundState->GetPhaseTimeRemaining()) : 0;
	FString Title = FString::Printf(TEXT("空爆の地点を選んでください   残り %d 秒"), Remaining);
	if (SlotCount > 1)
	{
		Title += FString::Printf(TEXT("\n次のクリック:地点 %d(ボットの分もあなたが決めます)"), NextSlot + 1);
	}
	TitleText->SetText(FText::FromString(Title));

	// --- 地点ごとの行 ---
	for (int32 i = 0; i < MaxSlots; ++i)
	{
		const bool bUsed = i < SlotCount;
		SlotRows[i]->SetVisibility(bUsed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (!bUsed)
		{
			continue;
		}

		SlotStatusTexts[i]->SetText(FText::FromString(FString::Printf(TEXT("地点 %d:%s"), i + 1,
			bHasPoint[i] ? TEXT("選択ずみ") : TEXT("未選択(辞退)"))));

		const float Delay = FMath::RoundToFloat(DelaySliders[i]->GetValue());
		DelayTexts[i]->SetText(FText::FromString(FString::Printf(TEXT("%d 秒後"), FMath::RoundToInt(Delay))));
		if (Delay != LastDelays[i])
		{
			LastDelays[i] = Delay;
			bDirty = bDirty || bHasPoint[i];
		}
	}

	// --- 変わっていれば、サーバーに送る(送りすぎないように、0.2 秒あける)---
	const float Now = World ? World->GetRealTimeSeconds() : 0.0f;
	if (bDirty && Now - LastSendTime >= 0.2f)
	{
		SendTargets();
	}
}

FReply UAirstrikeSelectWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const int32 SlotCount = GetSlotCount();
	if (MapImage && SlotCount > 0)
	{
		const FGeometry& MapGeometry = MapImage->GetCachedGeometry();
		const FVector2D Local = MapGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
		const FVector2D Size = MapGeometry.GetLocalSize();
		if (Size.X > 1.0f && Size.Y > 1.0f && Local.X >= 0.0f && Local.Y >= 0.0f && Local.X <= Size.X && Local.Y <= Size.Y)
		{
			const FVector2D MapPoint(Local.X / Size.X, Local.Y / Size.Y);

			if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				const AAirstrikeArea* MapArea = Area.Get();
				if (MapArea && !MapArea->IsInsideXY(MapArea->MapToWorld(MapPoint)))
				{
					return FReply::Handled();
				}
				Points[NextSlot] = MapPoint;
				bHasPoint[NextSlot] = true;
				NextSlot = (NextSlot + 1) % SlotCount;
			}
			else if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				int32 Nearest = INDEX_NONE;
				float NearestDistance = 0.0f;
				for (int32 i = 0; i < SlotCount; ++i)
				{
					const float Distance = FVector2D::Distance(Points[i], MapPoint);
					if (bHasPoint[i] && (Nearest == INDEX_NONE || Distance < NearestDistance))
					{
						Nearest = i;
						NearestDistance = Distance;
					}
				}
				if (Nearest != INDEX_NONE)
				{
					bHasPoint[Nearest] = false;
					NextSlot = Nearest;
				}
			}
			bDirty = true;
			UpdateMarkers();
			return FReply::Handled();
		}
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

bool UAirstrikeSelectWidget::UpdateMapOrientation()
{
	const AAirstrikeArea* MapArea = Area.Get();
	const UWorld* World = GetWorld();
	const APlayerController* PC = GetOwningPlayer();
	const AFPSRoundGameState* RoundState = World ? World->GetGameState<AFPSRoundGameState>() : nullptr;
	const AFPSPlayerState* FPSState = PC ? PC->GetPlayerState<AFPSPlayerState>() : nullptr;
	if (!MapArea || !RoundState || !FPSState || !MapOverlay)
	{
		return false;
	}

	// 自分のチームが、どちら側(0 = Player のスタート地点、1 = Player2 / Bot のスタート地点)から出ているか。
	// GameMode の ChooseStartForTeam と同じ考え方:マップの後半(bSidesSwapped)は入れかわる
	const int32 MyTeam = FPSState->TeamId;
	const int32 MySide = RoundState->bSidesSwapped ? (MyTeam == 0 ? 1 : 0) : MyTeam;
	if (MySide != 0 && MySide != 1)
	{
		return true;
	}

	// 側ごとに、スタート地点の地図の上の点を足し合わせて、数を数える(あとで平均 = まん中を出す)
	FVector2D SideSum[2] = { FVector2D::ZeroVector, FVector2D::ZeroVector };
	int32 SideCount[2] = { 0, 0 };
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (It->GetLevel() != MapArea->GetLevel())
		{
			continue;
		}
		// ※ タグの名前は GameMode の Player Start Tag(Player)・Team1 Player Start Tag(Player2)・Bot Start Tag(Bot)の初期値と同じ
		int32 Side = -1;
		if (It->PlayerStartTag == TEXT("Player"))
		{
			Side = 0;
		}
		else if (It->PlayerStartTag == TEXT("Player2") || It->PlayerStartTag == TEXT("Bot"))
		{
			Side = 1;
		}
		if (Side < 0)
		{
			continue;
		}
		SideSum[Side] += MapArea->WorldToMap(It->GetActorLocation());
		SideCount[Side]++;
	}
	if (SideCount[0] == 0 || SideCount[1] == 0)
	{
		return true;
	}

	const int32 EnemySide = 1 - MySide;
	const FVector2D Own = SideSum[MySide] / SideCount[MySide];
	const FVector2D Enemy = SideSum[EnemySide] / SideCount[EnemySide];
	const FVector2D Dir = Own - Enemy;

	// 地図を 0・90・180・270 度(時計回り)に回したとき、この向きが画面の下をどれだけ向くか(大きいほど下向き)
	const float Scores[4] = { static_cast<float>(Dir.Y), static_cast<float>(Dir.X),
		static_cast<float>(-Dir.Y), static_cast<float>(-Dir.X) };
	int32 Best = 0;
	for (int32 i = 1; i < 4; ++i)
	{
		if (Scores[i] > Scores[Best])
		{
			Best = i;
		}
	}
	MapAngle = Best * 90.0f;
	MapOverlay->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	MapOverlay->SetRenderTransformAngle(MapAngle);

	// 「味方スポーン」「敵スポーン」の文字を置く(地図といっしょに回るので、反対に回して読めるようにする)
	auto PlaceLabel = [this](UTextBlock* Label, const FVector2D& MapPoint)
	{
		if (UCanvasPanelSlot* LabelSlot = Label ? Cast<UCanvasPanelSlot>(Label->Slot) : nullptr)
		{
			LabelSlot->SetPosition(MapPoint * MapDisplaySize);
		}
		if (Label)
		{
			Label->SetRenderTransformAngle(-MapAngle);
			Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	};
	PlaceLabel(OwnSpawnLabel, Own);
	PlaceLabel(EnemySpawnLabel, Enemy);

	UpdateMarkers();
	return true;
}

void UAirstrikeSelectWidget::UpdateMarkers()
{
	const int32 SlotCount = GetSlotCount();
	for (int32 i = 0; i < Markers.Num(); ++i)
	{
		const bool bShow = i < SlotCount && bHasPoint.IsValidIndex(i) && bHasPoint[i];
		Markers[i]->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShow)
		{
			if (UCanvasPanelSlot* MarkerSlot = Cast<UCanvasPanelSlot>(Markers[i]->Slot))
			{
				MarkerSlot->SetPosition(Points[i] * MapDisplaySize);
			}
			Markers[i]->SetRenderTransformAngle(-MapAngle);
		}
	}
}

void UAirstrikeSelectWidget::SendTargets()
{
	bDirty = false;
	const UWorld* World = GetWorld();
	LastSendTime = World ? World->GetRealTimeSeconds() : 0.0f;

	AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetOwningPlayer());
	if (!PC)
	{
		return;
	}

	TArray<FVector2D> SendPoints;
	TArray<float> SendDelays;
	const int32 SlotCount = GetSlotCount();
	for (int32 i = 0; i < SlotCount; ++i)
	{
		if (bHasPoint[i])
		{
			SendPoints.Add(Points[i]);
			SendDelays.Add(FMath::RoundToFloat(DelaySliders[i]->GetValue()));
		}
	}
	PC->RequestAirstrikeTargets(SendPoints, SendDelays);
}
