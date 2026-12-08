#include "Artwork.h"
#include "ResultsViewport.h"

#include <Application.h>
#include <Button.h>
#include <CardLayout.h>
#include <CardView.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
#include <ListView.h>
#include <ScrollView.h>
#include <StringItem.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <Screen.h>
#include <SeparatorView.h>
#include <StatusBar.h>
#include <String.h>
#include <StringView.h>
#include <TabView.h>
#include <TextControl.h>
#include <TextView.h>
#include <algorithm>
#include <cmath>

namespace {
enum {
	kDetails = 'dtls', kBack = 'back', kGo = 'goto', kFind = 'find',
	kFilter = 'fltr', kStart = 'strt', kCancel = 'cncl', kTick = 'tick',
	kReset = 'rset', kShot = 'shot', kEnlarge = 'zoom', kReflow = 'flow', kCategory = 'ctgy'
};
enum Section { Browse, Updates, Installed };
enum InstallState { Available, Older, Current };
const char* const sections[] = {"Browse", "Updates", "Installed"};

BMessage* Command(uint32 what, int value)
{
	BMessage* message = new BMessage(what);
	message->AddInt32("app", value);
	return message;
}

BStringView* Label(const char* text, float scale = 1, bool bold = false)
{
	auto* view = new BStringView(text, text);
	BFont font(bold ? be_bold_font : be_plain_font);
	font.SetSize(font.Size() * scale);
	view->SetFont(&font);
	view->SetExplicitMinSize(BSize(ceilf(font.StringWidth(text)) + 2, B_SIZE_UNSET));
	view->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	return view;
}

BTextView* Paragraph(const char* text)
{
	auto* view = new BTextView("Description");
	view->MakeEditable(false);
	view->MakeSelectable(false);
	view->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	view->SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
	view->SetHighUIColor(B_PANEL_TEXT_COLOR);
	rgb_color ink = ui_color(B_PANEL_TEXT_COLOR);
	view->SetFontAndColor(be_plain_font, B_FONT_ALL, &ink);
	view->SetInsets(0, 0, 0, 0);
	view->SetText(text);
	return view;
}

void Empty(BGroupView* group)
{
	while (BView* child = group->ChildAt(0)) {
		child->RemoveSelf();
		delete child;
	}
}

float Unit() { return be_plain_font->Size(); }

int CatalogColumns(float windowWidth)
{
	// Leave room for the sidebar and an operable pair of native buttons on each card.
	return std::clamp(int((windowWidth / Unit() - 12) / 26), 1, 3);
}

class CategoryItem : public BStringItem {
public:
	using BStringItem::BStringItem;
	void Update(BView* owner, const BFont* font) override
	{
		BStringItem::Update(owner, font);
		SetHeight(Height() + ceilf(font->Size() * .65f));
	}
};

class StoreWindow : public BWindow {
public:
	StoreWindow(const Artwork& artwork);
	~StoreWindow() override;
	void MessageReceived(BMessage*) override;
	void DispatchMessage(BMessage*, BHandler*) override;
	void FrameResized(float width, float height) override;
private:
	BGroupView* Identity(int app, float iconSize, float titleSize);
	BButton* Action(int app);
	BGroupView* Card(int app);
	BGroupView* Row(int app, Section section);
	void AddCardIdentity(BGroupLayout* header, int app);
	void Refresh();
	void Populate(Section section, bool resetPosition = false);
	void Detail();
	void GoBack();
	void Navigate(Section section);
	void Transfer(int app);
	void StopTransfer(bool finished);
	void UpdateProgress();
	void SetShot(int shot);

	const Artwork& fArt;
	InstallState fState[kAppCount] = {Available, Older};
	BTabView* fTabs;
	BCardView* fPages;
	ResultsViewport* fResults[3];
	BListView* fCategories;
	BStringView* fBrowseHeading;
	Category fCategory = Category::All;
	BGroupView* fDetail;
	BTextControl* fSearch;
	BMenuItem* fBackItem;
	BStringView* fNotice;
	BStatusBar* fProgress;
	BButton* fCancel;
	Picture* fPreview = nullptr;
	BStringView* fCaption = nullptr;
	int fDetailApp = -1;
	int fShot = 0;
	int fTransfer = -1;
	int fStep = 0;
	int32 fGeneration = 0;
	std::unique_ptr<BMessageRunner> fTimer;
	bool fCompact = false;
	int fColumns = 2;
};

StoreWindow::StoreWindow(const Artwork& art)
	: BWindow(BRect(100, 100, 1099, 749), "airStore", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE), fArt(art)
{
	fColumns = CatalogColumns(Bounds().Width());
	fCompact = Bounds().Width() < 50 * Unit();
	auto* bar = new BMenuBar("Menu");
	auto* store = new BMenu("Store");
	store->AddItem(new BMenuItem("Reset preview", new BMessage(kReset)));
	store->AddSeparatorItem();
	store->AddItem(new BMenuItem("Quit", new BMessage(B_QUIT_REQUESTED), 'Q'));
	bar->AddItem(store);
	auto* go = new BMenu("Go");
	fBackItem = new BMenuItem("Back", new BMessage(kBack), '[');
	go->AddItem(fBackItem);
	go->AddSeparatorItem();
	for (int i = 0; i < 3; i++)
		go->AddItem(new BMenuItem(sections[i], Command(kGo, i), '1' + i));
	go->AddSeparatorItem();
	go->AddItem(new BMenuItem("Find apps", new BMessage(kFind), 'F'));
	bar->AddItem(go);

	fPages = new BCardView("Pages");
	fPages->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
	fTabs = new BTabView("Store sections");
	fTabs->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
	fSearch = new BTextControl("Search", "Search", "", nullptr);
	fSearch->SetModificationMessage(new BMessage(kFilter));
	fSearch->SetExplicitMinSize(BSize(13 * Unit(), B_SIZE_UNSET));
	fSearch->SetExplicitPreferredSize(BSize(17 * Unit(), B_SIZE_UNSET));
	const char* headings[] = {"Browse apps", "Available updates", "Installed apps"};
	for (int i = 0; i < 3; i++) {
		auto* page = new BGroupView(sections[i], B_VERTICAL);
		auto layout = BLayoutBuilder::Group<>(page).SetInsets(B_USE_WINDOW_SPACING);
		auto* results = new ResultsViewport();
		fResults[i] = results;
		auto* scroller = new BScrollView("Scroll apps", results, 0, false, true, B_NO_BORDER);
		if (i == Browse) {
			fCategories = new BListView("Categories");
			float width = 0;
			for (int c = 0; c < static_cast<int>(Category::Count); c++) {
				int count = 0;
				for (const Listing& entry : kCatalog)
					if (entry.InCategory(static_cast<Category>(c))) count++;
				BString label;
				label.SetToFormat("%s (%d)", kCategories[c], count);
				fCategories->AddItem(new CategoryItem(label));
				width = std::max(width, ceilf(be_plain_font->StringWidth(label)) + 14);
			}
			fCategories->SetSelectionMessage(new BMessage(kCategory));
			fCategories->Select(0);
			auto* sidebar = new BGroupView("Category sidebar", B_VERTICAL);
			sidebar->SetExplicitMinSize(BSize(width + 4, B_SIZE_UNSET));
			sidebar->SetExplicitMaxSize(BSize(width + 4, B_SIZE_UNLIMITED));
			BLayoutBuilder::Group<>(sidebar)
				.Add(Label("Categories", 1.1f, true), 0)
				.Add(new BScrollView("Browse categories", fCategories, 0, false, false, B_PLAIN_BORDER));
			fBrowseHeading = Label(headings[i], 1.65f, true);
			layout.AddGroup(B_HORIZONTAL, B_USE_WINDOW_SPACING)
				.Add(sidebar, 0)
				.AddGroup(B_VERTICAL)
					.AddGroup(B_HORIZONTAL)
						.Add(fBrowseHeading, 1).Add(fSearch, 0).End()
					.Add(scroller, 1);
		} else {
			layout.Add(Label(headings[i], 1.65f, true), 0).Add(scroller, 1);
		}
		fTabs->AddTab(page);
	}
	fDetail = new BGroupView("App details", B_VERTICAL);
	fPages->CardLayout()->AddView(fTabs);
	fPages->CardLayout()->AddView(fDetail);
	fNotice = new BStringView("Store status", "Preview catalog · Installs are simulated");
	fNotice->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	fProgress = new BStatusBar("Transfer progress");
	fProgress->SetExplicitMinSize(BSize(10 * Unit(), B_SIZE_UNSET));
	fCancel = new BButton("Cancel", new BMessage(kCancel));
	BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
		.Add(bar)
		.AddGroup(B_VERTICAL, B_USE_HALF_ITEM_SPACING)
			.SetInsets(B_USE_WINDOW_SPACING)
			.Add(fPages, 1)
			.AddGroup(B_HORIZONTAL)
				.Add(fNotice, 1).Add(fProgress, 0).Add(fCancel, 0);
	fProgress->Hide();
	fCancel->Hide();
	fBackItem->SetEnabled(false);
	fPages->CardLayout()->SetVisibleItem(int32(0));
	Refresh();
	fTabs->Select(Browse);
	fSearch->MakeFocus();
	CenterOnScreen();
}

BGroupView* StoreWindow::Identity(int app, float size, float title)
{
	auto* group = new BGroupView(B_HORIZONTAL);
	BLayoutBuilder::Group<>(group)
		.Add(new Picture("App icon", fArt.icons[app].get(), app, size * Unit(), PictureMode::Icon), 0)
		.AddGroup(B_VERTICAL, 0)
			.Add(Label(kCatalog[app].name, title, true))
			.Add(Label(kCatalog[app].category));
	return group;
}

BButton* StoreWindow::Action(int app)
{
	const char* label = "Install";
	if (app == fTransfer) label = fStep < 20 ? "Downloading…" : "Installing…";
	else if (fState[app] == Older) label = "Update";
	else if (fState[app] == Current) label = "Installed";
	auto* button = new BButton("Package action", label, Command(kStart, app));
	button->SetEnabled(fTransfer < 0 && fState[app] != Current);
	return button;
}

void StoreWindow::AddCardIdentity(BGroupLayout* header, int app)
{
	BFont title(be_bold_font);
	title.SetSize(1.4f * Unit());
	BLayoutBuilder::Group<>(header)
		.Add(new Picture("App icon", fArt.icons[app].get(), app, 3.3f * Unit(), PictureMode::Icon), 0)
		.AddGroup(B_VERTICAL, 0)
			.Add(new CardLabel(kCatalog[app].name, title))
			.Add(new CardLabel(kCatalog[app].category, *be_plain_font));
}

BGroupView* StoreWindow::Card(int app)
{
	auto* card = new AppCard(app);
	const Listing& item = kCatalog[app];
	auto* image = new Picture("App preview", fArt.previews[app].get(), app, 13.5f * Unit(),
		PictureMode::Preview, kDetails);
	image->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, 13.5f * Unit()));
	image->SetToolTip("View app details");
	auto layout = BLayoutBuilder::Group<>(card);
	layout.SetInsets(B_USE_WINDOW_SPACING).Add(image, 0);
	AddCardIdentity(layout.AddGroup(B_HORIZONTAL).Layout(), app);
	layout.Add(new CardLabel(item.tagline, *be_plain_font), 0)
		.AddGroup(B_HORIZONTAL)
			.Add(new BButton("View details", Command(kDetails, app)))
			.AddGlue().Add(Action(app));
	return card;
}

BGroupView* StoreWindow::Row(int app, Section section)
{
	auto* row = new AppCard(app);
	auto layout = BLayoutBuilder::Group<>(row);
	auto header = layout.SetInsets(B_USE_WINDOW_SPACING).AddGroup(B_HORIZONTAL);
	AddCardIdentity(header.AddGroup(B_HORIZONTAL).Layout(), app);
	header.AddGlue()
		.Add(new BButton("View details", Command(kDetails, app))).Add(Action(app));
	BString note;
	if (section == Updates)
		note.SetToFormat("Version 43 · build 13  →  build 14     ·     %s", kCatalog[app].size);
	else
		note.SetToFormat("Installed version %s", fState[app] == Older ? "43 · build 13" : kCatalog[app].version);
	layout.Add(new CardLabel(kCatalog[app].tagline, *be_plain_font))
		.Add(new CardLabel(note, *be_plain_font));
	if (section == Updates) {
		auto* release = Paragraph(kCatalog[app].releaseNote);
		release->SetViewColor(row->ViewColor());
		release->SetLowColor(row->ViewColor());
		layout.Add(new CardLabel("What’s new", *be_bold_font)).Add(release, 0);
	}
	return row;
}

void StoreWindow::Populate(Section section, bool resetPosition)
{
	auto* list = new BGroupView("App list", B_VERTICAL, B_USE_WINDOW_SPACING);
	int count = 0;
	BGroupView* row = nullptr;
	for (int app = 0; app < kAppCount; app++) {
		const auto& entry = kCatalog[app];
		if (section == Browse) {
			if (!entry.InCategory(fCategory)) continue;
			BString keywords(entry.name);
			keywords << " " << entry.category << " " << entry.tagline;
			if (*fSearch->Text() && keywords.IFindFirst(fSearch->Text()) < 0) continue;
			if (count % fColumns == 0) {
				row = new BGroupView("Catalog row", B_HORIZONTAL, B_USE_WINDOW_SPACING);
				list->GroupLayout()->AddView(row);
			}
			row->GroupLayout()->AddView(Card(app));
		} else {
			if (section == Updates && fState[app] != Older) continue;
			if (section == Installed && fState[app] == Available) continue;
			list->GroupLayout()->AddView(Row(app, section));
		}
		count++;
	}
	if (row && count % fColumns != 0) {
		for (int i = count % fColumns; i < fColumns; i++)
			BLayoutBuilder::Group<>(row).AddGlue();
	}
	if (!count) {
		const char* empty[] = {"No apps match your search.", "Your apps are up to date.", "No apps installed."};
		list->GroupLayout()->AddView(Label(empty[section], 1.12f));
	}
	fResults[section]->SetContents(list, resetPosition);
}

void StoreWindow::Refresh()
{
	for (Section section : {Browse, Updates, Installed}) Populate(section);
	BString updates("Updates");
	if (fState[1] == Older) updates << " (1)";
	fTabs->TabAt(Updates)->SetLabel(updates);
	fTabs->Invalidate();
	if (fDetailApp >= 0) Detail();
}

void StoreWindow::SetShot(int index)
{
	int count = kCatalog[fDetailApp].ShotCount();
	fShot = (index + count) % count;
	fPreview->LoadShot(fShot);
	BString caption;
	caption.SetToFormat("%d of %d   ·   %s", fShot + 1, count, kCatalog[fDetailApp].captions[fShot]);
	fCaption->SetText(caption);
}

void StoreWindow::Detail()
{
	Empty(fDetail);
	const int app = fDetailApp;
	const Listing& item = kCatalog[app];
	BString back("Back to ");
	back << sections[fTabs->Selection()];
	BString meta("Version ");
	meta << item.version << "     ·     " << item.size << "     ·     air/OS";
	fPreview = new Picture("Screenshot", nullptr, app, 8 * Unit(), PictureMode::Preview, kEnlarge);
	fPreview->SetToolTip("Enlarge screenshot");
	fCaption = new BStringView("Screenshot caption", "");
	fCaption->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	auto* content = new BGroupView("Listing", B_VERTICAL);
	fDetail->GroupLayout()->AddView(content);
	auto layout = BLayoutBuilder::Group<>(content);
	layout.SetInsets(B_USE_WINDOW_SPACING)
		.AddGroup(B_HORIZONTAL)
			.Add(new BButton(back.String(), new BMessage(kBack)))
			.AddGlue().End()
		.AddGroup(B_HORIZONTAL)
			.Add(Identity(app, 4, 1.9f)).AddGlue().Add(Action(app)).End()
		.Add(new BSeparatorView(B_HORIZONTAL), 0);
	auto* gallery = new BGroupView("Screenshots", B_VERTICAL, B_USE_HALF_ITEM_SPACING);
	BLayoutBuilder::Group<>(gallery)
		.Add(Label("Screenshots", 1.1f, true), 0)
		.Add(fPreview, 1)
		.Add(fCaption, 0)
		.AddGroup(B_HORIZONTAL)
			.Add(ShotButton(false, Command(kShot, -1)))
			.Add(ShotButton(true, Command(kShot, 1)))
			.AddGlue().Add(new BButton("Enlarge…", new BMessage(kEnlarge)));
	if (fCompact) {
		BString date("Last Updated   ");
		date << item.updated;
		layout.Add(Label(meta)).Add(Label(date)).Add(Paragraph(item.about), 0)
			.Add(Label("What’s new", 1, true), 0).Add(Paragraph(item.releaseNote), 0)
			.Add(gallery, 1);
	} else {
		auto* info = new BGroupView("App information", B_VERTICAL, B_USE_HALF_ITEM_SPACING);
		info->SetExplicitMaxSize(BSize(24 * Unit(), B_SIZE_UNLIMITED));
		BLayoutBuilder::Group<>(info)
			.Add(Label("About", 1.1f, true), 0)
			.Add(Paragraph(item.about), 0)
			.AddStrut(B_USE_DEFAULT_SPACING)
			.Add(Label("What’s new", 1.1f, true), 0)
			.Add(Paragraph(item.releaseNote), 0)
			.AddStrut(B_USE_DEFAULT_SPACING)
			.Add(Label("App information", 1.1f, true), 0)
			.AddGrid(B_USE_DEFAULT_SPACING, B_USE_HALF_ITEM_SPACING)
				.Add(Label("Version"), 0, 0).Add(Label(item.version), 1, 0)
				.Add(Label("Download"), 0, 1).Add(Label(item.size), 1, 1)
				.Add(Label("System"), 0, 2).Add(Label("air/OS"), 1, 2)
				.Add(Label("Last Updated"), 0, 3).Add(Label(item.updated), 1, 3).End()
			.AddGlue();
		layout.AddGroup(B_HORIZONTAL, B_USE_WINDOW_SPACING)
			.Add(gallery, 2.2f).Add(new BSeparatorView(B_VERTICAL), 0).Add(info, 1);
	}
	SetShot(fShot);
	fPages->CardLayout()->SetVisibleItem(int32(1));
	fBackItem->SetEnabled(true);
}

void StoreWindow::GoBack()
{
	fPages->CardLayout()->SetVisibleItem(int32(0));
	fDetailApp = -1;
	Empty(fDetail);
	fBackItem->SetEnabled(false);
}

void StoreWindow::Navigate(Section section)
{
	GoBack();
	fTabs->Select(section);
}

void StoreWindow::UpdateProgress()
{
	const char* name = kCatalog[fTransfer].name;
	BString notice;
	if (fStep < 20)
		notice.SetToFormat("Downloading %s · %d%%", name, fStep * 5);
	else notice.SetToFormat("Installing %s…", name);
	fNotice->SetText(notice);
	fProgress->SetTo(fStep < 20 ? fStep * 5 : 100);
	fCancel->SetEnabled(fStep < 20);
}

void StoreWindow::Transfer(int app)
{
	if (fTransfer >= 0 || fState[app] == Current) return;
	fTransfer = app;
	fStep = 0;
	BMessage tick(kTick);
	tick.AddInt32("generation", ++fGeneration);
	fTimer = std::make_unique<BMessageRunner>(BMessenger(this), &tick, 350000);
	if (fTimer->InitCheck() != B_OK) {
		fTimer.reset();
		fTransfer = -1;
		fNotice->SetText("Could not start the preview. Try again.");
		return;
	}
	fProgress->Show();
	fCancel->Show();
	UpdateProgress();
	Refresh();
}

void StoreWindow::StopTransfer(bool finished)
{
	fTimer.reset();
	BString note(kCatalog[fTransfer].name);
	if (finished) {
		note << (fState[fTransfer] == Older ? " updated" : " installed");
		fState[fTransfer] = Current;
	} else note << " download canceled";
	fTransfer = -1;
	fProgress->Hide();
	fCancel->Hide();
	note << " · Preview catalog";
	fNotice->SetText(note);
	Refresh();
}

void StoreWindow::MessageReceived(BMessage* message)
{
	int32 value = message->GetInt32("app", -1);
	switch (message->what) {
		case kDetails:
			if (value >= 0 && value < kAppCount) { fDetailApp = value; fShot = 0; Detail(); }
			break;
		case kBack: GoBack(); break;
		case kGo: if (value >= 0 && value < 3) Navigate(static_cast<Section>(value)); break;
		case kFind: Navigate(Browse); fSearch->MakeFocus(); fSearch->TextView()->SelectAll(); break;
		case kCategory: {
			int32 selected = fCategories->CurrentSelection();
			if (selected < 0 || selected >= static_cast<int>(Category::Count)) break;
			fCategory = static_cast<Category>(selected);
			fBrowseHeading->SetText(selected == 0 ? "Browse apps" : kCategories[selected]);
			Populate(Browse, true);
			break;
		}
		case kFilter: Populate(Browse, true); break;
		case kShot: if (fDetailApp >= 0) SetShot(fShot + value); break;
		case kEnlarge: if (fDetailApp >= 0) ShowGallery(fDetailApp, fShot, this); break;
		case kGalleryClosed:
			if (value == fDetailApp && value >= 0) SetShot(message->GetInt32("shot", 0));
			break;
		case kStart: if (value >= 0 && value < kAppCount) Transfer(value); break;
		case kCancel: if (fTransfer >= 0 && fStep < 20) StopTransfer(false); break;
		case kTick:
			if (fTransfer < 0 || message->GetInt32("generation", -1) != fGeneration) break;
			if (++fStep >= 26) StopTransfer(true);
			else { UpdateProgress(); if (fStep == 20) Refresh(); }
			break;
		case kReset:
			if (fTransfer >= 0) StopTransfer(false);
			std::fill_n(fState, kAppCount, Available);
			fState[1] = Older;
			fCategories->Select(0);
			fSearch->SetText("");
			fResults[Browse]->ScrollTo(0, 0);
			fNotice->SetText("Preview catalog · Installs are simulated");
			Navigate(Browse);
			Refresh();
			break;
		case kReflow:
			Populate(Browse);
			if (fDetailApp >= 0) Detail();
			break;
		default: BWindow::MessageReceived(message);
	}
}

StoreWindow::~StoreWindow()
{
	while (BListItem* item = fCategories->RemoveItem(int32(0))) delete item;
}

void StoreWindow::DispatchMessage(BMessage* message, BHandler* target)
{
	bool tab = message->what == B_KEY_DOWN && message->GetString("bytes", "")[0] == B_TAB;
	BWindow::DispatchMessage(message, target);
	if (tab && fDetailApp < 0 && fTabs->Selection() >= 0)
		fResults[fTabs->Selection()]->RevealFocus(CurrentFocus());
}

void StoreWindow::FrameResized(float width, float height)
{
	BWindow::FrameResized(width, height);
	bool compact = width < Unit() * 50;
	int columns = CatalogColumns(width);
	if (compact != fCompact || columns != fColumns) {
		fColumns = columns;
		fCompact = compact;
		PostMessage(kReflow);
	}
}
} // namespace

class StoreApp : public BApplication {
public:
	StoreApp() : BApplication("application/x-vnd.airOS-airStore") {}
	void ReadyToRun() override
	{
		fArt.Load();
		(new StoreWindow(fArt))->Show();
	}
private:
	Artwork fArt;
};

int main()
{
	StoreApp app;
	app.Run();
	return 0;
}
