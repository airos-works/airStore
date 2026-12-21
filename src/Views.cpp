#include "Views.h"

#include "StoreData.h"

#include <Alignment.h>
#include <Application.h>
#include <Bitmap.h>
#include <Button.h>
#include <Catalog.h>
#include <ControlLook.h>
#include <GradientLinear.h>
#include <GridLayout.h>
#include <IconUtils.h>
#include <LayoutBuilder.h>
#include <LayoutUtils.h>
#include <MenuItem.h>
#include <MimeType.h>
#include <PopUpMenu.h>
#include <Resources.h>
#include <Screen.h>
#include <ScrollBar.h>
#include <SpaceLayoutItem.h>
#include <StringView.h>
#include <TranslationUtils.h>
#include <Window.h>

#include <map>

#include <math.h>
#include <string.h>


#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Views"


static const char* kEllipsis = B_UTF8_ELLIPSIS;


float
em()
{
	return be_plain_font->Size();
}


rgb_color
dim_text_color()
{
	return mix_color(ui_color(B_PANEL_TEXT_COLOR),
		ui_color(B_PANEL_BACKGROUND_COLOR), 100);
}


void
set_font_scale(BView* view, float scale, bool bold)
{
	BFont font(bold ? be_bold_font : be_plain_font);
	font.SetSize(roundf(font.Size() * scale));
	view->SetFont(&font);
}


static float
line_height(const BFont& font)
{
	font_height height;
	font.GetHeight(&height);
	return ceilf(height.ascent + height.descent + height.leading);
}


static void
wrap_text(const BFont& font, const BString& text, float width,
	BString* lines, int32& count)
{
	// Greedy word wrap into at most "count" lines; the last one is
	// truncated. Returns the number of lines used in "count".
	int32 maxLines = count;
	count = 0;
	BString rest(text);
	while (count < maxLines && !rest.IsEmpty()) {
		if (count == maxLines - 1 || font.StringWidth(rest) <= width) {
			lines[count] = rest;
			font.TruncateString(&lines[count], B_TRUNCATE_END, width);
			count++;
			break;
		}
		int32 breakAt = -1;
		for (int32 i = 0; i < rest.Length(); i++) {
			if (rest[i] != ' ')
				continue;
			BString head;
			rest.CopyInto(head, 0, i);
			if (font.StringWidth(head) > width)
				break;
			breakAt = i;
		}
		if (breakAt < 0) {
			lines[count] = rest;
			font.TruncateString(&lines[count], B_TRUNCATE_END, width);
			count++;
			break;
		}
		rest.CopyInto(lines[count++], 0, breakAt);
		rest.Remove(0, breakAt + 1);
	}
	if (count == 0) {
		lines[0] = "";
		count = 1;
	}
}


static void
post_show_app(BView* view, const char* id)
{
	if (view->Window() == NULL)
		return;
	BMessage message(kMsgShowApp);
	message.AddString("id", id);
	view->Window()->PostMessage(&message);
}


// #pragma mark - icons


static std::map<BString, BBitmap*> sIcons;


BBitmap*
app_icon_bitmap(const char* id, int32 pixels)
{
	BString key;
	key.SetToFormat("%s@%" B_PRId32, id, pixels);
	std::map<BString, BBitmap*>::iterator found = sIcons.find(key);
	if (found != sIcons.end())
		return found->second;

	BBitmap* bitmap = new BBitmap(BRect(0, 0, pixels - 1, pixels - 1),
		B_RGBA32);
	memset(bitmap->Bits(), 0, bitmap->BitsLength());

	status_t status = B_ERROR;
	const Listing* app = find_app(id);
	size_t size = 0;
	const void* data = be_app->AppResources()->LoadResource('VICN', id, &size);
	if (data != NULL)
		status = BIconUtils::GetVectorIcon((const uint8*)data, size, bitmap);
	else if (app && app->id == "weather") {
		BBitmap* png = BTranslationUtils::GetBitmap('PNG ', 100);
		if (png != NULL) {
			delete bitmap;
			bitmap = png;
			status = B_OK;
		}
	}
	if (status != B_OK) {
		BMimeType type("application/x-vnd.Be-elfexecutable");
		uint8* vectorData = NULL;
		size_t vectorSize = 0;
		if (type.GetIcon(&vectorData, &vectorSize) == B_OK) {
			BIconUtils::GetVectorIcon(vectorData, vectorSize, bitmap);
			delete[] vectorData;
		}
	}

	sIcons[key] = bitmap;
	return bitmap;
}


void
flush_icon_cache()
{
	for (std::map<BString, BBitmap*>::iterator it = sIcons.begin();
			it != sIcons.end(); it++) {
		delete it->second;
	}
	sIcons.clear();
}


void
draw_app_icon(BView* view, const char* id, BRect frame)
{
	// Rendered at the display's density and drawn one to one, so the
	// vector icons stay sharp at 125, 150 or 175 percent.
	float scale = 1.0f;
	if (view->Window() != NULL) {
		BScreen screen(view->Window());
		scale = screen.DeviceScale();
		if (scale <= 0)
			scale = 1.0f;
	}
	int32 pixels = (int32)roundf((frame.Width() + 1) * scale);
	BBitmap* bitmap = app_icon_bitmap(id, pixels);

	BRect destination(frame.left, frame.top,
		frame.left + pixels / scale - 1, frame.top + pixels / scale - 1);
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	view->DrawBitmap(bitmap, bitmap->Bounds(), destination,
		bitmap->Bounds().IntegerWidth() + 1 != pixels ? B_FILTER_BITMAP_BILINEAR
			: scale != 1.0f ? B_DEVICE_PIXEL_BITMAP : 0);
	view->PopState();
}


// #pragma mark - AppObserver


static std::vector<AppObserver*> sObservers;


AppObserver::AppObserver(const char* id)
	:
	fObservedId(id),
	fObserving(false)
{
}


AppObserver::~AppObserver()
{
	StopObserving();
}


void
AppObserver::StartObserving()
{
	if (!fObserving) {
		sObservers.push_back(this);
		fObserving = true;
	}
}


void
AppObserver::StopObserving()
{
	if (!fObserving)
		return;
	for (size_t i = 0; i < sObservers.size(); i++) {
		if (sObservers[i] == this) {
			sObservers.erase(sObservers.begin() + i);
			break;
		}
	}
	fObserving = false;
}


void
notify_app_changed(const char* id)
{
	// Copy first: an observer may stop observing while it updates.
	std::vector<AppObserver*> observers = sObservers;
	for (AppObserver* observer : observers) {
		if (id == NULL || strcmp(observer->ObservedId(), id) == 0)
			observer->AppChanged();
	}
}


// #pragma mark - ScrollableGroupView


ScrollableGroupView::ScrollableGroupView()
	:
	BGroupView(B_VERTICAL, B_USE_DEFAULT_SPACING)
{
	GroupLayout()->SetInsets(B_USE_WINDOW_SPACING);
	GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
}


BSize
ScrollableGroupView::MinSize()
{
	BSize size = BGroupView::MinSize();
	return BSize(size.width, 6 * em());
}


void
ScrollableGroupView::DoLayout()
{
	BGroupView::DoLayout();

	BScrollBar* scrollBar = ScrollBar(B_VERTICAL);
	if (scrollBar == NULL)
		return;

	// The minimum size is not reliable with height-for-width children,
	// so measure where the last item really ended up.
	float layoutHeight = GroupLayout()->LayoutArea().Height();
	BLayoutItem* lastItem
		= GroupLayout()->ItemAt(GroupLayout()->CountItems() - 1);
	if (lastItem != NULL) {
		float left, top, right, bottom;
		GroupLayout()->GetInsets(&left, &top, &right, &bottom);
		layoutHeight = lastItem->Frame().bottom + bottom;
	}

	float viewHeight = Bounds().Height();
	scrollBar->SetRange(0, std::max(0.0f, layoutHeight - viewHeight));
	scrollBar->SetProportion(layoutHeight > 0
		? std::min(1.0f, viewHeight / layoutHeight) : 1.0f);
	float step = 3 * em();
	scrollBar->SetSteps(step, std::max(step, viewHeight - step));
}


void
ScrollableGroupView::AddContent(BView* view)
{
	GroupLayout()->AddView(GroupLayout()->CountItems() - 1, view);
}


void
ScrollableGroupView::AddContent(BLayoutItem* item)
{
	GroupLayout()->AddItem(GroupLayout()->CountItems() - 1, item);
}


void
ScrollableGroupView::RemoveContent()
{
	while (GroupLayout()->CountItems() > 1) {
		BLayoutItem* item = GroupLayout()->RemoveItem((int32)0);
		BView* view = item->View();
		if (view != NULL) {
			// A view with its own layout is represented by that layout,
			// which the view deletes.
			if (item != view->GetLayout())
				delete item;
			delete view;
		} else
			delete item;
	}
}


// #pragma mark - IconView


IconView::IconView(const char* id, float size, bool clickable)
	:
	BView("icon", B_WILL_DRAW),
	fId(id),
	fSize(roundf(size)),
	fClickable(clickable)
{
}


void
IconView::AttachedToWindow()
{
	BView::AttachedToWindow();
	AdoptParentColors();
}


void
IconView::Draw(BRect updateRect)
{
	draw_app_icon(this, fId, Bounds());
}


void
IconView::MouseDown(BPoint where)
{
	int32 buttons = 0;
	Window()->CurrentMessage()->FindInt32("buttons", &buttons);
	if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
		show_app_context_menu(this, fId, ConvertToScreen(where));
		return;
	}
	if (fClickable)
		post_show_app(this, fId);
}


BSize
IconView::MinSize()
{
	return BSize(fSize - 1, fSize - 1);
}


BSize
IconView::MaxSize()
{
	return MinSize();
}


BSize
IconView::PreferredSize()
{
	return MinSize();
}


// #pragma mark - ProgressBar


ProgressBar::ProgressBar()
	:
	BView("progress", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE),
	fValue(0)
{
}


void
ProgressBar::SetValue(float value)
{
	value = std::max(0.0f, std::min(1.0f, value));
	if (value == fValue)
		return;
	fValue = value;
	Invalidate();
}


void
ProgressBar::AttachedToWindow()
{
	BView::AttachedToWindow();
	AdoptParentColors();
}


void
ProgressBar::Draw(BRect updateRect)
{
	BRect rect = Bounds();
	be_control_look->DrawStatusBar(this, rect, updateRect, ViewColor(),
		ui_color(B_STATUS_BAR_COLOR), rect.left + rect.Width() * fValue);
}


BSize
ProgressBar::MinSize()
{
	return BLayoutUtils::ComposeSize(ExplicitMinSize(),
		BSize(roundf(4 * em()), roundf(em() * 0.75f)));
}


BSize
ProgressBar::MaxSize()
{
	return BLayoutUtils::ComposeSize(ExplicitMaxSize(),
		BSize(B_SIZE_UNLIMITED, roundf(em() * 0.75f)));
}


// #pragma mark - ActionView


static BMessage*
app_message(uint32 what, const char* id)
{
	BMessage* message = new BMessage(what);
	message->AddString("id", id);
	return message;
}


static void
set_visible(BView* view, bool visible)
{
	if (view == NULL)
		return;
	if (visible && view->IsHidden(view))
		view->Show();
	else if (!visible && !view->IsHidden(view))
		view->Hide();
}


ActionView::ActionView(const char* id, bool withRemove, bool stacked)
	:
	BGroupView("actions", B_HORIZONTAL, 0),
	fId(id),
	fRemove(NULL)
{
	fPrimary = new BButton("primary", B_TRANSLATE("Install"),
		app_message(kMsgInstall, id));
	fBar = new ProgressBar();
	fStop = new BButton("stop", B_TRANSLATE("Stop"),
		app_message(kMsgStop, id));
	if (withRemove) {
		fRemove = new BButton("remove", B_TRANSLATE("Remove…"),
			app_message(kMsgRemove, id));
	}

	// Keep the same width whatever the state, so rows don't jump about
	// while a download runs: Stop takes the primary button's place, and the
	// progress bar the place beside it, where Remove is otherwise. Stacked,
	// the bar sits above Stop and leaves a narrow card's width to the text.
	BString removing(B_TRANSLATE("Removing"));
	removing << kEllipsis;
	const char* labels[] = {
		B_TRANSLATE("Install"), B_TRANSLATE("Open"), B_TRANSLATE("Update"),
		B_TRANSLATE("Checking…"), B_TRANSLATE("Try again"), B_TRANSLATE("Installed"), removing.String()
	};
	float primaryWidth = fStop->PreferredSize().width;
	for (const char* label : labels) {
		fPrimary->SetLabel(label);
		primaryWidth = std::max(primaryWidth, fPrimary->PreferredSize().width);
	}
	fPrimary->SetLabel(B_TRANSLATE("Install"));
	fPrimary->SetExplicitMinSize(BSize(primaryWidth, B_SIZE_UNSET));
	fPrimary->SetExplicitMaxSize(BSize(primaryWidth, B_SIZE_UNSET));

	fStop->SetExplicitMinSize(BSize(primaryWidth, B_SIZE_UNSET));
	fStop->SetExplicitMaxSize(BSize(primaryWidth, B_SIZE_UNSET));

	float barWidth = stacked ? primaryWidth : roundf(4 * em());
	if (fRemove != NULL)
		barWidth = std::max(barWidth, fRemove->PreferredSize().width);
	fBar->SetExplicitMinSize(BSize(barWidth, B_SIZE_UNSET));
	fBar->SetExplicitMaxSize(BSize(barWidth, B_SIZE_UNSET));

	// The glue sits outside the spaced group. Inside it, the glue would take
	// one more spacing and push the last button out of the fixed width.
	BGroupView* buttons = new BGroupView(stacked ? B_VERTICAL : B_HORIZONTAL,
		B_USE_HALF_ITEM_SPACING);
	if (fRemove != NULL)
		buttons->AddChild(fRemove);
	buttons->AddChild(fPrimary);
	buttons->AddChild(fBar);
	buttons->AddChild(fStop);
	GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
	GroupLayout()->AddView(buttons);

	float width = primaryWidth;
	if (!stacked) {
		// A BSize width is one less than the pixels it covers.
		width += barWidth + 1
			+ BControlLook::ComposeSpacing(B_USE_HALF_ITEM_SPACING);
	}
	SetExplicitMinSize(BSize(width, B_SIZE_UNSET));
	SetExplicitMaxSize(BSize(width, B_SIZE_UNSET));

	fBar->Hide();
	fStop->Hide();
}


void
ActionView::Refresh()
{
	const AppStatus& status = the_store().Status(fId);
	bool working = status.job == kWaiting || status.job == kDownloading
		|| status.job == kInstalling;

	set_visible(fPrimary, !working);
	set_visible(fBar, working);
	set_visible(fStop, working);
	set_visible(fRemove, !working && status.job != kRemoving
		&& status.state != kAvailable);

	if (working) {
		fBar->SetValue(status.percent / 100.0f);
		fStop->SetEnabled(status.job != kInstalling && !status.canceling);
		return;
	}

	uint32 what = kMsgInstall;
	BString label(B_TRANSLATE("Install"));
	if (!the_store().Scanned()) {
		label = the_store().Checking() ? B_TRANSLATE("Checking…") : B_TRANSLATE("Unknown");
	} else if (status.job == kRemoving) {
		label = B_TRANSLATE("Removing");
		label << kEllipsis;
		what = kMsgRemove;
	} else if (status.job == kFailed) {
		label = B_TRANSLATE("Try again");
		what = status.jobIsUpdate ? kMsgUpdate : kMsgInstall;
	} else if (status.state == kInstalled) {
		label = status.launchPath.IsEmpty() ? B_TRANSLATE("Installed") : B_TRANSLATE("Open");
		what = kMsgOpen;
	} else if (status.state == kUpdatable) {
		label = B_TRANSLATE("Update");
		what = kMsgUpdate;
	}

	if (label != fPrimary->Label())
		fPrimary->SetLabel(label);
	if (fPrimary->Message() == NULL || fPrimary->Message()->what != what)
		fPrimary->SetMessage(app_message(what, fId));
	fPrimary->SetEnabled(!the_store().IsBusy(fId)
		&& (what != kMsgOpen || !status.launchPath.IsEmpty()));
	if (fRemove)
		fRemove->SetEnabled(the_store().CanRemove(fId));
}


BString
status_text(const char* id, status_form form)
{
	const Listing* app = find_app(id);
	if (app == NULL)
		return BString();
	const AppStatus& status = the_store().Status(id);
	BString text;
	switch (status.job) {
		case kWaiting:
			text = B_TRANSLATE("Waiting to download");
			text << kEllipsis;
			return text;
		case kDownloading:
			if (status.canceling)
				return B_TRANSLATE("Stopping…");
			text << B_TRANSLATE("Downloading") << " " << status.percent << "%";
			return text;
		case kInstalling:
			text = status.jobIsUpdate ? B_TRANSLATE("Updating")
				: B_TRANSLATE("Installing");
			text << kEllipsis;
			return text;
		case kRemoving:
			text = B_TRANSLATE("Removing");
			text << kEllipsis;
			return text;
		case kFailed:
			return B_TRANSLATE("Package operation failed");
		default:
			break;
	}

	if (status.state == kUpdatable && form == kStatusCard)
		return B_TRANSLATE("Update available");
	if (status.state == kInstalled && form == kStatusCard)
		return B_TRANSLATE("Installed");
	if (status.state == kUpdatable) {
		text = B_TRANSLATE("Version %new% is available (you have %old%)");
		text.ReplaceFirst("%new%", app->version);
		text.ReplaceFirst("%old%", status.installedVersion);
		if (form == kStatusUpdateList)
			text << " · " << format_size(app->bytes);
		return text;
	}
	if (status.state == kInstalled) {
		text = form == kStatusUpdateList ? B_TRANSLATE("Up to date: version %version%")
			: B_TRANSLATE("Installed: version %version%");
		text.ReplaceFirst("%version%", status.installedVersion);
		return text;
	}
	text << app->category << " · " << format_size(app->bytes);
	return text;
}


// #pragma mark - AppTile


class AppTile::TextBlock : public BView {
public:
	TextBlock(AppTile* tile, const char* id, tile_style style)
		:
		BView(find_app(id)->name, B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE | B_NAVIGABLE),
		fTile(tile),
		fId(id),
		fStyle(style)
	{
	}

	void SetStatus(const BString& status)
	{
		if (status == fStatus)
			return;
		fStatus = status;
		const Listing* app = find_app(fId);
		if (app) {
			BString tip(app->name);
			tip << "\n" << app->tagline << "\n" << status;
			SetToolTip(tip);
		}
		Invalidate();
	}

	virtual void AttachedToWindow()
	{
		BView::AttachedToWindow();
		AdoptParentColors();
	}

	virtual BSize MinSize()
	{
		return BSize(8 * em(), _Height());
	}

	virtual BSize PreferredSize()
	{
		return BSize(20 * em(), _Height());
	}

	virtual BSize MaxSize()
	{
		return BSize(B_SIZE_UNLIMITED, _Height());
	}

	virtual void Draw(BRect updateRect)
	{
		const Listing* app = find_app(fId);
		if (app == NULL)
			return;

		BRect bounds = Bounds();
		BFont bold(be_bold_font);
		BFont plain(be_plain_font);
		BFont small(be_plain_font);
		small.SetSize(roundf(plain.Size() * 0.9f));
		font_height boldHeight, plainHeight, smallHeight;
		bold.GetHeight(&boldHeight);
		plain.GetHeight(&plainHeight);
		small.GetHeight(&smallHeight);

		float y = bounds.top + ceilf(boldHeight.ascent);
		BString name(app->name);
		bold.TruncateString(&name, B_TRUNCATE_END, bounds.Width());
		SetFont(&bold);
		SetHighUIColor(B_PANEL_TEXT_COLOR);
		DrawString(name, BPoint(bounds.left, y));
		if (IsFocus() && Window()->IsActive()) {
			SetHighUIColor(B_KEYBOARD_NAVIGATION_COLOR);
			float width = bold.StringWidth(name);
			StrokeLine(BPoint(bounds.left, y + 2),
				BPoint(bounds.left + width, y + 2));
			SetHighUIColor(B_PANEL_TEXT_COLOR);
		}

		y += ceilf(boldHeight.descent + boldHeight.leading
			+ plainHeight.ascent);
		BString summary(fStyle == kTileUpdate ? app->releaseNote : app->tagline);
		SetFont(&plain);
		BString lines[2];
		int32 lineCount = fStyle == kTileCard ? 2 : 1;
		wrap_text(plain, summary, bounds.Width(), lines, lineCount);
		for (int32 i = 0; i < lineCount; i++) {
			if (i > 0) {
				y += line_height(plain);
			}
			DrawString(lines[i], BPoint(bounds.left, y));
		}

		y += ceilf(plainHeight.descent + plainHeight.leading
			+ smallHeight.ascent) + 1;
		BString status(fStatus);
		if (fStyle == kTileCard && small.StringWidth(status) > bounds.Width()
			&& the_store().Status(fId).state == kAvailable
			&& the_store().Status(fId).job == kNoJob)
			status = format_size(app->bytes);
		small.TruncateString(&status, B_TRUNCATE_END, bounds.Width());
		SetFont(&small);
		bool failed = the_store().Status(fId).job == kFailed;
		SetHighColor(failed ? ui_color(B_FAILURE_COLOR) : dim_text_color());
		DrawString(status, BPoint(bounds.left, y));
	}

	virtual void MouseDown(BPoint where)
	{
		int32 buttons = 0;
		Window()->CurrentMessage()->FindInt32("buttons", &buttons);
		if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
			fTile->ShowContextMenu(ConvertToScreen(where));
			return;
		}
		post_show_app(this, fId);
	}

	virtual void KeyDown(const char* bytes, int32 count)
	{
		if (count == 1 && (bytes[0] == B_ENTER || bytes[0] == B_SPACE)) {
			post_show_app(this, fId);
			return;
		}
		BView::KeyDown(bytes, count);
	}

	virtual void MakeFocus(bool focus)
	{
		BView::MakeFocus(focus);
		Invalidate();
		if (focus)
			ScrollIntoView();
	}

private:
	void ScrollIntoView()
	{
		// Keep the focused tile visible when Tab moves through the page.
		BView* page = fTile->Parent();
		while (page != NULL
			&& dynamic_cast<ScrollableGroupView*>(page) == NULL) {
			page = page->Parent();
		}
		if (page == NULL)
			return;
		BRect frame = fTile->ConvertToParent(fTile->Bounds());
		BView* parent = fTile->Parent();
		while (parent != NULL && parent != page) {
			frame = parent->ConvertToParent(frame);
			parent = parent->Parent();
		}
		BRect visible = page->Bounds();
		if (frame.top < visible.top)
			page->ScrollTo(0, std::max(0.0f, frame.top - em()));
		else if (frame.bottom > visible.bottom)
			page->ScrollBy(0, frame.bottom - visible.bottom + em());
	}

	float _Height()
	{
		BFont small(be_plain_font);
		small.SetSize(roundf(small.Size() * 0.9f));
		return line_height(*be_bold_font) + line_height(*be_plain_font)
				* (fStyle == kTileCard ? 2 : 1)
			+ line_height(small) + 1;
	}

	AppTile*	fTile;
	BString		fId;
	tile_style	fStyle;
	BString		fStatus;
};


AppTile::AppTile(const char* id, tile_style style)
	:
	BGroupView("tile", B_HORIZONTAL, B_USE_DEFAULT_SPACING),
	AppObserver(id),
	fId(id),
	fStyle(style)
{
	SetFlags(Flags() | B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE);
	float inset = roundf(em() * 0.75f);
	GroupLayout()->SetInsets(inset, inset, inset, inset);

	float iconSize = roundf(em() * (style == kTileCard ? 3.5f : 3.0f));
	fText = new TextBlock(this, id, style);
	fAction = new ActionView(id, style == kTileInstalled,
		style == kTileCard);
	fAction->SetExplicitAlignment(BAlignment(B_ALIGN_RIGHT,
		B_ALIGN_VERTICAL_CENTER));

	BLayoutBuilder::Group<>(this)
		.Add(new IconView(id, iconSize))
		.Add(fText, 1)
		.Add(fAction);
}


void
AppTile::AttachedToWindow()
{
	BGroupView::AttachedToWindow();
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	StartObserving();
	AppChanged();
}


void
AppTile::DetachedFromWindow()
{
	StopObserving();
	BGroupView::DetachedFromWindow();
}


void
AppTile::Draw(BRect updateRect)
{
	rgb_color line = mix_color(ui_color(B_PANEL_BACKGROUND_COLOR),
		ui_color(B_PANEL_TEXT_COLOR), 48);
	SetHighColor(line);
	BRect bounds = Bounds();
	if (fStyle == kTileCard) {
		float radius = roundf(em() * 0.5f);
		StrokeRoundRect(bounds, radius, radius);
	} else
		StrokeLine(bounds.LeftBottom(), bounds.RightBottom());
}


void
AppTile::AppChanged()
{
	fText->SetStatus(status_text(fId, fStyle == kTileUpdate
		? kStatusUpdateList : fStyle == kTileCard ? kStatusCard : kStatusDetail));
	fAction->Refresh();
}


void
AppTile::ShowContextMenu(BPoint screenWhere)
{
	show_app_context_menu(this, fId, screenWhere);
}


void
show_app_context_menu(BView* view, const char* id, BPoint screenWhere)
{
	const AppStatus& status = the_store().Status(id);
	BPopUpMenu* menu = new BPopUpMenu("app", false, false);
	menu->SetAsyncAutoDestruct(true);

	BString details(B_TRANSLATE("Show details"));
	menu->AddItem(new BMenuItem(details, app_message(kMsgShowApp, id)));
	menu->AddSeparatorItem();

	bool busy = the_store().IsBusy(id);
	if (status.job == kWaiting || (status.job == kDownloading && !status.canceling)) {
		menu->AddItem(new BMenuItem(B_TRANSLATE("Stop download"),
			app_message(kMsgStop, id)));
	} else if (!busy && status.state == kAvailable) {
		menu->AddItem(new BMenuItem(B_TRANSLATE("Install"),
			app_message(kMsgInstall, id)));
	} else if (!busy) {
		if (!status.launchPath.IsEmpty())
			menu->AddItem(new BMenuItem(B_TRANSLATE("Open"),
				app_message(kMsgOpen, id)));
		if (status.state == kUpdatable) {
			menu->AddItem(new BMenuItem(B_TRANSLATE("Update"),
				app_message(kMsgUpdate, id)));
		}
		if (the_store().CanRemove(id)) {
			menu->AddSeparatorItem();
			menu->AddItem(new BMenuItem(B_TRANSLATE("Remove…"),
				app_message(kMsgRemove, id)));
		}
	}

	menu->SetTargetForItems(view->Window());
	menu->Go(screenWhere, true, false, true);
}


// #pragma mark - FlowGrid


FlowGrid::FlowGrid(int32 maxColumns, float minTileWidth)
	:
	BView("grid", B_FRAME_EVENTS),
	fMaxColumns(maxColumns),
	fColumns(1),
	fMinTileWidth(minTileWidth)
{
	SetLayout(new BGridLayout(B_USE_DEFAULT_SPACING,
		B_USE_DEFAULT_SPACING));
}


void
FlowGrid::AddTile(BView* tile)
{
	int32 index = fTiles.size();
	// The current column count must not become the window's minimum.
	if (index == 0)
		SetExplicitMinSize(BSize(tile->MinSize().width, B_SIZE_UNSET));
	fTiles.push_back(tile);
	BGridLayout* grid = static_cast<BGridLayout*>(GetLayout());
	grid->AddView(tile, index % fColumns, index / fColumns);
	grid->SetColumnWeight(index % fColumns, 1);
}


void
FlowGrid::AttachedToWindow()
{
	BView::AttachedToWindow();
	AdoptParentColors();
}


int32
FlowGrid::_ColumnsFor(float width) const
{
	float spacing = be_control_look->DefaultItemSpacing();
	int32 columns = (int32)floorf((width + 1 + spacing)
		/ (fMinTileWidth + spacing));
	return std::max((int32)1, std::min(fMaxColumns, columns));
}


void
FlowGrid::FrameResized(float width, float height)
{
	BView::FrameResized(width, height);
	if (_ColumnsFor(width) != fColumns && Looper() != NULL) {
		// Change the layout after this layout pass, not in the middle of it.
		BMessage message(kMsgReflow);
		Looper()->PostMessage(&message, this);
	}
}


void
FlowGrid::MessageReceived(BMessage* message)
{
	if (message->what == kMsgReflow) {
		_Reflow(_ColumnsFor(Bounds().Width()));
		return;
	}
	BView::MessageReceived(message);
}


void
FlowGrid::_Reflow(int32 columns)
{
	if (columns == fColumns)
		return;
	BGridLayout* grid = static_cast<BGridLayout*>(GetLayout());
	BView* focus = Window() != NULL ? Window()->CurrentFocus() : NULL;
	for (BView* tile : fTiles)
		grid->RemoveView(tile);
	for (int32 column = 0; column < std::max(columns, fColumns); column++)
		grid->SetColumnWeight(column, column < columns ? 1 : 0);
	fColumns = columns;
	for (size_t i = 0; i < fTiles.size(); i++)
		grid->AddView(fTiles[i], i % columns, i / columns);
	if (focus != NULL && focus->Window() == Window())
		focus->MakeFocus(true);
}


// #pragma mark - FeaturedBanner


FeaturedBanner::FeaturedBanner(const char* id, const char* kicker)
	:
	BView("featured", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE | B_FRAME_EVENTS),
	fId(id),
	fKicker(kicker),
	fImage(NULL)
{
	fButton = new BButton("view", B_TRANSLATE("View"),
		app_message(kMsgShowApp, id));
	AddChild(fButton);
}


FeaturedBanner::~FeaturedBanner()
{
	delete fImage;
}


void
FeaturedBanner::AttachedToWindow()
{
	BView::AttachedToWindow();
	SetViewColor(B_TRANSPARENT_COLOR);
	const Listing* app = find_app(fId);
	if (app && app->resource && !fImage)
		fImage = BTranslationUtils::GetBitmap('JPEG', app->resource * 10);
	fButton->SetTarget(Window());
	FrameResized(Bounds().Width(), Bounds().Height());
}


void
FeaturedBanner::FrameResized(float width, float height)
{
	BView::FrameResized(width, height);
	fButton->ResizeToPreferred();
	float inset = roundf(em() * 1.5f);
	fButton->MoveTo(inset, Bounds().bottom - inset - fButton->Bounds().Height());
}


void
FeaturedBanner::Draw(BRect updateRect)
{
	const Listing* app = find_app(fId);
	BRect bounds = Bounds();

	if (fImage != NULL) {
		// Fill the banner with the screenshot, cropped, not stretched.
		BRect image = fImage->Bounds();
		float scale = std::max((bounds.Width() + 1) / (image.Width() + 1),
			(bounds.Height() + 1) / (image.Height() + 1));
		float width = (bounds.Width() + 1) / scale;
		float height = (bounds.Height() + 1) / scale;
		BRect source(0, 0, width - 1, height - 1);
		source.OffsetBy(roundf((image.Width() + 1 - width) / 2), 0);
		DrawBitmap(fImage, source, bounds, B_FILTER_BITMAP_BILINEAR);
	} else {
		SetHighUIColor(B_CONTROL_HIGHLIGHT_COLOR);
		FillRect(bounds);
	}

	// Darken the left side so white text stays readable on any picture.
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BGradientLinear shade(bounds.LeftTop(),
		BPoint(bounds.left + bounds.Width() * 0.8f, bounds.top));
	shade.AddColor(make_color(0, 0, 0, 220), 0);
	shade.AddColor(make_color(0, 0, 0, 150), 140);
	shade.AddColor(make_color(0, 0, 0, 0), 255);
	FillRect(bounds, shade);
	SetDrawingMode(B_OP_COPY);

	if (app == NULL)
		return;

	float inset = roundf(em() * 1.5f);
	float iconSize = roundf(em() * 4);
	BRect iconFrame(inset, inset, inset + iconSize - 1, inset + iconSize - 1);
	draw_app_icon(this, fId, iconFrame);

	float textLeft = iconFrame.right + roundf(em());
	float textWidth = std::max(bounds.Width() * 0.6f,
		std::min(bounds.Width() - inset, 26 * em())) - textLeft;
	BFont kicker(be_bold_font);
	kicker.SetSize(roundf(be_plain_font->Size() * 0.9f));
	BFont title(be_bold_font);
	title.SetSize(roundf(be_plain_font->Size() * 2.0f));
	BFont plain(be_plain_font);
	plain.SetSize(roundf(be_plain_font->Size() * 1.1f));

	font_height kickerHeight, titleHeight, plainHeight;
	kicker.GetHeight(&kickerHeight);
	title.GetHeight(&titleHeight);
	plain.GetHeight(&plainHeight);

	SetDrawingMode(B_OP_OVER);
	float y = inset + ceilf(kickerHeight.ascent);
	SetFont(&kicker);
	SetHighColor(make_color(255, 255, 255, 255));
	DrawString(fKicker, BPoint(textLeft, y));

	y += ceilf(kickerHeight.descent + titleHeight.ascent);
	SetFont(&title);
	BString name(app->name);
	title.TruncateString(&name, B_TRUNCATE_END, textWidth);
	DrawString(name, BPoint(textLeft, y));

	y += ceilf(titleHeight.descent + plainHeight.ascent);
	SetFont(&plain);
	BString summary(app->tagline);
	plain.TruncateString(&summary, B_TRUNCATE_END,
		textWidth);
	DrawString(summary, BPoint(textLeft, y));
	SetDrawingMode(B_OP_COPY);
}


void
FeaturedBanner::MouseDown(BPoint where)
{
	post_show_app(this, fId);
}


BSize
FeaturedBanner::MinSize()
{
	return BSize(20 * em(), roundf(13 * em()));
}


BSize
FeaturedBanner::MaxSize()
{
	return BSize(B_SIZE_UNLIMITED, roundf(16 * em()));
}


BSize
FeaturedBanner::PreferredSize()
{
	return BSize(48 * em(), roundf(16 * em()));
}


// #pragma mark - ScreenshotView


ScreenshotView::ScreenshotView(const char* id, int32 count)
	:
	BView("screenshot", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE | B_NAVIGABLE
		| B_FRAME_EVENTS),
	fId(id),
	fCount(count),
	fIndex(0),
	fImage(NULL)
{
	_Load();
}


ScreenshotView::~ScreenshotView()
{
	delete fImage;
}


void
ScreenshotView::_Load()
{
	delete fImage;
	const Listing* app = find_app(fId);
	fImage = app ? BTranslationUtils::GetBitmap('JPEG', app->resource * 10 + fIndex) : NULL;
}


float
ScreenshotView::_Ratio() const
{
	if (fImage == NULL)
		return 10.0f / 16.0f;
	BRect bounds = fImage->Bounds();
	return (bounds.Height() + 1) / (bounds.Width() + 1);
}


void
ScreenshotView::Step(int32 delta)
{
	if (fCount < 2)
		return;
	fIndex = (fIndex + delta + fCount) % fCount;
	_Load();
	InvalidateLayout();
	Invalidate();
}


void
ScreenshotView::Draw(BRect updateRect)
{
	BRect bounds = Bounds();
	SetHighColor(ViewColor());
	FillRect(bounds);
	if (fImage == NULL)
		return;

	float ratio = _Ratio();
	float width = bounds.Width() + 1;
	float height = roundf(width * ratio);
	if (height > bounds.Height() + 1) {
		height = bounds.Height() + 1;
		width = roundf(height / ratio);
	}
	BRect destination(0, 0, width - 1, height - 1);
	destination.OffsetTo(roundf((bounds.Width() + 1 - width) / 2), 0);
	DrawBitmap(fImage, fImage->Bounds(), destination,
		B_FILTER_BITMAP_BILINEAR);

	SetHighColor(mix_color(ui_color(B_PANEL_BACKGROUND_COLOR),
		ui_color(B_PANEL_TEXT_COLOR), 64));
	StrokeRect(destination);
	if (IsFocus() && Window()->IsActive()) {
		SetHighUIColor(B_KEYBOARD_NAVIGATION_COLOR);
		StrokeRect(destination.InsetByCopy(1, 1));
	}
}


void
ScreenshotView::MouseDown(BPoint where)
{
	MakeFocus(true);
	BMessage message(kMsgShot);
	message.AddInt32("delta", where.x < Bounds().Width() / 3 ? -1 : 1);
	Window()->PostMessage(&message);
}


void
ScreenshotView::KeyDown(const char* bytes, int32 count)
{
	if (count == 1 && (bytes[0] == B_LEFT_ARROW
			|| bytes[0] == B_RIGHT_ARROW)) {
		BMessage message(kMsgShot);
		message.AddInt32("delta", bytes[0] == B_LEFT_ARROW ? -1 : 1);
		Window()->PostMessage(&message);
		return;
	}
	BView::KeyDown(bytes, count);
}


void
ScreenshotView::MakeFocus(bool focus)
{
	BView::MakeFocus(focus);
	Invalidate();
}


void
ScreenshotView::FrameResized(float width, float height)
{
	BView::FrameResized(width, height);
	Invalidate();
}


BSize
ScreenshotView::MinSize()
{
	return BSize(12 * em(), 6 * em());
}


BSize
ScreenshotView::MaxSize()
{
	return BSize(B_SIZE_UNLIMITED, 30 * em());
}


BSize
ScreenshotView::PreferredSize()
{
	return BSize(40 * em(), roundf(40 * em() * _Ratio()));
}


bool
ScreenshotView::HasHeightForWidth()
{
	return true;
}


void
ScreenshotView::GetHeightForWidth(float width, float* min, float* max,
	float* preferred)
{
	float height = std::min(roundf((width + 1) * _Ratio()) - 1, 30 * em());
	if (min != NULL)
		*min = height;
	if (max != NULL)
		*max = height;
	if (preferred != NULL)
		*preferred = height;
}


// #pragma mark - DetailHeader


static BStringView*
make_label(const char* text, float scale, bool bold, bool dim)
{
	BStringView* label = new BStringView("label", text);
	label->SetToolTip(text);
	if (scale != 1.0f || bold)
		set_font_scale(label, scale, bold);
	if (dim)
		label->SetHighColor(dim_text_color());
	// A string view's maximum width is its text; let it fill its row so it
	// does not cap the column it sits in.
	label->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	// Its minimum width is its text, too: long text (a search, a
	// translation) would widen the window instead of being truncated.
	label->SetTruncation(B_TRUNCATE_END);
	label->SetExplicitMinSize(BSize(roundf(4 * em()), B_SIZE_UNSET));
	return label;
}


DetailHeader::DetailHeader(const char* id)
	:
	BGroupView("header", B_HORIZONTAL, B_USE_BIG_SPACING),
	AppObserver(id),
	fId(id)
{
	const Listing* app = find_app(id);
	fAction = new ActionView(id, true);
	fStatus = make_label("", 0.9f, false, true);

	BLayoutBuilder::Group<>(this)
		.AddGroup(B_VERTICAL)
			.Add(new IconView(id, roundf(em() * 6), false))
			.AddGlue()
		.End()
		.AddGroup(B_VERTICAL, B_USE_HALF_ITEM_SPACING, 1)
			.Add(make_label(app->name, 1.8f, true, false))
			.Add(make_label(app->publisher, 1.0f, false, true))
			.Add(make_label(app->tagline, 1.0f, false, false))
			.AddStrut(roundf(em() * 0.5f))
			.AddGroup(B_HORIZONTAL)
				.Add(fAction)
				.Add(fStatus, 1)
			.End()
		.End();
}


void
DetailHeader::AttachedToWindow()
{
	BGroupView::AttachedToWindow();
	StartObserving();
	AppChanged();
}


void
DetailHeader::DetachedFromWindow()
{
	StopObserving();
	BGroupView::DetachedFromWindow();
}


void
DetailHeader::AppChanged()
{
	fAction->Refresh();
	const AppStatus& status = the_store().Status(fId);
	bool failed = status.job == kFailed;
	fStatus->SetHighColor(failed ? ui_color(B_FAILURE_COLOR)
		: dim_text_color());
	fStatus->SetText(status_text(fId, kStatusDetail));
	fStatus->SetToolTip(fStatus->Text());
}


// #pragma mark - SidebarItem


SidebarItem::SidebarItem(const char* label, int32 section, bool header)
	:
	BListItem(),
	fLabel(label),
	fSection(section),
	fHeader(header),
	fProminent(false),
	fBadge(0)
{
}


float
SidebarItem::RowHeight(const BFont& font) const
{
	return roundf(line_height(font)
		* (fProminent ? 2.6f : fHeader ? 2.0f : 1.6f));
}


static void
fill_star(BView* view, BPoint center, float radius)
{
	BPoint points[10];
	for (int32 i = 0; i < 10; i++) {
		float r = i % 2 == 0 ? radius : radius * 0.45f;
		float angle = M_PI * (-0.5f + i / 5.0f);
		points[i] = BPoint(center.x + r * cosf(angle),
			center.y + r * sinf(angle));
	}
	view->FillPolygon(points, 10);
}


static rgb_color
contrasting_text(rgb_color background)
{
	return background.Brightness() > 190 ? make_color(0, 0, 0)
		: make_color(255, 255, 255);
}


void
SidebarItem::Update(BView* owner, const BFont* font)
{
	BListItem::Update(owner, font);
	SetHeight(RowHeight(*font));
}


void
SidebarItem::DrawItem(BView* owner, BRect frame, bool complete)
{
	bool selected = IsSelected() && !fHeader;
	rgb_color background = selected
		? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR) : owner->ViewColor();
	owner->SetHighColor(background);
	owner->SetLowColor(background);
	owner->FillRect(frame);

	BFont font(fHeader || fProminent ? be_bold_font : be_plain_font);
	if (fHeader)
		font.SetSize(roundf(be_plain_font->Size() * 0.85f));
	else if (fProminent)
		font.SetSize(roundf(be_plain_font->Size() * 1.15f));
	font_height height;
	font.GetHeight(&height);
	owner->SetFont(&font);

	float x = frame.left + roundf(em() * (fHeader ? 0.75f : 1.25f));
	rgb_color prominentText = ui_color(B_PANEL_TEXT_COLOR);
	if (fProminent) {
		// The landing page: an accent-tinted card with a star, filled with
		// the accent color while it's the page on show.
		owner->SetHighColor(owner->ViewColor());
		owner->FillRect(frame);
		rgb_color accent = ui_color(B_CONTROL_HIGHLIGHT_COLOR);
		rgb_color card = IsSelected() ? accent
			: mix_color(owner->ViewColor(), accent, 56);
		float inset = roundf(em() * 0.4f);
		BRect cardFrame = frame.InsetByCopy(inset, inset);
		float radius = roundf(em() * 0.5f);
		owner->SetHighColor(card);
		owner->FillRoundRect(cardFrame, radius, radius);
		owner->SetLowColor(card);
		prominentText = IsSelected() ? contrasting_text(card)
			: ui_color(B_PANEL_TEXT_COLOR);

		float starRadius = roundf(em() * 0.62f);
		BPoint center(cardFrame.left + roundf(em() * 0.6f) + starRadius,
			cardFrame.top + (cardFrame.Height() + 1) / 2);
		owner->SetHighColor(IsSelected() ? prominentText : accent);
		owner->SetDrawingMode(B_OP_OVER);
		fill_star(owner, center, starRadius);
		x = center.x + starRadius + roundf(em() * 0.55f);
		background = card;
		selected = false;
	}
	float y;
	if (fHeader)
		y = frame.bottom - ceilf(height.descent) - roundf(em() * 0.3f);
	else {
		y = frame.top + roundf((frame.Height() + 1 - height.ascent
			- height.descent) / 2) + ceilf(height.ascent) - 1;
	}

	if (fProminent)
		owner->SetHighColor(prominentText);
	else if (fHeader)
		owner->SetHighColor(dim_text_color());
	else if (selected)
		owner->SetHighUIColor(B_LIST_SELECTED_ITEM_TEXT_COLOR);
	else
		owner->SetHighUIColor(B_PANEL_TEXT_COLOR);

	float right = frame.right - roundf(em() * 0.6f);
	if (fBadge > 0) {
		BString count;
		count << fBadge;
		BFont badgeFont(be_bold_font);
		badgeFont.SetSize(roundf(be_plain_font->Size() * 0.85f));
		font_height badgeHeight;
		badgeFont.GetHeight(&badgeHeight);
		float textWidth = badgeFont.StringWidth(count);
		float pillHeight = ceilf(badgeHeight.ascent + badgeHeight.descent)
			+ 2;
		float pillWidth = std::max(pillHeight, textWidth + roundf(em() * 0.8f));
		BRect pill(right - pillWidth, 0, right, pillHeight - 1);
		pill.OffsetTo(pill.left, frame.top + roundf((frame.Height()
			- pillHeight) / 2));

		rgb_color pillColor = selected
			? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR)
			: ui_color(B_CONTROL_HIGHLIGHT_COLOR);
		rgb_color textColor = selected ? background
			: (pillColor.Brightness() > 150 ? make_color(0, 0, 0)
				: make_color(255, 255, 255));
		rgb_color labelColor = owner->HighColor();
		owner->SetHighColor(pillColor);
		owner->FillRoundRect(pill, pillHeight / 2, pillHeight / 2);
		owner->SetFont(&badgeFont);
		owner->SetHighColor(textColor);
		owner->SetLowColor(pillColor);
		owner->DrawString(count, BPoint(pill.left + roundf((pill.Width() + 1
			- textWidth) / 2), pill.top + 1 + ceilf(badgeHeight.ascent)));
		owner->SetFont(&font);
		owner->SetHighColor(labelColor);
		owner->SetLowColor(background);
		right = pill.left - roundf(em() * 0.4f);
	}

	BString label(fLabel);
	font.TruncateString(&label, B_TRUNCATE_END, right - x);
	owner->DrawString(label, BPoint(x, y));
	owner->SetDrawingMode(B_OP_COPY);
}


// #pragma mark - SidebarView


SidebarView::SidebarView()
	:
	BListView("sidebar", B_SINGLE_SELECTION_LIST,
		B_WILL_DRAW | B_NAVIGABLE | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE),
	fLastSelection(-1)
{
	SidebarItem* discover = new SidebarItem(B_TRANSLATE("Discover"),
		kSectionDiscover);
	discover->SetProminent(true);
	AddItem(discover);
	AddItem(new SidebarItem(B_TRANSLATE("Categories"), -1, true));
	for (int32 i = 0; i < int(Category::Count); i++) {
		AddItem(new SidebarItem(kCategories[i],
			kSectionCategory + i));
	}
	AddItem(new SidebarItem(B_TRANSLATE("Your apps"), -1, true));
	AddItem(new SidebarItem(B_TRANSLATE("Installed"), kSectionInstalled));
	AddItem(new SidebarItem(B_TRANSLATE("Updates"), kSectionUpdates));
	SetSelectionMessage(new BMessage(kMsgSidebar));
}


SidebarView::~SidebarView()
{
	while (BListItem* item = RemoveItem(int32(0)))
		delete item;
}


void
SidebarView::AttachedToWindow()
{
	BListView::AttachedToWindow();
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
}


SidebarItem*
SidebarView::ItemForSection(int32 section)
{
	for (int32 i = 0; i < CountItems(); i++) {
		SidebarItem* item = static_cast<SidebarItem*>(ItemAt(i));
		if (!item->IsHeader() && item->Section() == section)
			return item;
	}
	return NULL;
}


void
SidebarView::SelectSection(int32 section)
{
	SidebarItem* item = ItemForSection(section);
	if (item == NULL) {
		DeselectAll();
		return;
	}
	int32 index = IndexOf(item);
	if (CurrentSelection() != index)
		Select(index);
}


void
SidebarView::SelectionChanged()
{
	// Headings aren't places: step over them in the direction of travel.
	int32 index = CurrentSelection();
	if (index >= 0 && static_cast<SidebarItem*>(ItemAt(index))->IsHeader()) {
		int32 next = index >= fLastSelection ? index + 1 : index - 1;
		if (next < 0 || next >= CountItems())
			next = fLastSelection;
		Select(next);
		return;
	}
	fLastSelection = index;
	BListView::SelectionChanged();
}


BSize
SidebarView::PreferredSize()
{
	float width = 0;
	for (int32 i = 0; i < int(Category::Count); i++) {
		width = std::max(width,
			be_plain_font->StringWidth(kCategories[i]));
	}
	BSize size = BListView::PreferredSize();
	size.width = roundf(width + em() * 4.5f);
	return size;
}


BSize
SidebarView::MinSize()
{
	// Every place in the sidebar stays reachable: the list is short, so it
	// never scrolls, and the window can't shrink past it.
	BSize size = BListView::MinSize();
	size.width = roundf(10 * em());
	float height = 0;
	for (int32 i = 0; i < CountItems(); i++) {
		SidebarItem* item = static_cast<SidebarItem*>(ItemAt(i));
		height += item->Height() > 0 ? item->Height()
			: item->RowHeight(*be_plain_font);
	}
	size.height = std::max(size.height, height + 2);
	return size;
}
