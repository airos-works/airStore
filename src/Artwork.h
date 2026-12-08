#pragma once

#include "Catalog.h"
#include <View.h>
#include <Window.h>

class Picture : public BView {
public:
	Picture(const char* name, const BBitmap* bitmap, int app, float minHeight,
		bool icon = false, uint32 click = 0);
	void SetBitmap(const BBitmap* bitmap);
	void Draw(BRect) override;
	void MouseDown(BPoint) override;
	void MouseMoved(BPoint, uint32, const BMessage*) override;
private:
	const BBitmap* fBitmap;
	int fApp;
	bool fIcon;
	uint32 fClick;
};

void ShowGallery(const Artwork& art, int app, int shot, BRect parent);
