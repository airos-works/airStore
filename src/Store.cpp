#include "Artwork.h"
#include "ResultsViewport.h"

#include "Packages.h"

#include <Alert.h>
#include <Application.h>
#include <curl/curl.h>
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
	kFilter = 'fltr', kStart = 'strt', kCancel = 'cncl', kRemove = 'rmve',
	kRefresh = 'rfsh', kShot = 'shot', kEnlarge = 'zoom', kReflow = 'flow', kCategory = 'ctgy'
};
enum Section { Browse, Updates, Installed };

const char* const sections[] = {"Browse", "Updates", "Installed"};

BMessage* Command(uint32 what, int value)
{
	BMessage* message = new BMessage(what);
	message->AddInt32("app", value);
	if (what == kStart || what == kRemove || what == kDetails)
		message->AddString("id", kCatalog[value].id);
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
	StoreWindow(Artwork& artwork);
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
	void Start(Operation op, int app = -1);
	void Finish();
	void Notice(const BString& text);
	bool QuitRequested() override;
	void SetShot(int shot);

	Artwork& fArt;
	std::vector<InstalledApp> fState;
	bool fScanned = false;
	bool fGallery = false;
	bool fDeferred = false;
	bool fQuitting = false;
	BMenuItem* fRefresh;
	std::unique_ptr<PackageJob> fJob;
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
	bool fCompact = false;
	int fColumns = 2;
};

StoreWindow::StoreWindow(Artwork& art)
	: BWindow(BRect(100, 100, 1099, 749), "airStore", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE), fArt(art)
{
	fColumns = CatalogColumns(Bounds().Width());
	fCompact = Bounds().Width() < 50 * Unit();
	auto* bar = new BMenuBar("Menu");
	auto* store = new BMenu("Store");
	fState.resize(AppCount());
	fRefresh = new BMenuItem("Refresh catalog", new BMessage(kRefresh), 'R');
	store->AddItem(fRefresh);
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
	fNotice = new BStringView("Store status", "Checking for updates…");
	fNotice->SetExplicitMinSize(BSize(10 * Unit(), B_SIZE_UNSET));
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
	PostMessage(kRefresh);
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
	const auto& state = fState[app];
	const bool installed = !state.version.IsEmpty();
	const bool update = state.OlderThan(kCatalog[app]);
	const char* label = !fScanned ? "Checking…" : update ? "Update" : installed ? "Installed" : "Install";
	if (fJob && app == fJob->app) label = "Working…";
	auto* button = new BButton("Package action", label, Command(kStart, app));
	button->SetEnabled(!fJob && fScanned && (!installed || update));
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
	auto* image = new Picture("App preview", item.ShotCount() ? fArt.previews[app].get() : fArt.icons[app].get(), app, 13.5f * Unit(),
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
		note << fState[app].version << "  →  " << kCatalog[app].version << "  ·  " << kCatalog[app].size;
	else
		note << "Installed version " << fState[app].version;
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
	for (int app = 0; app < AppCount(); app++) {
		const auto& entry = kCatalog[app];
		if (entry.hidden) continue;
		if (section == Browse) {
			if (!entry.InCategory(fCategory)) continue;
			BString keywords(entry.name);
			keywords << " " << entry.category << " " << entry.tagline << " " << entry.publisher << " " << entry.id << " " << entry.about;
			if (*fSearch->Text() && keywords.IFindFirst(fSearch->Text()) < 0) continue;
			if (count % fColumns == 0) {
				row = new BGroupView("Catalog row", B_HORIZONTAL, B_USE_WINDOW_SPACING);
				list->GroupLayout()->AddView(row);
			}
			row->GroupLayout()->AddView(Card(app));
		} else {
			if (section == Updates && !fState[app].OlderThan(entry)) continue;
			if (section == Installed && fState[app].version.IsEmpty()) continue;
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
		list->GroupLayout()->AddView(Label(section != Browse && !fScanned
			? (fJob ? "Checking installed apps…" : "Package status unavailable") : empty[section], 1.12f));
	}
	fResults[section]->SetContents(list, resetPosition);
}

void StoreWindow::Refresh()
{
	for (Section section : {Browse, Updates, Installed}) Populate(section);
	BString updates("Updates");
	int count = 0;
	for (int i = 0; i < AppCount(); ++i)
		if (!kCatalog[i].hidden && fState[i].OlderThan(kCatalog[i])) ++count;
	if (count) updates << " (" << count << ")";
	fTabs->TabAt(Updates)->SetLabel(updates);
	fTabs->Invalidate();
	if (fDetailApp >= 0) Detail();
}

void StoreWindow::SetShot(int index)
{
	int count = kCatalog[fDetailApp].ShotCount();
	if (count == 0) return;
	fShot = (index + count) % count;
	fPreview->LoadShot(fShot);
	BString caption;
	caption.SetToFormat("%d of %d   ·   %s", fShot + 1, count, kCatalog[fDetailApp].Caption(fShot));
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
	meta << item.version << "     ·     " << item.size << "     ·     " << item.publisher;
	auto* content = new BGroupView("Listing", B_VERTICAL);
	fDetail->GroupLayout()->AddView(content);
	auto layout = BLayoutBuilder::Group<>(content);
	layout.SetInsets(B_USE_WINDOW_SPACING)
		.AddGroup(B_HORIZONTAL)
			.Add(new BButton(back.String(), new BMessage(kBack)))
			.AddGlue().End()
		.AddGroup(B_HORIZONTAL)
			.Add(Identity(app, 4, 1.9f)).AddGlue().Add(Action(app)).End();
	if (!fState[app].version.IsEmpty()) {
		auto* remove = new BButton("Remove…", Command(kRemove, app));
		remove->SetEnabled(!fJob && fScanned);
		BString installed("Installed version ");
		installed << fState[app].version;
		layout.AddGroup(B_HORIZONTAL).Add(Label(installed))
			.AddGlue().Add(remove).End();
	}
	layout.Add(new BSeparatorView(B_HORIZONTAL), 0);
	if (!item.dependencies.empty()) {
		BString deps("Requires");
		int runtimes = 0;
		for (const auto& id : item.dependencies) {
			const auto& dependency = kCatalog[FindApp(kCatalog, id)];
			if (dependency.hidden) ++runtimes;
			else deps << "  " << dependency.name;
		}
		if (runtimes) deps << "  " << runtimes << (runtimes == 1 ? " support package" : " support packages");
		layout.Add(Paragraph(deps), 0);
	}
	if (!item.ShotCount()) {
		layout.Add(Paragraph(meta), 0)
			.Add(Label("About", 1.1f, true), 0).Add(Paragraph(item.about), 0)
			.Add(Label("What’s new", 1.1f, true), 0).Add(Paragraph(item.releaseNote), 0)
			.AddGroup(B_HORIZONTAL).Add(Label("Last updated", 1, true))
				.Add(Label(item.updated)).AddGlue().End().AddGlue();
		fPages->CardLayout()->SetVisibleItem(int32(1));
		fBackItem->SetEnabled(true);
		return;
	}
	fPreview = new Picture("Screenshot", nullptr, app, 8 * Unit(), PictureMode::Preview, kEnlarge);
	fPreview->SetToolTip("Enlarge screenshot");
	fCaption = new BStringView("Screenshot caption", "");
	fCaption->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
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
				.Add(Label("Publisher"), 0, 2).Add(Label(item.publisher), 1, 2)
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

void StoreWindow::Notice(const BString& text)
{
	fNotice->SetText(text);
	fNotice->SetToolTip(text);
}

void StoreWindow::Start(Operation op, int app)
{
	if (fJob || (op != Operation::Refresh && !fScanned)) return;
	fJob = std::make_unique<PackageJob>(op, app, this);
	if (!fJob->Start()) {
		fJob.reset();
		Notice("Could not start a package job.");
		return;
	}
	fRefresh->SetEnabled(false);
	Notice(op == Operation::Refresh ? "Refreshing catalog…" :
		op == Operation::Remove ? "Checking removal…" : "Checking dependencies…");
	if (op == Operation::Install) {
		fProgress->SetTo(0);
		fProgress->Show();
		fCancel->SetEnabled(true);
		fCancel->Show();
	}
	Refresh();
}

void StoreWindow::Finish()
{
	if (!fJob) return;
	fJob->Join();
	if (fGallery) { fDeferred = true; return; }
	auto job = std::move(fJob);
	if (job->refreshed) {
		BString selected;
		if (fDetailApp >= 0) selected = kCatalog[fDetailApp].id;
		kCatalog.swap(job->catalog);
		fArt.Load();
		if (fDetailApp >= 0) {
			fDetailApp = FindApp(kCatalog, selected);
			if (fDetailApp < 0 || kCatalog[fDetailApp].hidden) GoBack();
		}
		for (int c = 0; c < int(Category::Count); c++) {
			int count = 0;
			for (const auto& entry : kCatalog) if (entry.InCategory(Category(c))) ++count;
			BString label;
			label.SetToFormat("%s (%d)", kCategories[c], count);
			static_cast<CategoryItem*>(fCategories->ItemAt(c))->SetText(label);
		}
		fCategories->Invalidate();
	}
	fScanned = job->scanned;
	fState = std::move(job->installed);
	fState.resize(AppCount());
	if (job->operation == Operation::Install) {
		fProgress->Hide();
		fCancel->Hide();
	}
	fRefresh->SetEnabled(true);
	Notice(job->notice);
	Refresh();
	if (fQuitting) PostMessage(B_QUIT_REQUESTED);
	else if (job->failed) (new BAlert("airStore", job->notice, "OK"))->Go(nullptr);
}

bool StoreWindow::QuitRequested()
{
	if (!fJob) return true;
	fQuitting = true;
	fJob->cancel = true;
	Notice("Waiting for package operation to finish…");
	return false;
}

void StoreWindow::MessageReceived(BMessage* message)
{
	int32 value = message->GetInt32("app", -1);
	if (message->what == kStart || message->what == kRemove || message->what == kDetails)
		value = FindApp(kCatalog, message->GetString("id", ""));
	switch (message->what) {
		case kDetails:
			if (value >= 0 && value < AppCount() && !kCatalog[value].hidden) { fDetailApp = value; fShot = 0; Detail(); }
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
		case kEnlarge:
			if (fDetailApp >= 0 && kCatalog[fDetailApp].ShotCount() && !fGallery) {
				fGallery = true;
				ShowGallery(fDetailApp, fShot, this);
			}
			break;
		case kGalleryClosed:
			fGallery = false;
			if (value == fDetailApp && value >= 0) SetShot(message->GetInt32("shot", 0));
			if (fDeferred) { fDeferred = false; Finish(); }
			break;
		case kStart:
		case kRemove:
			if (value >= 0 && value < AppCount() && !kCatalog[value].hidden)
				Start(message->what == kStart ? Operation::Install : Operation::Remove, value);
			break;
		case kCancel:
			if (fJob && fCancel->IsEnabled()) {
				fJob->cancel = true;
				Notice("Canceling download…");
				fCancel->SetEnabled(false);
			}
			break;
		case kProgress: {
			int percent = message->GetInt32("percent", -1);
			if (percent < 0) fCancel->SetEnabled(false);
			fProgress->SetTo(percent < 0 ? 100 : percent);
			Notice(message->GetString("text", ""));
			break;
		}
		case kDone: Finish(); break;
		case kRefresh: Start(Operation::Refresh); break;
		case kReflow:
			Populate(Browse);
			if (fDetailApp >= 0) Detail();
			break;
		default: BWindow::MessageReceived(message);
	}
}

StoreWindow::~StoreWindow()
{
	if (fJob) { fJob->cancel = true; fJob->Join(); }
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
		if (!LoadCatalog()) {
			(new BAlert("airStore", "The embedded catalog is invalid.", "Quit"))->Go();
			PostMessage(B_QUIT_REQUESTED);
			return;
		}
		fArt.Load();
		(new StoreWindow(fArt))->Show();
	}
private:
	Artwork fArt;
};

int main()
{
	if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return 1;
	StoreApp app;
	app.Run();
	curl_global_cleanup();
	return 0;
}
