#ifndef VIEWS_H
#define VIEWS_H


#include <GroupView.h>
#include <ListItem.h>
#include <ListView.h>
#include <String.h>
#include <View.h>

#include <vector>


class BBitmap;
class BButton;
class BStringView;


enum {
	kMsgShowSection		= 'shSe',	// "section" int32
	kMsgShowApp			= 'shAp',	// "id"
	kMsgBack			= 'back',
	kMsgSearchChanged	= 'srch',
	kMsgFocusSearch		= 'fSrc',
	kMsgInstall			= 'inst',	// "id"
	kMsgOpen			= 'open',	// "id"
	kMsgUpdate			= 'updt',	// "id"
	kMsgRemove			= 'remv',	// "id"
	kMsgStop			= 'stop',	// "id"
	kMsgUpdateAll		= 'upAl',
	kMsgCheckUpdates	= 'chUp',
	kMsgClearStatus		= 'clSt',
	kMsgEnlarge			= 'zoom',
	kMsgShot			= 'shot',	// "delta" int32
	kMsgQuitReply		= 'quRp',
	kMsgSidebar			= 'sbSl',
	kMsgReflow			= 'rflw'
};


enum {
	kSectionDiscover	= 0,
	kSectionCategory	= 10,	// plus the category index
	kSectionInstalled	= 100,
	kSectionUpdates		= 101
};


float		em();
rgb_color	dim_text_color();
void		draw_app_icon(BView* view, const char* id, BRect frame);
BBitmap*	app_icon_bitmap(const char* id, int32 pixels);
void		flush_icon_cache();
void		set_font_scale(BView* view, float scale, bool bold);


// Views that show one app's state register here and hear about changes.
class AppObserver {
public:
								AppObserver(const char* id);
	virtual						~AppObserver();

	virtual	void				AppChanged() = 0;
			const char*			ObservedId() const
									{ return fObservedId.String(); }

			void				StartObserving();
			void				StopObserving();

private:
			BString				fObservedId;
			bool				fObserving;
};


void		notify_app_changed(const char* id);


// A vertical group that scrolls inside a BScrollView. After HaikuDepot's
// ScrollableGroupView: the group lays its items out at their preferred
// heights and sets the scroll bar's range from the last item.
class ScrollableGroupView : public BGroupView {
public:
								ScrollableGroupView();

	virtual	BSize				MinSize();
	virtual	void				DoLayout();

			void				AddContent(BView* view);
			void				AddContent(BLayoutItem* item);
			void				RemoveContent();
};


class IconView : public BView {
public:
								IconView(const char* id, float size,
									bool clickable = true);

	virtual	void				AttachedToWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	void				MouseDown(BPoint where);

	virtual	BSize				MinSize();
	virtual	BSize				MaxSize();
	virtual	BSize				PreferredSize();

private:
			BString				fId;
			float				fSize;
			bool				fClickable;
};


class ProgressBar : public BView {
public:
								ProgressBar();

			void				SetValue(float value);

	virtual	void				AttachedToWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	BSize				MinSize();
	virtual	BSize				MaxSize();

private:
			float				fValue;
};


// The buttons that act on an app: Install, Open, Update or Try again, a
// progress bar with Stop while a job runs, and optionally Remove. "stacked"
// puts the bar above Stop instead of beside it, and goes without Remove.
class ActionView : public BGroupView {
public:
								ActionView(const char* id, bool withRemove,
									bool stacked = false);

			void				Refresh();

private:
			BString				fId;
			BButton*			fPrimary;
			ProgressBar*		fBar;
			BButton*			fStop;
			BButton*			fRemove;
};


enum status_form {
	kStatusDetail,		// full sentences, beside the detail page's button
	kStatusCard,		// short, for a narrow card
	kStatusUpdateList	// with the download size, for the Updates list
};

BString		status_text(const char* id, status_form form);


enum tile_style {
	kTileCard,
	kTileInstalled,
	kTileUpdate
};


class AppTile : public BGroupView, public AppObserver {
public:
								AppTile(const char* id, tile_style style);

	virtual	void				AttachedToWindow();
	virtual	void				DetachedFromWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	void				AppChanged();

			const char*			Id() const { return fId.String(); }
			void				ShowContextMenu(BPoint screenWhere);

private:
			class TextBlock;

			BString				fId;
			tile_style			fStyle;
			TextBlock*			fText;
			ActionView*			fAction;
};


void		show_app_context_menu(BView* view, const char* id,
				BPoint screenWhere);


// Lays tiles out in as many columns as fit, up to a maximum.
class FlowGrid : public BView {
public:
								FlowGrid(int32 maxColumns,
									float minTileWidth);

			void				AddTile(BView* tile);
			int32				CountTiles() const { return fTiles.size(); }

	virtual	void				AttachedToWindow();
	virtual	void				FrameResized(float width, float height);
	virtual	void				MessageReceived(BMessage* message);

private:
			int32				_ColumnsFor(float width) const;
			void				_Reflow(int32 columns);

			std::vector<BView*>	fTiles;
			int32				fMaxColumns;
			int32				fColumns;
			float				fMinTileWidth;
};


class FeaturedBanner : public BView {
public:
								FeaturedBanner(const char* id,
									const char* kicker);
	virtual						~FeaturedBanner();

	virtual	void				AttachedToWindow();
	virtual	void				Draw(BRect updateRect);
	virtual	void				MouseDown(BPoint where);
	virtual	void				FrameResized(float width, float height);
	virtual	BSize				MinSize();
	virtual	BSize				MaxSize();
	virtual	BSize				PreferredSize();

private:
			BString				fId;
			BString				fKicker;
			BBitmap*			fImage;
			BButton*			fButton;
};


class ScreenshotView : public BView {
public:
								ScreenshotView(const char* id, int32 count);
	virtual						~ScreenshotView();

			void				Step(int32 delta);
			int32				Index() const { return fIndex; }
			int32				Count() const { return fCount; }

	virtual	void				Draw(BRect updateRect);
	virtual	void				MouseDown(BPoint where);
	virtual	void				KeyDown(const char* bytes, int32 count);
	virtual	void				MakeFocus(bool focus);
	virtual	void				FrameResized(float width, float height);
	virtual	BSize				MinSize();
	virtual	BSize				MaxSize();
	virtual	BSize				PreferredSize();
	virtual	bool				HasHeightForWidth();
	virtual	void				GetHeightForWidth(float width, float* min,
									float* max, float* preferred);

private:
			void				_Load();
			float				_Ratio() const;

			BString				fId;
			int32				fCount;
			int32				fIndex;
			BBitmap*			fImage;
};


// The detail page's header: name, developer, actions and job status.
class DetailHeader : public BGroupView, public AppObserver {
public:
								DetailHeader(const char* id);

	virtual	void				AttachedToWindow();
	virtual	void				DetachedFromWindow();
	virtual	void				AppChanged();

private:
			BString				fId;
			ActionView*			fAction;
			BStringView*		fStatus;
};


class SidebarItem : public BListItem {
public:
								SidebarItem(const char* label,
									int32 section, bool header = false);

			int32				Section() const { return fSection; }
			bool				IsHeader() const { return fHeader; }
			void				SetBadge(int32 badge) { fBadge = badge; }
			void				SetProminent(bool prominent)
									{ fProminent = prominent; }
			float				RowHeight(const BFont& font) const;

	virtual	void				DrawItem(BView* owner, BRect frame,
									bool complete);
	virtual	void				Update(BView* owner, const BFont* font);

private:
			BString				fLabel;
			int32				fSection;
			bool				fHeader;
			bool				fProminent;
			int32				fBadge;
};


class SidebarView : public BListView {
public:
								SidebarView();
	virtual						~SidebarView();

			void				SelectSection(int32 section);
			SidebarItem*		ItemForSection(int32 section);

	virtual	void				AttachedToWindow();
	virtual	void				SelectionChanged();
	virtual	BSize				PreferredSize();
	virtual	BSize				MinSize();

private:
			int32				fLastSelection;
};


#endif	// VIEWS_H
