#include "Artwork.h"

#include <ControlLook.h>
#include <Cursor.h>
#include <GradientLinear.h>
#include <LayoutBuilder.h>
#include <Screen.h>
#include <String.h>
#include <private/interface/InterfacePrivate.h>
#include <algorithm>
#include <cmath>

namespace {
rgb_color CardColor(int app, float strength)
{
	const uint32 color = kCatalog[app].accent;
	rgb_color base = ui_color(B_PANEL_BACKGROUND_COLOR);
	// Mix with the current panel so native label and button contrast follows the theme.
	if (base.Brightness() < 120) strength *= .52f;
	auto mix = [strength](uint8 panel, uint8 tint) -> uint8 {
		return lroundf(panel + (tint - panel) * strength);
	};
	rgb_color accent = {uint8(color >> 16), uint8(color >> 8), uint8(color), 255};
	return {mix(base.red, accent.red), mix(base.green, accent.green), mix(base.blue, accent.blue), 255};
}

void PaintGradient(BView* view, BRect bounds, int app)
{
	BGradientLinear gradient(bounds.LeftTop(), bounds.LeftBottom());
	gradient.AddColor(CardColor(app, .95f), 0);
	gradient.AddColor(CardColor(app, .32f), 235);
	gradient.AddColor(CardColor(app, .32f), 255);
	view->FillRoundRect(bounds, 7, 7, gradient);
}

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

AppCard::AppCard(int app)
	: BGroupView(kCatalog[app].name, B_VERTICAL, B_USE_HALF_ITEM_SPACING), fApp(app)
{
	SetFlags(Flags() | B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE);
	SetViewColor(CardColor(app, .32f));
}

void AppCard::Paint(BView* child) const
{
	BRect bounds = Bounds();
	bounds.OffsetBy(-child->Frame().left, -child->Frame().top);
	PaintGradient(child, bounds, fApp);
}

void AppCard::Draw(BRect)
{
	SetHighUIColor(B_PANEL_BACKGROUND_COLOR);
	FillRect(Bounds());
	PaintGradient(this, Bounds(), fApp);
}

void AppCard::MessageReceived(BMessage* message)
{
	BGroupView::MessageReceived(message);
	if (message->what == B_COLORS_UPDATED) {
		SetViewColor(CardColor(fApp, .32f));
		Invalidate();
	}
}

CardLabel::CardLabel(const char* text, const BFont& font) : BStringView(text, text)
{
	SetFont(&font);
	SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
}

void CardLabel::Draw(BRect update)
{
	if (auto* card = dynamic_cast<AppCard*>(Parent())) card->Paint(this);
	SetDrawingMode(B_OP_OVER);
	SetHighUIColor(B_PANEL_TEXT_COLOR);
	BStringView::Draw(update);
	SetDrawingMode(B_OP_COPY);
}

BButton* ShotButton(bool next, BMessage* action) { return new ArrowButton(next, action); }

Picture::Picture(const char* name, const BBitmap* bitmap, int app, float minHeight,
	PictureMode mode, uint32 click)
	: BView(name, B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE), fBitmap(bitmap),
	fApp(app), fMode(mode), fClick(click)
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	bool icon = mode == PictureMode::Icon;
	SetExplicitMinSize(BSize(icon ? minHeight : 60, minHeight));
	if (icon) SetExplicitMaxSize(BSize(minHeight, minHeight));
	SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_USE_FULL_HEIGHT));
}

void Picture::LoadShot(int shot)
{
	fOwned = Artwork::LoadShot(fApp, shot);
	fBitmap = fOwned.get();
	Invalidate();
}

void Picture::Draw(BRect)
{
	BRect box = Bounds();
	if (auto* card = dynamic_cast<AppCard*>(Parent()))
		card->Paint(this);
	else if (fMode == PictureMode::FullScreen) {
		SetHighColor(12, 12, 14);
		FillRect(box);
	} else if (fMode == PictureMode::Preview) {
		PaintGradient(this, box, fApp);
		box.InsetBy(10, 10);
	}
	if (!fBitmap) {
		SetHighUIColor(B_PANEL_TEXT_COLOR);
		BFont font(be_bold_font);
		font.SetSize(box.Height() * .46f);
		SetFont(&font);
		BString initial;
		kCatalog[fApp].name.CopyCharsInto(initial, 0, 1);
		DrawString(initial, BPoint((box.Width() - StringWidth(initial)) / 2, box.Height() * .67f));
		return;
	}
	BRect src = fBitmap->Bounds();
	float scale = std::min((box.Width() + 1) / (src.Width() + 1),
		(box.Height() + 1) / (src.Height() + 1));
	float width = roundf((src.Width() + 1) * scale);
	float height = roundf((src.Height() + 1) * scale);
	BPoint pos(roundf((Bounds().Width() + 1 - width) / 2), roundf((Bounds().Height() + 1 - height) / 2));
	BRect dest(pos.x, pos.y, pos.x + width - 1, pos.y + height - 1);
	SetDrawingMode(B_OP_ALPHA);
	DrawBitmap(fBitmap, src, dest, B_FILTER_BITMAP_BILINEAR);
	SetDrawingMode(B_OP_COPY);
}

void Picture::MouseDown(BPoint)
{
	if (fClick) {
		BMessage action(fClick);
		action.AddInt32("app", fApp);
		action.AddString("id", kCatalog[fApp].id);
		Window()->PostMessage(&action);
	}
}

void Picture::MouseMoved(BPoint point, uint32 transit, const BMessage* message)
{
	if (fClick && transit == B_ENTERED_VIEW) {
		BCursor link(B_CURSOR_ID_FOLLOW_LINK);
		SetViewCursor(&link);
	}
	BView::MouseMoved(point, transit, message);
}

class GalleryWindow : public BWindow {
public:
	GalleryWindow(int app, int shot, BWindow* parent)
		: BWindow(MonitorFrame(parent), kCatalog[app].name, B_NO_BORDER_WINDOW_LOOK,
			B_MODAL_APP_WINDOW_FEEL, B_NOT_RESIZABLE | B_NOT_MOVABLE | B_NOT_ZOOMABLE),
		  fParent(parent), fApp(app), fShot(shot)
	{
		BString title(kCatalog[app].name);
		SetTitle(title.Append(" — Screenshots").String());
		fPicture = new Picture("Full screen screenshot", nullptr, app, 1, PictureMode::FullScreen);
		fPicture->MoveTo(0, 0);
		fPicture->ResizeTo(Bounds().Width(), Bounds().Height());
		fPicture->SetResizingMode(B_FOLLOW_ALL);
		AddChild(fPicture);
		fControls = new BGroupView("Gallery controls", B_HORIZONTAL, B_USE_HALF_ITEM_SPACING);
		fCaption = new BStringView("Caption", "");
		BLayoutBuilder::Group<>(fControls).SetInsets(B_USE_HALF_ITEM_SPACING)
			.Add(ShotButton(false, new BMessage('prev')))
			.Add(fCaption)
			.Add(ShotButton(true, new BMessage('next')))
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
		int count = kCatalog[fApp].ShotCount();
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
		closed.AddInt32("app", fApp);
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
		caption.SetToFormat("%d of %d   ·   %s", fShot + 1, kCatalog[fApp].ShotCount(), kCatalog[fApp].Caption(fShot));
		fCaption->SetText(caption);
		BSize size = fControls->GroupLayout()->PreferredSize();
		fControls->ResizeTo(size.width, size.height);
		fControls->MoveTo(floorf((Bounds().Width() - fControls->Bounds().Width()) / 2),
			Bounds().Height() - fControls->Bounds().Height() - 12);
		Reveal();
	}
	BMessenger fParent;
	int fApp, fShot;
	bigtime_t fLastInput;
	Picture* fPicture;
	BGroupView* fControls;
	BStringView* fCaption;
};

void ShowGallery(int app, int shot, BWindow* parent)
{
	(new GalleryWindow(app, shot, parent))->Show();
}
