#include "Artwork.h"
#include <Button.h>
#include <Cursor.h>
#include <GradientLinear.h>
#include <LayoutBuilder.h>
#include <Screen.h>
#include <String.h>
#include <StringView.h>
#include <algorithm>
#include <cmath>

Picture::Picture(const char* name, const BBitmap* bitmap, int app, float minHeight,
	bool icon, uint32 click)
	: BView(name, B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE), fBitmap(bitmap),
	fApp(app), fIcon(icon), fClick(click)
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	SetExplicitMinSize(BSize(icon ? minHeight : 60, minHeight));
	if (icon) SetExplicitMaxSize(BSize(minHeight, minHeight));
	SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_USE_FULL_HEIGHT));
}

void Picture::SetBitmap(const BBitmap* bitmap)
{
	fBitmap = bitmap;
	Invalidate();
}

void Picture::Draw(BRect)
{
	BRect box = Bounds();
	if (!fIcon) {
		// Keep the store artwork independent of the desktop's control colors.
		BGradientLinear backdrop(box.LeftTop(), box.RightBottom());
		backdrop.AddColor(fApp == 0 ? rgb_color{252, 222, 182, 255} : rgb_color{218, 208, 237, 255}, 0);
		backdrop.AddColor(fApp == 0 ? rgb_color{214, 143, 107, 255} : rgb_color{150, 151, 195, 255}, 255);
		FillRoundRect(box, 6, 6, backdrop);
		float inset = std::max(8.f, std::min(24.f, box.Height() * 0.075f));
		box.InsetBy(inset, inset);
	}
	if (!fBitmap) {
		SetHighUIColor(B_PANEL_TEXT_COLOR);
		DrawString("Preview unavailable", BPoint(12, Bounds().Height() / 2));
		return;
	}
	BRect src = fBitmap->Bounds();
	float scale = std::min((box.Width() + 1) / (src.Width() + 1),
		(box.Height() + 1) / (src.Height() + 1));
	float width = roundf((src.Width() + 1) * scale);
	float height = roundf((src.Height() + 1) * scale);
	BPoint pos(roundf((Bounds().Width() + 1 - width) / 2), roundf((Bounds().Height() + 1 - height) / 2));
	BRect dest(pos.x, pos.y, pos.x + width - 1, pos.y + height - 1);
	if (!fIcon) {
		SetDrawingMode(B_OP_ALPHA);
		for (int i = 4; i > 0; i--) {
			BRect shadow(dest);
			shadow.InsetBy(-i, -i);
			shadow.OffsetBy(0, 2);
			SetHighColor(28, 29, 40, 18);
			FillRoundRect(shadow, 3, 3);
		}
	}
	SetDrawingMode(B_OP_ALPHA);
	DrawBitmap(fBitmap, src, dest, B_FILTER_BITMAP_BILINEAR);
	SetDrawingMode(B_OP_COPY);
}

void Picture::MouseDown(BPoint)
{
	if (fClick) {
		BMessage action(fClick);
		action.AddInt32("app", fApp);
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
	GalleryWindow(const Artwork& art, int app, int shot, BRect parent)
		: BWindow(parent, kCatalog[app].name, B_DOCUMENT_WINDOW, B_AUTO_UPDATE_SIZE_LIMITS),
		fArt(art), fApp(app), fShot(shot)
	{
		BString title(kCatalog[app].name);
		SetTitle(title.Append(" — Screenshots").String());
		fPicture = new Picture("Screenshot", nullptr, app, 120);
		fCaption = new BStringView("Caption", "");
		BLayoutBuilder::Group<>(this, B_VERTICAL)
			.SetInsets(B_USE_WINDOW_SPACING)
			.Add(fPicture, 1)
			.AddGroup(B_HORIZONTAL)
				.Add(fCaption).AddGlue()
				.Add(new BButton("Previous", new BMessage('prev')))
				.Add(new BButton("Next", new BMessage('next')))
				.Add(new BButton("Close", new BMessage(B_QUIT_REQUESTED)));
		AddShortcut(B_LEFT_ARROW, B_NO_COMMAND_KEY, new BMessage('prev'));
		AddShortcut(B_RIGHT_ARROW, B_NO_COMMAND_KEY, new BMessage('next'));
		AddShortcut(B_ESCAPE, B_NO_COMMAND_KEY, new BMessage(B_QUIT_REQUESTED));
		BRect screen = BScreen(this).Frame();
		ResizeTo(std::min(1140.f, screen.Width() * 0.86f), std::min(760.f, screen.Height() * 0.82f));
		MoveTo(parent.left + (parent.Width() - Bounds().Width()) / 2,
			parent.top + (parent.Height() - Bounds().Height()) / 2);
		MoveOnScreen();
		Update();
	}

	void MessageReceived(BMessage* message) override
	{
		switch (message->what) {
			case 'prev': fShot = (fShot + kShots - 1) % kShots; break;
			case 'next': fShot = (fShot + 1) % kShots; break;
			default: BWindow::MessageReceived(message); return;
		}
		Update();
	}
private:
	void Update()
	{
		fPicture->SetBitmap(fArt.shots[fApp][fShot].get());
		BString caption;
		caption.SetToFormat("%d of %d   ·   %s", fShot + 1, kShots, kCatalog[fApp].captions[fShot]);
		fCaption->SetText(caption);
	}
	const Artwork& fArt;
	int fApp, fShot;
	Picture* fPicture;
	BStringView* fCaption;
};

void ShowGallery(const Artwork& art, int app, int shot, BRect parent)
{
	(new GalleryWindow(art, app, shot, parent))->Show();
}
