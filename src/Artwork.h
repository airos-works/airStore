#pragma once

#include "Catalog.h"

#include <Button.h>
#include <GroupView.h>
#include <StringView.h>
#include <Window.h>

class AppCard : public BGroupView {
public:
	explicit AppCard(int app);
	void Draw(BRect) override;
	void MessageReceived(BMessage*) override;
	void Paint(BView* child) const;
private:
	int fApp;
};

class CardLabel : public BStringView {
public:
	CardLabel(const char* text, const BFont& font);
	void Draw(BRect update) override;
};

enum class PictureMode { Preview, Icon, FullScreen };
class Picture : public BView {
public:
	Picture(const char* name, const BBitmap* bitmap, int app, float minHeight,
		PictureMode mode = PictureMode::Preview, uint32 click = 0);
	void LoadShot(int shot);
	void Draw(BRect) override;
	void MouseDown(BPoint) override;
	void MouseMoved(BPoint, uint32, const BMessage*) override;
private:
	std::unique_ptr<BBitmap> fOwned;
	const BBitmap* fBitmap;
	int fApp;
	PictureMode fMode;
	uint32 fClick;
};

constexpr uint32 kGalleryClosed = 'gcls';
BButton* ShotButton(bool next, BMessage* action);
void ShowGallery(int app, int shot, BWindow* parent);
