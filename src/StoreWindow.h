#ifndef STORE_WINDOW_H
#define STORE_WINDOW_H


#include <String.h>
#include <Window.h>

#include <vector>


class BButton;
class BMenuBar;
class BCardLayout;
class BGroupView;
class BMenuItem;
class BMessageRunner;
class BStringView;
class BTextControl;
class ScreenshotView;
class ScrollableGroupView;
class SidebarView;


class StoreWindow : public BWindow {
public:
								StoreWindow(const BMessage& settings);
	virtual						~StoreWindow();

	virtual	bool				QuitRequested();
	virtual	void				MessageReceived(BMessage* message);
	virtual	void				MenusBeginning();
	virtual	void				DispatchMessage(BMessage*, BHandler*);
	virtual	void				ScreenChanged(BRect frame, color_space mode);

private:
			void				_BuildMenu(BMenuBar* menuBar);
			void				_ShowSection(int32 section, bool fromSidebar);
			void				_ShowApp(const char* id);
			void				_Back();
			void				_Search(const BString& text);
			void				_UpdateNavigation();
			void				_BuildListPage();
			void				_AddSection(const char* title,
									const char* subtitle,
									const std::vector<const char*>& ids,
									int32 columns);
			void				_AddEmptyState(const char* title,
									const char* text);
			void				_AddUpdatesHeader();
			void				_RefreshUpdatesHeader();
			void				_BuildDetailPage(const char* id);
			void				_UpdateShotLabel();

			const char*			_CurrentApp();
			const char*			_IdFrom(BMessage* message);
			void				_AppsChanged();
			void				_StartNext();
			void				_Finish();
			void				_SetStatus(const BString& text, bool temporary = false);
			void				_Notify(const char* id, const BString& text,
									bool failure);
			void				_OpenApp(const char* id);
			void				_SaveSettings();
			void				_RebuildPages();

			SidebarView*		fSidebar;
			BButton*			fBackButton;
			BStringView*		fTitle;
			BTextControl*		fSearch;
			BCardLayout*		fCards;
			ScrollableGroupView* fListPage;
			ScrollableGroupView* fDetailPage;
			BGroupView*			fStatusBar;
			BStringView*		fStatusText;

			BStringView*		fUpdatesHeadline;
			BStringView*		fUpdatesChecked;
			BButton*			fUpdateAllButton;
			BButton*			fCheckButton;
			ScreenshotView*		fShots;
			BStringView*		fShotLabel;

			BMenuItem*			fBackItem;
			BMenuItem*			fOpenItem;
			BMenuItem*			fInstallItem;
			BMenuItem*			fUpdateItem;
			BMenuItem*			fStopItem;
			BMenuItem*			fRemoveItem;
			BMenuItem*			fUpdateAllItem;
			std::vector<BMenuItem*> fSectionItems;

			BMessageRunner*		fStatusTimer;
			int32				fSection;
			bool				fShowingDetail;
			BString				fDetailId;
			BString				fSearchText;
			bool				fIgnoreSearch;
			bool				fQuitConfirmed;
			bool				fQuitPending = false;
			bool				fGallery = false;
			bool				fOffline = false;
			BMenuItem*			fRefreshItem;
			time_t				fLastChecked;
};


#endif	// STORE_WINDOW_H
