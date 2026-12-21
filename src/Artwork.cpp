#include "Artwork.h"

#include <ControlLook.h>
#include <TranslationUtils.h>
#include <Button.h>
#include <GroupView.h>
#include <StringView.h>
#include <LayoutBuilder.h>
#include <Screen.h>
#include <String.h>
#include <private/interface/InterfacePrivate.h>
#include <algorithm>
#include <cmath>

namespace {
class ArrowButton : public BButton {
public:
	ArrowButton(bool next, BMessage* message)
		: BButton(next ? "Next screenshot" : "Previous screenshot", "", message), fNext(next)
	{
		SetToolTip(Name());
		float side = ceilf(be_plain_font->Size() * 2.65f);
		float height = ceilf(be_plain_font->Size() * 2.5f);
		SetExplicitMinSize(BSize(side, height));
		SetExplicitMaxSize(BSize(side, height));
	}
	void Draw(BRect update) override
	{
		BButton::Draw(update);
		BRect bounds = Bounds();
		float side = ceilf(be_plain_font->Size() * 1.55f);
		BRect icon(0, 0, side, side);
		icon.OffsetTo(floorf((bounds.Width() - side) / 2), floorf((bounds.Height() - side) / 2));
		if (Value() == B_CONTROL_ON) icon.OffsetBy(1, 1);
		be_control_look->DrawArrowShape(this, icon, update, ui_color(B_CONTROL_TEXT_COLOR),
			fNext ? BControlLook::B_RIGHT_ARROW : BControlLook::B_LEFT_ARROW, 0, B_NO_TINT);
	}
private:
	bool fNext;
};

BRect MonitorFrame(BWindow* parent)
{
	BRect frame;
	if (BPrivate::get_display_frame(parent->Frame(), false, frame) == B_OK && frame.IsValid())
		return frame;
	return BScreen(parent).Frame();
}
}

class Picture : public BView {
public:
	Picture(const Listing& app)
		: BView("Full screen screenshot", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE), fApp(app)
	{
		SetViewColor(12, 12, 14);
	}

	void LoadShot(int shot)
	{
		fBitmap.reset(BTranslationUtils::GetBitmap('JPEG', fApp.resource * 10 + shot));
		Invalidate();
	}

	void Draw(BRect) override
	{
		if (!fBitmap) return;
		BRect src = fBitmap->Bounds();
		float scale = std::min((Bounds().Width() + 1) / (src.Width() + 1),
			(Bounds().Height() + 1) / (src.Height() + 1));
		float width = roundf((src.Width() + 1) * scale);
		float height = roundf((src.Height() + 1) * scale);
		BPoint pos(roundf((Bounds().Width() + 1 - width) / 2), roundf((Bounds().Height() + 1 - height) / 2));
		BRect dest(pos.x, pos.y, pos.x + width - 1, pos.y + height - 1);
		SetDrawingMode(B_OP_ALPHA);
		DrawBitmap(fBitmap.get(), src, dest, B_FILTER_BITMAP_BILINEAR);
		SetDrawingMode(B_OP_COPY);
	}
private:
	const Listing& fApp;
	std::unique_ptr<BBitmap> fBitmap;
};

class GalleryWindow : public BWindow {
public:
	GalleryWindow(const Listing& app, int shot, BWindow* parent)
		: BWindow(MonitorFrame(parent), app.name, B_NO_BORDER_WINDOW_LOOK,
			B_MODAL_APP_WINDOW_FEEL, B_NOT_RESIZABLE | B_NOT_MOVABLE | B_NOT_ZOOMABLE),
		  fParent(parent), fApp(app), fShot(shot)
	{
		BString title(app.name);
		SetTitle(title.Append(" — Screenshots").String());
		fPicture = new Picture(fApp);
		fPicture->MoveTo(0, 0);
		fPicture->ResizeTo(Bounds().Width(), Bounds().Height());
		fPicture->SetResizingMode(B_FOLLOW_ALL);
		AddChild(fPicture);
		fControls = new BGroupView("Gallery controls", B_HORIZONTAL, B_USE_HALF_ITEM_SPACING);
		fCaption = new BStringView("Caption", "");
		BLayoutBuilder::Group<>(fControls).SetInsets(B_USE_HALF_ITEM_SPACING)
			.Add(new ArrowButton(false, new BMessage('prev')))
			.Add(fCaption)
			.Add(new ArrowButton(true, new BMessage('next')))
			.Add(new BButton("Close", new BMessage(B_QUIT_REQUESTED)));
		fPicture->AddChild(fControls);
		AddShortcut(B_LEFT_ARROW, B_NO_COMMAND_KEY, new BMessage('prev'));
		AddShortcut(B_RIGHT_ARROW, B_NO_COMMAND_KEY, new BMessage('next'));
		AddShortcut(B_ESCAPE, B_NO_COMMAND_KEY, new BMessage(B_QUIT_REQUESTED));
		Update();
		SetPulseRate(250000);
		fPicture->SetFlags(fPicture->Flags() | B_PULSE_NEEDED);
	}

	void DispatchMessage(BMessage* message, BHandler* handler) override
	{
		if (message->what == B_MOUSE_MOVED || message->what == B_KEY_DOWN) Reveal();
		if (message->what == B_PULSE && !fControls->IsHidden()
			&& system_time() - fLastInput > 2500000) {
			BPoint mouse;
			uint32 buttons;
			fControls->GetMouse(&mouse, &buttons, false);
			if (!fControls->Bounds().Contains(mouse)) fControls->Hide();
		}
		BWindow::DispatchMessage(message, handler);
	}

	void MessageReceived(BMessage* message) override
	{
		int count = fApp.ShotCount();
		switch (message->what) {
			case 'prev': fShot = (fShot + count - 1) % count; break;
			case 'next': fShot = (fShot + 1) % count; break;
			default: BWindow::MessageReceived(message); return;
		}
		Update();
	}

	bool QuitRequested() override
	{
		BMessage closed(kGalleryClosed);
		closed.AddString("id", fApp.id);
		closed.AddInt32("shot", fShot);
		fParent.SendMessage(&closed);
		return true;
	}
private:
	void Reveal()
	{
		fLastInput = system_time();
		if (fControls->IsHidden()) fControls->Show();
	}
	void Update()
	{
		fPicture->LoadShot(fShot);
		BString caption;
		caption.SetToFormat("%d of %d   ·   %s", fShot + 1, fApp.ShotCount(), fApp.Caption(fShot));
		fCaption->SetText(caption);
		BSize size = fControls->GroupLayout()->PreferredSize();
		fControls->ResizeTo(size.width, size.height);
		fControls->MoveTo(floorf((Bounds().Width() - fControls->Bounds().Width()) / 2),
			Bounds().Height() - fControls->Bounds().Height() - 12);
		Reveal();
	}
	BMessenger fParent;
	Listing fApp;
	int fShot;
	bigtime_t fLastInput;
	Picture* fPicture;
	BGroupView* fControls;
	BStringView* fCaption;
};

void ShowGallery(const Listing& app, int shot, BWindow* parent)
{
	(new GalleryWindow(app, shot, parent))->Show();
}
