#include "Artwork.h"

#include <Application.h>
#include <Button.h>
#include <CardLayout.h>
#include <CardView.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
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
	kReset = 'rset', kShot = 'shot', kEnlarge = 'zoom', kReflow = 'flow'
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

class StoreWindow : public BWindow {
public:
	StoreWindow(const Artwork& artwork);
	void MessageReceived(BMessage*) override;
	void FrameResized(float width, float height) override;
private:
	BGroupView* Identity(int app, float iconSize, float titleSize);
	BButton* Action(int app);
	BGroupView* Card(int app);
	BGroupView* Row(int app, Section section);
	void Refresh();
	void Populate(Section section);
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
	BGroupView* fResults[3];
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
};

StoreWindow::StoreWindow(const Artwork& art)
	: BWindow(BRect(100, 100, 995, 655), "airStore", B_TITLED_WINDOW,
		B_AUTO_UPDATE_SIZE_LIMITS | B_QUIT_ON_WINDOW_CLOSE), fArt(art)
{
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
	fSearch->SetExplicitPreferredSize(BSize(17 * Unit(), B_SIZE_UNSET));
	const char* headings[] = {"Browse apps", "Available updates", "Installed apps"};
	for (int i = 0; i < 3; i++) {
		auto* page = new BGroupView(sections[i], B_VERTICAL);
		auto head = BLayoutBuilder::Group<>(page).SetInsets(B_USE_WINDOW_SPACING)
			.AddGroup(B_HORIZONTAL);
		head.Add(Label(headings[i], 1.65, true)).AddGlue();
		if (i == Browse) head.Add(fSearch);
		fResults[i] = new BGroupView("Results", B_VERTICAL);
		page->GroupLayout()->AddView(fResults[i], 1);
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
		.Add(new Picture("App icon", fArt.icons[app].get(), app, size * Unit(), true), 0)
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

BGroupView* StoreWindow::Card(int app)
{
	if (fCompact) return Row(app, Browse);
	auto* card = new BGroupView(kCatalog[app].name, B_VERTICAL);
	auto* image = new Picture("App preview", fArt.shots[app][0].get(), app, 8 * Unit(), false, kDetails);
	image->SetToolTip("View app details");
	BLayoutBuilder::Group<>(card)
		.Add(image, 1)
		.Add(Identity(app, 3.3f, 1.4f), 0)
		.Add(Paragraph(kCatalog[app].tagline), 0)
		.AddGroup(B_HORIZONTAL)
			.Add(new BButton("View details", Command(kDetails, app)))
			.AddGlue()
			.Add(Action(app));
	return card;
}

BGroupView* StoreWindow::Row(int app, Section section)
{
	auto* row = new BGroupView(kCatalog[app].name, B_VERTICAL, B_USE_HALF_ITEM_SPACING);
	auto layout = BLayoutBuilder::Group<>(row);
	layout.AddGroup(B_HORIZONTAL)
		.Add(Identity(app, 3.2f, 1.25f)).AddGlue()
		.Add(new BButton("View details", Command(kDetails, app))).Add(Action(app));
	BString note;
	if (section == Updates)
		note.SetToFormat("Version 43 · build 13  →  build 14     ·     %s", kCatalog[app].size);
	else if (section == Installed)
		note.SetToFormat("Installed version %s", fState[app] == Older ? "43 · build 13" : kCatalog[app].version);
	else note = kCatalog[app].tagline;
	layout.Add(Label(note));
	if (section == Updates)
		layout.Add(Label("What’s new", 1, true)).Add(Paragraph(kCatalog[app].releaseNote), 0);
	return row;
}

void StoreWindow::Populate(Section section)
{
	BGroupView* root = fResults[section];
	Empty(root);
	const bool columns = section == Browse && !fCompact;
	auto* list = new BGroupView("App list", columns ? B_HORIZONTAL : B_VERTICAL, B_USE_WINDOW_SPACING);
	root->GroupLayout()->AddView(list);
	int count = 0;
	for (int app = 0; app < kAppCount; app++) {
		const auto& entry = kCatalog[app];
		BString keywords(entry.name);
		keywords << " " << entry.category << " " << entry.tagline;
		if (section == Browse && keywords.IFindFirst(fSearch->Text()) < 0 && *fSearch->Text()) continue;
		if (section == Updates && fState[app] != Older) continue;
		if (section == Installed && fState[app] == Available) continue;
		if (count && !columns)
			list->GroupLayout()->AddView(new BSeparatorView(B_HORIZONTAL), 0);
		list->GroupLayout()->AddView(section == Browse ? Card(app) : Row(app, section), columns ? 1 : 0);
		count++;
	}
	if (!count) {
		list->GroupLayout()->SetOrientation(B_VERTICAL);
		const char* empty[] = {"No apps match your search.", "Your apps are up to date.", "No apps installed."};
		list->GroupLayout()->AddView(Label(empty[section], 1.12f));
	}
	if (!columns || count < 2) BLayoutBuilder::Group<>(list).AddGlue();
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
	fShot = (index + kShots) % kShots;
	fPreview->SetBitmap(fArt.shots[fDetailApp][fShot].get());
	BString caption;
	caption.SetToFormat("%d of %d   ·   %s", fShot + 1, kShots, kCatalog[fDetailApp].captions[fShot]);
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
	fPreview = new Picture("Screenshot", fArt.shots[app][fShot].get(), app, 8 * Unit(), false, kEnlarge);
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
			.Add(new BButton("Previous", Command(kShot, -1)))
			.Add(new BButton("Next", Command(kShot, 1)))
			.AddGlue().Add(new BButton("Enlarge…", new BMessage(kEnlarge)));
	if (fCompact) {
		layout.Add(Label(meta)).Add(Paragraph(item.about), 0)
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
				.Add(Label("System"), 0, 2).Add(Label("air/OS"), 1, 2).End()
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
		case kFilter: Populate(Browse); break;
		case kShot: if (fDetailApp >= 0) SetShot(fShot + value); break;
		case kEnlarge: if (fDetailApp >= 0) ShowGallery(fArt, fDetailApp, fShot, Frame()); break;
		case kStart: if (value >= 0 && value < kAppCount) Transfer(value); break;
		case kCancel: if (fTransfer >= 0 && fStep < 20) StopTransfer(false); break;
		case kTick:
			if (fTransfer < 0 || message->GetInt32("generation", -1) != fGeneration) break;
			if (++fStep >= 26) StopTransfer(true);
			else { UpdateProgress(); if (fStep == 20) Refresh(); }
			break;
		case kReset:
			if (fTransfer >= 0) StopTransfer(false);
			fState[0] = Available;
			fState[1] = Older;
			fSearch->SetText("");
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

void StoreWindow::FrameResized(float width, float height)
{
	BWindow::FrameResized(width, height);
	bool compact = width < Unit() * 50;
	if (compact != fCompact) {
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
