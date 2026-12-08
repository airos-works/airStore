#include "Catalog.h"
#include <TranslationUtils.h>

const Listing kCatalog[] = {
	{"DeckCraft", "Presentations", "Design and present slide decks.",
	 "Build a presentation with themes, charts and speaker notes. Open a PowerPoint file, rearrange slides, then present in full screen.",
	 "Phone and tablet layouts add touch controls for editing and presenting slides.",
	 "0.15.0", "23.4 MiB", {"Slide editor", "Slide sorter", "Charts in dark mode"}},
	{"MSGA", "Communication", "A native Slack client for your workspace.",
	 "Follow channels, reply in threads and keep direct messages close. Switch between workspaces in the same window.",
	 "Paste images from the system clipboard into a conversation. MSGA now lets air/OS shut down or restart while it is open.",
	 "43 · build 14", "2.2 MiB", {"Channel and thread", "Shared media", "Direct messages"}}
};

void Artwork::Load()
{
	for (int app = 0; app < kAppCount; app++) {
		icons[app].reset(BTranslationUtils::GetBitmap('PNG ', app + 1));
		for (int shot = 0; shot < kShots; shot++)
			shots[app][shot].reset(BTranslationUtils::GetBitmap('JPEG', (app + 1) * 10 + shot));
	}
}
