#include "Catalog.h"
#include "StoreWindow.h"

#include <Alert.h>
#include <curl/curl.h>
#include <private/interface/AboutWindow.h>
#include <Application.h>
#include <Catalog.h>
#include <File.h>
#include <FindDirectory.h>
#include <Path.h>


#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "App"


static const char* kSignature = "application/x-vnd.airOS-airStore";


class StoreApp : public BApplication {
public:
	StoreApp()
		:
		BApplication(kSignature)
	{
	}

	virtual void ReadyToRun()
	{
		if (!LoadCatalog()) {
			(new BAlert("airStore", "The embedded catalog is invalid.", "Quit"))->Go();
			PostMessage(B_QUIT_REQUESTED);
			return;
		}
		BMessage settings;
		BPath path;
		if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) == B_OK
			&& path.Append("airStore settings") == B_OK) {
			BFile file(path.Path(), B_READ_ONLY);
			if (file.InitCheck() == B_OK)
				settings.Unflatten(&file);
		}
		(new StoreWindow(settings))->Show();
	}

	virtual void AboutRequested()
	{
		BAboutWindow* about = new BAboutWindow(
			B_TRANSLATE_SYSTEM_NAME("airStore"), kSignature);
		about->AddDescription(B_TRANSLATE("Browse, install and update applications for air/OS."));
		about->AddCopyright(2026, "air/OS project");
		about->Show();
	}
};


int
main()
{
	if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
		return 1;
	StoreApp app;
	app.Run();
	curl_global_cleanup();
	return 0;
}
