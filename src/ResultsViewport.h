#pragma once

#include <GroupView.h>

// The viewport keeps the window's size independent of the height of the catalog.
class ResultsViewport : public BView {
public:
	ResultsViewport();
	void SetContents(BGroupView* contents, bool resetPosition);
	void FrameResized(float width, float height) override;
	void KeyDown(const char* bytes, int32 count) override;
	void RevealFocus(BView* focus);
private:
	void Fit(float offset);
	BGroupView* fContents = nullptr;
};
