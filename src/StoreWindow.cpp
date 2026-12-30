#include "StoreWindow.h"

#include "StoreData.h"
#include "Artwork.h"
#include "Views.h"

#include <Alert.h>
#include <Application.h>
#include <Button.h>
#include <CardLayout.h>
#include <Catalog.h>
#include <ControlLook.h>
#include <File.h>
#include <FindDirectory.h>
#include <GridView.h>
#include <Invoker.h>
#include <LayoutBuilder.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <MessageFilter.h>
#include <MessageRunner.h>
#include <Notification.h>
#include <Path.h>
#include <Roster.h>
#include <Screen.h>
#include <ScrollView.h>
#include <SeparatorView.h>
#include <SpaceLayoutItem.h>
#include <StringFormat.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <TimeFormat.h>

#include <algorithm>

#include <math.h>
#include <string.h>


#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "StoreWindow"


static const char* kSettingsName = "airStore settings";
static const bigtime_t kStatusTime = 10000000;


static filter_result
search_key_filter(BMessage* message, BHandler** target, BMessageFilter*)
{
	// Escape empties the search field, as it does in Tracker's filter.
	const char* bytes;
	if (message->FindString("bytes", &bytes) != B_OK || bytes[0] != B_ESCAPE)
		return B_DISPATCH_MESSAGE;
	BTextView* textView = dynamic_cast<BTextView*>(*target);
	if (textView == NULL || textView->TextLength() == 0)
		return B_DISPATCH_MESSAGE;
	textView->SetText("");
	textView->Window()->PostMessage(kMsgSearchChanged);
	return B_SKIP_MESSAGE;
}


static BTextView*
make_text(const char* text)
{
	BTextView* view = new BTextView("text");
	view->SetText(text);
	view->MakeEditable(false);
	view->SetWordWrap(true);
	view->SetStylable(false);
	view->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	view->SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
	rgb_color textColor = ui_color(B_PANEL_TEXT_COLOR);
	view->SetFontAndColor(be_plain_font, B_FONT_ALL, &textColor);
	view->SetInsets(0, 0, 0, 0);
	// Read-only text has height-for-width, and a view centers vertically
	// by default: pin it to the top of its cell.
	view->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH,
		B_ALIGN_TOP));
	return view;
}


static BStringView*
make_label(const char* text, float scale = 1.0f, bool bold = false,
	bool dim = false)
{
	BStringView* label = new BStringView("label", text);
	if (scale != 1.0f || bold)
		set_font_scale(label, scale, bold);
	if (dim)
		label->SetHighColor(dim_text_color());
	label->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	// Its minimum width is its text, too: long text (a search, a
	// translation) would widen the window instead of being truncated.
	label->SetTruncation(B_TRUNCATE_END);
	label->SetExplicitMinSize(BSize(roundf(4 * em()), B_SIZE_UNSET));
	return label;
}


static BMessage*
section_message(int32 section)
{
	BMessage* message = new BMessage(kMsgShowSection);
	message->AddInt32("section", section);
	return message;
}


static bool
by_name(const char* a, const char* b)
{
	return strcasecmp(find_app(a)->name, find_app(b)->name) < 0;
}


StoreWindow::StoreWindow(const BMessage& settings)
	:
	BWindow(BRect(0, 0, roundf(76 * em()), roundf(50 * em())),
		B_TRANSLATE_SYSTEM_NAME("airStore"), B_TITLED_WINDOW,
		B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS
			| B_QUIT_ON_WINDOW_CLOSE),
	fUpdatesHeadline(NULL),
	fUpdatesChecked(NULL),
	fUpdateAllButton(NULL),
	fCheckButton(NULL),
	fShots(NULL),
	fShotLabel(NULL),
	fStatusTimer(NULL),
	fSection(-1),
	fShowingDetail(false),
	fIgnoreSearch(false),
	fQuitConfirmed(false),
	fLastChecked(0)
{
	BMenuBar* menuBar = new BMenuBar("menu bar");
	_BuildMenu(menuBar);

	fSidebar = new SidebarView();
	BScrollView* sidebarScroll = new BScrollView("sidebar scroll", fSidebar,
		0, false, false, B_NO_BORDER);
	fBackButton = new BButton("back", B_TRANSLATE("Back"),
		new BMessage(kMsgBack));
	fTitle = make_label("", 1.4f, true);
	fTitle->SetExplicitMinSize(BSize(6 * em(), B_SIZE_UNSET));
	fTitle->SetTruncation(B_TRUNCATE_END);
	fSearch = new BTextControl("search", B_TRANSLATE("Search:"), "", NULL);
	fSearch->SetModificationMessage(new BMessage(kMsgSearchChanged));
	fSearch->TextView()->AddFilter(new BMessageFilter(B_KEY_DOWN,
		&search_key_filter));
	fSearch->SetExplicitPreferredSize(BSize(18 * em(), B_SIZE_UNSET));
	fSearch->SetExplicitMaxSize(BSize(24 * em(), B_SIZE_UNSET));

	fListPage = new ScrollableGroupView();
	BScrollView* listScroll = new BScrollView("list scroll", fListPage, 0,
		false, true, B_NO_BORDER);
	fDetailPage = new ScrollableGroupView();
	BScrollView* detailScroll = new BScrollView("detail scroll", fDetailPage,
		0, false, true, B_NO_BORDER);
	fCards = new BCardLayout();
	BView* pages = new BView("pages", 0, fCards);
	fCards->AddView(listScroll);
	fCards->AddView(detailScroll);

	fStatusText = make_label("");
	fStatusBar = new BGroupView(B_VERTICAL, 0);
	BLayoutBuilder::Group<>(fStatusBar)
		.Add(new BSeparatorView(B_HORIZONTAL))
		.AddGroup(B_HORIZONTAL)
			.SetInsets(B_USE_WINDOW_SPACING, B_USE_HALF_ITEM_SPACING)
			.Add(fStatusText, 1)
		.End();

	// A fixed sidebar, as wide as its longest place name: it doesn't move
	// when pages change, and there is nothing in it worth widening.
	BGroupView* sidebarPane = new BGroupView(B_VERTICAL, 0);
	BLayoutBuilder::Group<>(sidebarPane)
		.Add(sidebarScroll, 1);
	float sidebarWidth = fSidebar->PreferredSize().width;
	sidebarPane->SetExplicitMinSize(BSize(sidebarWidth, B_SIZE_UNSET));
	sidebarPane->SetExplicitMaxSize(BSize(sidebarWidth, B_SIZE_UNLIMITED));

	BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
		.Add(menuBar)
		.AddGroup(B_HORIZONTAL, 0, 1)
			.Add(sidebarPane)
			.Add(new BSeparatorView(B_VERTICAL))
			.AddGroup(B_VERTICAL, 0, 1.0f)
				.AddGroup(B_HORIZONTAL)
					.SetInsets(B_USE_WINDOW_SPACING, B_USE_HALF_ITEM_SPACING)
					.Add(fBackButton)
					.Add(fTitle, 1)
					.Add(fSearch)
				.End()
				.Add(new BSeparatorView(B_HORIZONTAL))
				.Add(pages, 1)
				.Add(fStatusBar)
			.End()
		.End();

	fStatusBar->Hide();

	BRect frame;
	if (settings.FindRect("frame", &frame) == B_OK && frame.IsValid()) {
		// Keep the window on the screen it is now on, whatever changed.
		BRect screen = BScreen(this).Frame();
		screen.InsetBy(8, 32);
		frame.right = std::min(frame.right, frame.left + screen.Width());
		frame.bottom = std::min(frame.bottom, frame.top + screen.Height());
		frame.OffsetTo(std::clamp(frame.left, screen.left, screen.right - frame.Width()),
			std::clamp(frame.top, screen.top, screen.bottom - frame.Height()));
		MoveTo(frame.LeftTop());
		ResizeTo(frame.Width(), frame.Height());
	} else
		CenterOnScreen();

	int32 section = settings.GetInt32("section", kSectionDiscover);
	if (!fSidebar->ItemForSection(section))
		section = kSectionDiscover;
	_ShowSection(section, false);
	_AppsChanged();
	fSearch->MakeFocus(true);
	PostMessage(kMsgCheckUpdates);
}


StoreWindow::~StoreWindow()
{
	if (the_store().Active()) {
		the_store().CancelAll();
		the_store().Finish();
	}
	flush_icon_cache();
	delete fStatusTimer;
}


void
StoreWindow::_BuildMenu(BMenuBar* menuBar)
{
	BMenu* editMenu;
	BMenu* categories;
	BMenuItem* aboutItem;
	BMenuItem* quitItem;

	BLayoutBuilder::Menu<>(menuBar)
		.AddMenu(B_TRANSLATE_SYSTEM_NAME("airStore"))
			.AddItem(B_TRANSLATE("About airStore"), B_ABOUT_REQUESTED)
				.GetItem(aboutItem)
			.AddSeparator()
			.AddItem(B_TRANSLATE("Check for updates"), kMsgCheckUpdates, 'R').GetItem(fRefreshItem)
			.AddSeparator()
			.AddItem(B_TRANSLATE("Close"), B_QUIT_REQUESTED, 'W')
			.AddItem(B_TRANSLATE("Quit"), B_QUIT_REQUESTED, 'Q')
				.GetItem(quitItem)
		.End()
		.AddMenu(B_TRANSLATE("Edit"))
			.GetMenu(editMenu)
			.AddItem(B_TRANSLATE("Undo"), B_UNDO, 'Z')
			.AddSeparator()
			.AddItem(B_TRANSLATE("Cut"), B_CUT, 'X')
			.AddItem(B_TRANSLATE("Copy"), B_COPY, 'C')
			.AddItem(B_TRANSLATE("Paste"), B_PASTE, 'V')
			.AddItem(B_TRANSLATE("Select all"), B_SELECT_ALL, 'A')
			.AddSeparator()
			.AddItem(B_TRANSLATE("Search"), kMsgFocusSearch, 'F')
		.End()
		.AddMenu(B_TRANSLATE("View"))
			.AddItem(B_TRANSLATE("Back"), kMsgBack, B_LEFT_ARROW)
				.GetItem(fBackItem)
			.AddSeparator()
			.AddItem(B_TRANSLATE("Discover"),
				section_message(kSectionDiscover), '1')
			.AddMenu(B_TRANSLATE("Categories"))
				.GetMenu(categories)
			.End()
			.AddItem(B_TRANSLATE("Installed"),
				section_message(kSectionInstalled), '2')
			.AddItem(B_TRANSLATE("Updates"),
				section_message(kSectionUpdates), '3')
		.End()
		.AddMenu(B_TRANSLATE("App"))
			.AddItem(B_TRANSLATE("Open"), kMsgOpen, 'O').GetItem(fOpenItem)
			.AddItem(B_TRANSLATE("Install"), kMsgInstall, 'I')
				.GetItem(fInstallItem)
			.AddItem(B_TRANSLATE("Update"), kMsgUpdate, 'U')
				.GetItem(fUpdateItem)
			.AddItem(B_TRANSLATE("Stop download"), kMsgStop, '.')
				.GetItem(fStopItem)
			.AddSeparator()
			.AddItem(B_TRANSLATE("Update all"), kMsgUpdateAll, 'U',
				B_SHIFT_KEY).GetItem(fUpdateAllItem)
			.AddSeparator()
			.AddItem(B_TRANSLATE("Remove…"), kMsgRemove).GetItem(fRemoveItem)
		.End();

	for (int32 i = 0; i < int(Category::Count); i++) {
		categories->AddItem(new BMenuItem(kCategories[i],
			section_message(kSectionCategory + i)));
	}

	aboutItem->SetTarget(be_app);
	quitItem->SetTarget(be_app);

	// Clipboard commands go to whichever view has the focus.
	for (int32 i = 0; i < editMenu->CountItems(); i++) {
		BMenuItem* item = editMenu->ItemAt(i);
		uint32 what = item->Message() != NULL ? item->Message()->what : 0;
		if (what == B_UNDO || what == B_CUT || what == B_COPY || what == B_PASTE
			|| what == B_SELECT_ALL) {
			item->SetTarget(NULL, this);
		}
	}

	// Collect the section items, to mark the current one.
	BMenu* viewMenu = menuBar->SubmenuAt(2);
	for (int32 i = 0; i < viewMenu->CountItems(); i++) {
		BMenuItem* item = viewMenu->ItemAt(i);
		if (item->Message() != NULL
			&& item->Message()->what == kMsgShowSection) {
			fSectionItems.push_back(item);
		}
	}
	for (int32 i = 0; i < categories->CountItems(); i++)
		fSectionItems.push_back(categories->ItemAt(i));
}


// #pragma mark - navigation


void
StoreWindow::_ShowSection(int32 section, bool fromSidebar)
{
	bool same = section == fSection && !fShowingDetail
		&& fSearchText.IsEmpty();
	if (same && fromSidebar)
		return;

	if (!fSearchText.IsEmpty() || fSearch->TextView()->TextLength() > 0) {
		fIgnoreSearch = true;
		fSearch->SetText("");
		fIgnoreSearch = false;
		fSearchText = "";
	}

	if (fShowingDetail) _Back();
	fSection = section;
	fShowingDetail = false;
	if (!fromSidebar)
		fSidebar->SelectSection(section);
	_BuildListPage();
	fCards->SetVisibleItem((int32)0);
	_UpdateNavigation();
}


void
StoreWindow::_ShowApp(const char* id)
{
	if (find_app(id) == NULL)
		return;
	fDetailId = id;
	fShowingDetail = true;
	_BuildDetailPage(id);
	fCards->SetVisibleItem((int32)1);
	_UpdateNavigation();
}


void
StoreWindow::_Back()
{
	if (fShowingDetail) {
		fShowingDetail = false;
		fDetailPage->RemoveContent();
		fShots = NULL;
		fShotLabel = NULL;
		fCards->SetVisibleItem((int32)0);
		_UpdateNavigation();
	} else if (!fSearchText.IsEmpty())
		_ShowSection(fSection, false);
}


void
StoreWindow::_Search(const BString& text)
{
	BString trimmed(text);
	trimmed.Trim();
	if (trimmed == fSearchText)
		return;
	if (fShowingDetail) _Back();
	fSearchText = trimmed;
	fShowingDetail = false;
	if (fSearchText.IsEmpty()) {
		fSidebar->SelectSection(fSection);
	} else {
		fSidebar->DeselectAll();
	}
	_BuildListPage();
	fCards->SetVisibleItem((int32)0);
	_UpdateNavigation();
}


void
StoreWindow::_UpdateNavigation()
{
	fBackButton->SetEnabled(fShowingDetail || !fSearchText.IsEmpty());
	if (fShowingDetail) {
		fTitle->SetText(find_app(fDetailId)->name);
	} else if (!fSearchText.IsEmpty()) {
		fTitle->SetText(B_TRANSLATE("Search results"));
	} else if (fSection >= kSectionCategory
		&& fSection < kSectionCategory + int(Category::Count)) {
		fTitle->SetText(kCategories[fSection - kSectionCategory]);
	} else if (fSection == kSectionInstalled) {
		fTitle->SetText(B_TRANSLATE("Installed"));
	} else if (fSection == kSectionUpdates) {
		fTitle->SetText(B_TRANSLATE("Updates"));
	} else
		fTitle->SetText(B_TRANSLATE("Discover"));
	fTitle->SetToolTip(fTitle->Text());
}


// #pragma mark - list page


void
StoreWindow::_BuildListPage()
{
	fListPage->RemoveContent();
	fUpdatesHeadline = NULL;
	fUpdatesChecked = NULL;
	fUpdateAllButton = NULL;
	fCheckButton = NULL;

	std::vector<const char*> ids;
	if (!fSearchText.IsEmpty()) {
		for (const Listing& app : kCatalog) {
			if (app.hidden) continue;
			BString keywords(app.name);
			keywords << " " << app.tagline << " " << app.publisher << " " << app.category
				<< " " << kCategories[int(app.family)] << " " << app.id << " " << app.about;
			if (keywords.IFindFirst(fSearchText) >= 0) {
				ids.push_back(app.id);
			}
		}
		std::sort(ids.begin(), ids.end(), by_name);
		if (ids.empty()) {
			BString title(B_TRANSLATE("No apps match \"%text%\""));
			title.ReplaceFirst("%text%", fSearchText);
			_AddEmptyState(title, B_TRANSLATE("Check the spelling, or "
				"browse the categories in the sidebar."));
		} else {
			BString subtitle;
			BStringFormat(B_TRANSLATE("{0, plural, one{One app matches} "
				"other{# apps match}}")).Format(subtitle, ids.size());
			subtitle << " \"" << fSearchText << "\"";
			_AddSection(NULL, subtitle, ids, 3);
		}
	} else if (fSection == kSectionDiscover) {
		const Listing* featured = find_app("filmcraft");
		if (!featured) {
			for (const auto& app : kCatalog) {
				if (!app.hidden && app.ShotCount()) {
					featured = &app;
					break;
				}
			}
		}
		if (featured)
			fListPage->AddContent(new FeaturedBanner(featured->id, B_TRANSLATE("Featured")));
		std::vector<const char*> craft, native, sente, ported;
		for (const Listing& app : kCatalog) {
			if (app.hidden) continue;
			if (app.craft)
				craft.push_back(app.id);
			else if (app.publisher == "Sente")
				sente.push_back(app.id);
			else if (app.id == "aircase" || app.id == "airdroid"
				|| app.id == "airmesh" || app.id == "airsteam" || app.id == "weather")
				native.push_back(app.id);
			else
				ported.push_back(app.id);
		}
		std::sort(craft.begin(), craft.end(), by_name);
		std::sort(native.begin(), native.end(), by_name);
		std::sort(sente.begin(), sente.end(), by_name);
		std::sort(ported.begin(), ported.end(), by_name);
		_AddSection(B_TRANSLATE("Made for air/OS"), B_TRANSLATE("Apps "
			"written for this system, on its own kits."), native, 3);
		_AddSection(B_TRANSLATE("Sente"), B_TRANSLATE("Native apps for "
			"Haiku and air/OS."), sente, 3);
		_AddSection(B_TRANSLATE("The Craft suite"), B_TRANSLATE("Office "
			"and creative apps from the ArtCraft team, ported to air/OS."),
			craft, 3);
		_AddSection(B_TRANSLATE("Brought to air/OS"),
			B_TRANSLATE("Apps and runtimes from other platforms."), ported, 3);
	} else if (fSection >= kSectionCategory
		&& fSection < kSectionCategory + int(Category::Count)) {
		for (const Listing& app : kCatalog) {
			if (app.InCategory(Category(fSection - kSectionCategory)))
				ids.push_back(app.id);
		}
		std::sort(ids.begin(), ids.end(), by_name);
		BString subtitle;
		BStringFormat(B_TRANSLATE("{0, plural, one{One app} other{# apps}}"))
			.Format(subtitle, ids.size());
		_AddSection(NULL, subtitle, ids, 3);
	} else if ((fSection == kSectionInstalled || fSection == kSectionUpdates)
		&& !the_store().Scanned()) {
		_AddEmptyState(the_store().Checking() ? B_TRANSLATE("Checking installed apps…")
			: B_TRANSLATE("Package status unavailable"),
			the_store().Checking() ? "" : B_TRANSLATE("Check for updates to try again."));
	} else if (fSection == kSectionInstalled) {
		for (const Listing& app : kCatalog) {
			if (app.hidden) continue;
			const AppStatus& status = the_store().Status(app.id);
			if (status.state != kAvailable || status.job == kRemoving)
				ids.push_back(app.id);
		}
		std::sort(ids.begin(), ids.end(), by_name);
		if (ids.empty()) {
			_AddEmptyState(B_TRANSLATE("No apps installed"),
				B_TRANSLATE("Apps you install from the store appear here."));
		} else {
			BString subtitle;
			BStringFormat(B_TRANSLATE("{0, plural, one{One installed app} other{# installed apps}}"))
				.Format(subtitle, ids.size());
			_AddSection(NULL, subtitle, ids, 1);
		}
	} else if (fSection == kSectionUpdates) {
		_AddUpdatesHeader();
		for (const Listing& app : kCatalog) {
			if (app.hidden) continue;
			const AppStatus& status = the_store().Status(app.id);
			if (status.state == kUpdatable) {
				ids.push_back(app.id);
			}
		}
		std::sort(ids.begin(), ids.end(), by_name);
		if (!ids.empty()) {
			FlowGrid* grid = new FlowGrid(1, 20 * em());
			for (const char* id : ids)
				grid->AddTile(new AppTile(id, kTileUpdate));
			fListPage->AddContent(grid);
		}
		_RefreshUpdatesHeader();
	}
	fListPage->ScrollTo(0, 0);
}


void
StoreWindow::_AddSection(const char* title, const char* subtitle,
	const std::vector<const char*>& ids, int32 columns)
{
	if (ids.empty() && title != NULL) return;
	BGroupView* heading = new BGroupView(B_VERTICAL, 0);
	BLayoutBuilder::Group<>(heading)
		.SetInsets(0, title != NULL && fListPage->GroupLayout()->CountItems()
			> 1 ? roundf(em()) : 0, 0, 0);
	if (title != NULL)
		heading->GroupLayout()->AddView(make_label(title, 1.3f, true));
	if (subtitle != NULL)
		heading->GroupLayout()->AddView(make_label(subtitle, 1.0f, false,
			true));
	fListPage->AddContent(heading);

	FlowGrid* grid = new FlowGrid(columns, 26 * em());
	tile_style style = columns == 1 ? kTileInstalled : kTileCard;
	for (const char* id : ids)
		grid->AddTile(new AppTile(id, style));
	fListPage->AddContent(grid);
}


void
StoreWindow::_AddEmptyState(const char* title, const char* text)
{
	BGroupView* empty = new BGroupView(B_VERTICAL, B_USE_HALF_ITEM_SPACING);
	BStringView* titleView = make_label(title, 1.3f, true);
	titleView->SetAlignment(B_ALIGN_CENTER);
	BStringView* textView = make_label(text, 1.0f, false, true);
	textView->SetAlignment(B_ALIGN_CENTER);
	BLayoutBuilder::Group<>(empty)
		.SetInsets(0, roundf(6 * em()), 0, 0)
		.Add(titleView)
		.Add(textView);
	fListPage->AddContent(empty);
}


void
StoreWindow::_AddUpdatesHeader()
{
	fUpdatesHeadline = make_label("", 1.3f, true);
	fUpdatesChecked = make_label("", 1.0f, false, true);
	fCheckButton = new BButton("check", B_TRANSLATE("Check for updates"),
		new BMessage(kMsgCheckUpdates));
	fUpdateAllButton = new BButton("update all", B_TRANSLATE("Update all"),
		new BMessage(kMsgUpdateAll));

	BGroupView* header = new BGroupView(B_HORIZONTAL);
	BLayoutBuilder::Group<>(header)
		.AddGroup(B_VERTICAL, 0, 1)
			.Add(fUpdatesHeadline)
			.Add(fUpdatesChecked)
		.End()
		.Add(fCheckButton)
		.Add(fUpdateAllButton);
	fListPage->AddContent(header);
}


void
StoreWindow::_RefreshUpdatesHeader()
{
	if (fUpdatesHeadline == NULL)
		return;

	int32 updates = the_store().CountUpdates();
	int32 updating = 0;
	for (const Listing& app : kCatalog) {
		if (app.hidden) continue;
		const AppStatus& status = the_store().Status(app.id);
		if (status.jobIsUpdate && (status.job == kDownloading
			|| status.job == kWaiting || status.job == kInstalling)) {
			updating++;
		}
	}
	BString headline;
	if (updating > 0) {
		BStringFormat(B_TRANSLATE("{0, plural, one{Updating one app} "
			"other{Updating # apps}}")).Format(headline, updating);
		headline << B_UTF8_ELLIPSIS;
	} else if (the_store().Checking()) {
		headline = B_TRANSLATE("Checking for updates");
		headline << B_UTF8_ELLIPSIS;
	} else if (updates == 0)
		headline = fOffline ? B_TRANSLATE("No updates in offline catalog")
			: B_TRANSLATE("All apps are up to date");
	else {
		BStringFormat(B_TRANSLATE("{0, plural, one{One update available} "
			"other{# updates available}}")).Format(headline, updates);
	}
	fUpdatesHeadline->SetText(headline);
	fUpdatesHeadline->SetToolTip(headline);

	BString checked;
	if (fOffline)
		checked = B_TRANSLATE("Using offline catalog");
	else if (fLastChecked != 0) {
		BString time;
		BTimeFormat().Format(time, fLastChecked, B_SHORT_TIME_FORMAT);
		checked = B_TRANSLATE("Last checked at %time%");
		checked.ReplaceFirst("%time%", time);
	} else
		checked = B_TRANSLATE("Updates are checked when the store opens.");
	fUpdatesChecked->SetText(checked);

	fUpdateAllButton->SetEnabled(updates > 0 && !the_store().Active());
	fCheckButton->SetEnabled(!the_store().Active());
}


// #pragma mark - detail page


void
StoreWindow::_BuildDetailPage(const char* id)
{
	fDetailPage->RemoveContent();
	fShots = NULL;
	fShotLabel = NULL;

	const Listing* app = find_app(id);
	fDetailPage->AddContent(new DetailHeader(id));

	if (app->ShotCount() > 0) {
		fShots = new ScreenshotView(id, app->ShotCount());
		fShots->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH,
			B_ALIGN_TOP));
		fDetailPage->AddContent(BSpaceLayoutItem::CreateVerticalStrut(
			roundf(em() * 0.5f)));
		fDetailPage->AddContent(fShots);
		if (app->ShotCount() > 1) {
			BMessage* previous = new BMessage(kMsgShot);
			previous->AddInt32("delta", -1);
			BMessage* next = new BMessage(kMsgShot);
			next->AddInt32("delta", 1);
			fShotLabel = make_label("");
			fShotLabel->SetAlignment(B_ALIGN_CENTER);
			fShotLabel->SetHighColor(dim_text_color());
			BGroupView* row = new BGroupView(B_HORIZONTAL);
			BLayoutBuilder::Group<>(row)
				.AddGlue()
				.Add(new BButton("previous", B_TRANSLATE("Previous"),
					previous))
				.Add(fShotLabel)
				.Add(new BButton("next", B_TRANSLATE("Next"), next))
				.Add(new BButton("enlarge", B_TRANSLATE("Enlarge…"), new BMessage(kMsgEnlarge)))
				.AddGlue();
			fDetailPage->AddContent(row);
			_UpdateShotLabel();
		}
	}

	BString version(B_TRANSLATE("Version %version% · %date%"));
	version.ReplaceFirst("%version%", app->version);
	version.ReplaceFirst("%date%", format_date(app->updated));

	BGroupView* text = new BGroupView(B_VERTICAL, B_USE_HALF_ITEM_SPACING);
	BLayoutBuilder::Group<>(text)
		.SetInsets(0, roundf(em() * 0.5f), 0, 0)
		.Add(make_label(B_TRANSLATE("What's new"), 1.2f, true))
		.Add(make_label(version, 1.0f, false, true))
		.Add(make_text(app->releaseNote))
		.AddStrut(roundf(em()))
		.Add(make_label(B_TRANSLATE("About this app"), 1.2f, true))
		.Add(make_text(app->about))
		.AddStrut(roundf(em()))
		.Add(make_label(B_TRANSLATE("Information"), 1.2f, true));
	fDetailPage->AddContent(text);

	const AppStatus& status = the_store().Status(id);
	BString installed = !the_store().Scanned() ? BString(B_TRANSLATE("Unknown"))
		: status.state == kAvailable
		? BString(B_TRANSLATE("Not installed")) : status.installedVersion;
	const char* rows[][2] = {
		{ B_TRANSLATE("Publisher"), app->publisher },
		{ B_TRANSLATE("Category"), app->category },
		{ B_TRANSLATE("Version"), app->version },
		{ B_TRANSLATE("Installed"), installed.String() },
		{ B_TRANSLATE("Download size"), NULL },
		{ B_TRANSLATE("Updated"), NULL },
		{ B_TRANSLATE("Package"), app->id },
	};
	BString size = format_size(app->bytes);
	BString date = format_date(app->updated);
	rows[4][1] = size.String();
	rows[5][1] = date.String();

	BGridView* grid = new BGridView(B_USE_DEFAULT_SPACING,
		B_USE_HALF_ITEM_SPACING);
	int32 row = 0;
	for (const auto& pair : rows) {
		BStringView* label = make_label(pair[0], 1.0f, false, true);
		// The label column is as narrow as its longest label, never less.
		label->SetExplicitMinSize(BSize(ceilf(label->StringWidth(pair[0])),
			B_SIZE_UNSET));
		grid->GridLayout()->AddView(label, 0, row);
		BStringView* value = make_label(pair[1]);
		value->SetToolTip(pair[1]);
		grid->GridLayout()->AddView(value, 1, row);
		row++;
	}
	grid->GridLayout()->SetColumnWeight(0, 0);
	grid->GridLayout()->SetColumnWeight(1, 1);
	fDetailPage->AddContent(grid);
	if (!app->dependencies.empty()) {
		BString deps(B_TRANSLATE("Requires "));
		int support = 0;
		bool first = true;
		for (const auto& dep : app->dependencies) {
			const Listing* item = find_app(dep);
			if (!item) {
				support++;
				continue;
			}
			if (!first) deps << ", ";
			deps << item->name;
			first = false;
		}
		if (support) {
			if (!first) deps << ", ";
			deps << support << (support == 1 ? " support package" : " support packages");
		}
		fDetailPage->AddContent(make_text(deps));
	}

	fDetailPage->ScrollTo(0, 0);
}


void
StoreWindow::_UpdateShotLabel()
{
	if (fShots == NULL || fShotLabel == NULL)
		return;
	BString label(B_TRANSLATE("%index% of %count%"));
	label.ReplaceFirst("%index%", BString() << fShots->Index() + 1);
	label.ReplaceFirst("%count%", BString() << fShots->Count());
	label << " · " << find_app(fDetailId)->Caption(fShots->Index());
	fShotLabel->SetExplicitPreferredSize(BSize(ceilf(fShotLabel->StringWidth(label)) + 2,
		B_SIZE_UNSET));
	fShotLabel->SetText(label);
	fShotLabel->SetToolTip(label);
}


// #pragma mark - state


const char*
StoreWindow::_CurrentApp()
{
	if (fShowingDetail)
		return fDetailId.String();
	for (BView* view = CurrentFocus(); view != NULL; view = view->Parent()) {
		AppTile* tile = dynamic_cast<AppTile*>(view);
		if (tile != NULL)
			return tile->Id();
	}
	return NULL;
}


const char*
StoreWindow::_IdFrom(BMessage* message)
{
	const char* id;
	if (message->FindString("id", &id) == B_OK)
		return id;
	return _CurrentApp();
}


void
StoreWindow::_AppsChanged()
{
	notify_app_changed(NULL);

	SidebarItem* updates = fSidebar->ItemForSection(kSectionUpdates);
	int32 count = the_store().CountUpdates();
	if (updates != NULL) {
		updates->SetBadge(count);
		fSidebar->InvalidateItem(fSidebar->IndexOf(updates));
	}
	_RefreshUpdatesHeader();
}


void
StoreWindow::_StartNext()
{
	if (!the_store().Active()) {
		if (!the_store().StartNext(this))
			_SetStatus(B_TRANSLATE("Could not start package operation."));
		else if (the_store().Active())
			_SetStatus(B_TRANSLATE("Checking dependencies…"));
	}
	_AppsChanged();
}


void
StoreWindow::_Finish()
{
	if (!the_store().Active()) return;
	auto job = the_store().Finish();
	if (fQuitConfirmed) {
		PostMessage(B_QUIT_REQUESTED);
		return;
	}
	if (job->operation == Operation::Refresh) {
		fOffline = !job->refreshed;
		if (!fOffline) fLastChecked = time(NULL);
		if (fShowingDetail && !find_app(fDetailId)) _Back();
	} else if (job->app >= 0) {
		_Notify(kCatalog[job->app].id, job->notice, job->failed);
	}
	_RebuildPages();
	_SetStatus(job->notice, !job->failed && !fOffline);
	if (job->failed)
		(new BAlert("airStore", job->notice, B_TRANSLATE("OK")))->Go(NULL);
	_StartNext();
}


void
StoreWindow::_SetStatus(const BString& text, bool temporary)
{
	fStatusText->SetText(text);
	fStatusText->SetToolTip(text);
	if (fStatusBar->IsHidden(fStatusBar))
		fStatusBar->Show();

	delete fStatusTimer;
	fStatusTimer = NULL;
	if (temporary) {
		BMessage clear(kMsgClearStatus);
		fStatusTimer = new BMessageRunner(BMessenger(this), &clear, kStatusTime, 1);
	}
}


void
StoreWindow::_Notify(const char* id, const BString& text, bool failure)
{
	// The status line says it in the window; a notification is for when the
	// window is behind others.
	if (IsActive())
		return;
	const Listing* app = find_app(id);
	BNotification notification(failure ? B_ERROR_NOTIFICATION
		: B_INFORMATION_NOTIFICATION);
	notification.SetGroup(B_TRANSLATE_SYSTEM_NAME("airStore"));
	notification.SetTitle(app->name);
	notification.SetContent(text);
	notification.SetMessageID(BString("appstore-") << id);
	notification.SetIcon(app_icon_bitmap(id, 32));
	notification.Send();
}


void
StoreWindow::_OpenApp(const char* id)
{
	const Listing* app = find_app(id);
	if (app == NULL || the_store().Status(id).state == kAvailable)
		return;

	const auto& path = the_store().Status(id).launchPath;
	if (path.IsEmpty() || the_store().IsBusy(id)) return;
	BEntry entry(path, true);
	entry_ref ref;
	team_id team = -1;
	status_t status = entry.GetRef(&ref);
	if (status == B_OK)
		status = be_roster->Launch(&ref, (BMessage*)NULL, &team);
	if (status == B_ALREADY_RUNNING) {
		if (team >= 0) be_roster->ActivateApp(team);
		return;
	}
	if (status == B_OK) return;
	BString text(app->name);
	text << B_TRANSLATE(" could not be opened. ") << strerror(status);
	BAlert* alert = new BAlert(B_TRANSLATE("Open"), text, B_TRANSLATE("OK"),
		NULL, NULL, B_WIDTH_AS_USUAL, B_INFO_ALERT);
	alert->SetShortcut(0, B_ESCAPE);
	alert->Go(NULL);
}


void
StoreWindow::_RebuildPages()
{
	if (fShowingDetail) {
		int32 shot = fShots ? fShots->Index() : 0;
		BPoint scroll = fDetailPage->Bounds().LeftTop();
		_BuildDetailPage(fDetailId);
		if (fShots && shot > 0) {
			fShots->Step(shot);
			_UpdateShotLabel();
		}
		fDetailPage->ScrollTo(scroll);
	}
	// Keep keyboard navigation on the same app if the feed was reordered.
	BString focused;
	if (!fShowingDetail && _CurrentApp())
		focused = _CurrentApp();
	BPoint scroll = fListPage->Bounds().LeftTop();
	_BuildListPage();
	fListPage->ScrollTo(scroll);
	if (!focused.IsEmpty()) {
		if (const Listing* app = find_app(focused)) {
			if (BView* tile = fListPage->FindView(app->name))
				tile->MakeFocus(true);
		}
	}
	_UpdateNavigation();
}


void
StoreWindow::_SaveSettings()
{
	BMessage settings;
	settings.AddRect("frame", Frame());
	settings.AddInt32("section", fSection);

	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK
		|| path.Append(kSettingsName) != B_OK) {
		return;
	}
	BFile file(path.Path(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (file.InitCheck() == B_OK)
		settings.Flatten(&file);
}


// #pragma mark - BWindow


bool
StoreWindow::QuitRequested()
{
	if (the_store().Active()) {
		if (fQuitConfirmed || the_store().Checking()) {
			fQuitConfirmed = true;
			the_store().CancelAll();
			_SetStatus(B_TRANSLATE("Waiting for the package operation to finish…"));
		} else if (!fQuitPending) {
			fQuitPending = true;
			BAlert* alert = new BAlert(B_TRANSLATE("Quit"),
				B_TRANSLATE("Quit after the current package transaction finishes? "
					"Unfinished and queued downloads will stop."),
				B_TRANSLATE("Quit"), B_TRANSLATE("Keep working"), NULL,
				B_WIDTH_AS_USUAL, B_OFFSET_SPACING, B_WARNING_ALERT);
			alert->SetShortcut(1, B_ESCAPE);
			alert->Go(new BInvoker(new BMessage(kMsgQuitReply), this));
		}
		return false;
	}
	_SaveSettings();
	return true;
}


void
StoreWindow::MenusBeginning()
{
	BWindow::MenusBeginning();

	fBackItem->SetEnabled(fShowingDetail || !fSearchText.IsEmpty());

	const char* id = _CurrentApp();
	const AppStatus* status = id != NULL ? &the_store().Status(id) : NULL;
	bool busy = id != NULL && the_store().IsBusy(id);
	fOpenItem->SetEnabled(status != NULL && !busy
		&& status->state != kAvailable && !status->launchPath.IsEmpty());
	fInstallItem->SetEnabled(status != NULL && !busy
		&& status->state == kAvailable);
	fUpdateItem->SetEnabled(status != NULL && !busy
		&& status->state == kUpdatable);
	fStopItem->SetEnabled(status != NULL
		&& (status->job == kWaiting || status->job == kDownloading) && !status->canceling);
	fRemoveItem->SetEnabled(id && the_store().CanRemove(id));
	fRefreshItem->SetEnabled(!the_store().Active());
	fUpdateAllItem->SetEnabled(!the_store().Active() && the_store().CountUpdates() > 0);

	for (BMenuItem* item : fSectionItems) {
		int32 section = item->Message()->GetInt32("section", -1);
		item->SetMarked(!fShowingDetail && fSearchText.IsEmpty()
			&& section == fSection);
	}
}


void
StoreWindow::ScreenChanged(BRect frame, color_space mode)
{
	BWindow::ScreenChanged(frame, mode);
	// The display's scale may have changed: icons are drawn per scale and
	// cached by size, so a redraw is enough.
	for (int32 i = 0; i < CountChildren(); i++)
		ChildAt(i)->Invalidate();
	_RebuildPages();
}


void
StoreWindow::DispatchMessage(BMessage* message, BHandler* target)
{
	bool tab = message->what == B_KEY_DOWN && message->GetString("bytes", "")[0] == B_TAB;
	BWindow::DispatchMessage(message, target);
	if (!tab || !CurrentFocus()) return;
	auto* page = fShowingDetail ? fDetailPage : fListPage;
	for (auto* view = CurrentFocus(); view; view = view->Parent()) {
		if (view != page) continue;
		BRect focus = CurrentFocus()->ConvertToScreen(CurrentFocus()->Bounds());
		page->ConvertFromScreen(&focus);
		if (focus.bottom > page->Bounds().bottom)
			page->ScrollBy(0, focus.bottom - page->Bounds().bottom);
		else if (focus.top < page->Bounds().top)
			page->ScrollBy(0, focus.top - page->Bounds().top);
		break;
	}
}


void
StoreWindow::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgSidebar:
		{
			int32 index = fSidebar->CurrentSelection();
			SidebarItem* item = index >= 0
				? static_cast<SidebarItem*>(fSidebar->ItemAt(index)) : NULL;
			if (item != NULL && !item->IsHeader())
				_ShowSection(item->Section(), true);
			break;
		}

		case kMsgShowSection:
			_ShowSection(message->GetInt32("section", kSectionDiscover),
				false);
			break;

		case kMsgShowApp:
		{
			const char* id;
			if (message->FindString("id", &id) == B_OK)
				_ShowApp(id);
			break;
		}

		case kMsgBack:
			_Back();
			break;

		case kMsgSearchChanged:
			if (!fIgnoreSearch)
				_Search(fSearch->Text());
			break;

		case kMsgFocusSearch:
			fSearch->MakeFocus(true);
			fSearch->TextView()->SelectAll();
			break;

		case kMsgInstall:
		case kMsgUpdate:
			if (!fQuitConfirmed && the_store().Queue(_IdFrom(message), message->what == kMsgUpdate))
				_StartNext();
			break;

		case kMsgRemove:
		{
			const char* id = _IdFrom(message);
			if (!find_app(id) || !the_store().CanRemove(id)) break;
			if (the_store().Start(Operation::Remove, this, id))
				_SetStatus(B_TRANSLATE("Checking removal…"));
			else
				_SetStatus(B_TRANSLATE("Could not start package operation."));
			_AppsChanged();
			break;
		}

		case kMsgStop:
			if (the_store().Stop(_IdFrom(message)))
				_AppsChanged();
			break;

		case kMsgOpen:
		{
			const char* id = _IdFrom(message);
			if (id != NULL)
				_OpenApp(id);
			break;
		}

		case kMsgUpdateAll:
			if (!the_store().Active() && !fQuitConfirmed) {
				for (const auto& app : kCatalog)
					if (!app.hidden) the_store().Queue(app.id, true);
				_StartNext();
			}
			break;

		case kMsgCheckUpdates:
			if (the_store().Active() || fQuitConfirmed) break;
			if (the_store().Start(Operation::Refresh, this))
				_SetStatus(B_TRANSLATE("Refreshing catalog…"));
			else
				_SetStatus(B_TRANSLATE("Could not start package operation."));
			_AppsChanged();
			break;

		case kProgress:
			the_store().Progress(message->GetInt32("percent", -1));
			_SetStatus(message->GetString("text", ""));
			notify_app_changed(the_store().ActiveId());
			break;

		case kDone:
			_Finish();
			break;

		case kMsgEnlarge:
			if (fShowingDetail && fShots && !fGallery) {
				fGallery = true;
				ShowGallery(*find_app(fDetailId), fShots->Index(), this);
			}
			break;

		case kGalleryClosed:
			fGallery = false;
			if (fShowingDetail && fShots && fDetailId == message->GetString("id", "")) {
				fShots->Step(message->GetInt32("shot", 0) - fShots->Index());
				_UpdateShotLabel();
			}
			break;

		case kMsgClearStatus:
			if (!fStatusTimer) break;
			delete fStatusTimer;
			fStatusTimer = NULL;
			if (!fStatusBar->IsHidden(fStatusBar))
				fStatusBar->Hide();
			break;

		case kMsgShot:
			if (fShots != NULL) {
				fShots->Step(message->GetInt32("delta", 1));
				_UpdateShotLabel();
			}
			break;

		case kMsgQuitReply:
			fQuitPending = false;
			if (message->GetInt32("which", 1) == 0) {
				fQuitConfirmed = true;
				PostMessage(B_QUIT_REQUESTED);
			}
			break;

		case B_COLORS_UPDATED:
		{
			// Labels drawn in derived colors pick up the new appearance.
			flush_icon_cache();
			_RebuildPages();
			BWindow::MessageReceived(message);
			break;
		}

		default:
			BWindow::MessageReceived(message);
			break;
	}
}
