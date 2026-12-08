#include "ResultsViewport.h"

#include <ScrollBar.h>
#include <algorithm>
#include <cmath>

ResultsViewport::ResultsViewport()
	: BView("App results", B_FRAME_EVENTS | B_NAVIGABLE)
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	SetExplicitMinSize(BSize(100, 90));
	SetExplicitPreferredSize(BSize(450, 330));
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
}

void ResultsViewport::SetContents(BGroupView* contents, bool reset)
{
	float offset = reset ? 0 : Bounds().top;
	if (fContents) {
		fContents->RemoveSelf();
		delete fContents;
	}
	fContents = contents;
	AddChild(fContents);
	Fit(offset);
}

void ResultsViewport::FrameResized(float width, float height)
{
	BView::FrameResized(width, height);
	Fit(Bounds().top);
}

void ResultsViewport::Fit(float offset)
{
	if (!fContents || Bounds().Width() <= 0) return;
	float width = Bounds().Width();
	float height = fContents->MinSize().height;
	if (fContents->HasHeightForWidth()) {
		float minHeight;
		fContents->GetHeightForWidth(width, &minHeight, nullptr, nullptr);
		height = std::max(height, minHeight);
	}
	fContents->ResizeTo(width, ceilf(height));
	if (auto* bar = ScrollBar(B_VERTICAL)) {
		float extent = std::max(0.f, ceilf(height) - Bounds().Height());
		bar->SetRange(0, extent);
		bar->SetProportion(std::min(1.f, (Bounds().Height() + 1) / (height + 1)));
		bar->SetSteps(be_plain_font->Size() * 3, std::max(1.f, Bounds().Height() - 24));
		bar->SetValue(std::clamp(offset, 0.f, extent));
	}
}

void ResultsViewport::KeyDown(const char* bytes, int32 count)
{
	BScrollBar* bar = ScrollBar(B_VERTICAL);
	if (!bar || count != 1) { BView::KeyDown(bytes, count); return; }
	float min, max, line, page;
	bar->GetRange(&min, &max);
	bar->GetSteps(&line, &page);
	switch (bytes[0]) {
		case B_UP_ARROW: bar->SetValue(bar->Value() - line); break;
		case B_DOWN_ARROW: bar->SetValue(bar->Value() + line); break;
		case B_PAGE_UP: bar->SetValue(bar->Value() - page); break;
		case B_PAGE_DOWN: bar->SetValue(bar->Value() + page); break;
		case B_HOME: bar->SetValue(min); break;
		case B_END: bar->SetValue(max); break;
		default: BView::KeyDown(bytes, count);
	}
}

void ResultsViewport::RevealFocus(BView* focus)
{
	if (!focus || focus == this) return;
	for (BView* parent = focus->Parent(); parent; parent = parent->Parent()) {
		if (parent != this) continue;
		BRect frame = ConvertFromScreen(focus->ConvertToScreen(focus->Bounds()));
		BScrollBar* bar = ScrollBar(B_VERTICAL);
		if (bar && frame.bottom > Bounds().bottom) bar->SetValue(frame.bottom - Bounds().Height());
		else if (bar && frame.top < Bounds().top) bar->SetValue(frame.top);
		break;
	}
}
