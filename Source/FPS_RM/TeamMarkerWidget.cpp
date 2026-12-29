// TeamMarkerWidget.cpp

#include "TeamMarkerWidget.h"
#include "Components/TextBlock.h"

void UTeamMarkerWidget::SetMarkerText(const FText& InText)
{
	// NameText を置いていれば、そこに文字を入れる
	if (NameText)
	{
		NameText->SetText(InText);
	}

	// Blueprint にも知らせる
	OnMarkerTextChanged(InText);
}
