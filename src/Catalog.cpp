#include "Catalog.h"
#include <TranslationUtils.h>

const char* const kCategories[] = {
	"All apps", "Craft suite", "Documents", "Design & photo", "Video", "Communication"
};

const Listing kCatalog[] = {
	{"DeckCraft", "Presentations", Category::Documents, 0xeaa36e, "Design and present slide decks.",
	 "Build a presentation with themes, charts and speaker notes. Open a PowerPoint file, rearrange slides, then present in full screen.",
	 "Phone and tablet layouts add touch controls for editing and presenting slides.",
	 "0.15.0", "23.4 MiB", "3 Dec 2026", {"Slide editor", "Slide sorter", "Charts in dark mode"}},
	{"MSGA", "Communication", Category::Communication, 0xa59ad6, "Slack channels, threads and messages.",
	 "Follow channels, reply in threads and keep direct messages close. Switch between workspaces in the same window.",
	 "Paste images from the system clipboard into a conversation. MSGA now lets air/OS shut down or restart while it is open.",
	 "43 · build 14", "2.2 MiB", "10 Nov 2026", {"Channel and thread", "Shared media", "Direct messages"}},
	{"FigCraft", "Interface design", Category::Design, 0xda90a8, "Design interfaces and link prototypes.",
	 "Lay out screens, reuse components and connect frames to build an interactive prototype.",
	 "Edit designs with the touch layout on phones and tablets.", "0.18.1", "100.7 MiB", "3 Dec 2026",
	 {"Design canvas", "Component library", "Prototype links"}},
	{"WordCraft", "Word processing", Category::Documents, 0x7ba8dc, "Write, format and review documents.",
	 "Compose documents with styles and page layouts. Use review tools and work with Word files.",
	 "The air/OS mobile layout adapts document editing to touch.", "0.15.0", "33.2 MiB", "3 Dec 2026",
	 {"Document editor", "Review tools", "Page layout"}},
	{"FilmCraft", "Video editing", Category::Video, 0xaa91c9, "Cut and arrange video on a timeline.",
	 "Assemble clips, adjust color and animate properties with keyframes in a non-linear video editor.",
	 "The mobile layout brings timeline editing to touch screens.", "0.17.0", "52.7 MiB", "3 Dec 2026",
	 {"Timeline editor", "Video scopes", "Keyframes"}},
	{"PhotoCraft", "Image editing", Category::Design, 0x6fbab2, "Edit images with layers and masks.",
	 "Combine images in layers, refine masks and apply adjustments while keeping the original layers editable.",
	 "The mobile workspace adapts the canvas and tools for touch.", "0.20.1", "65.9 MiB", "3 Dec 2026",
	 {"Image editor", "Layer masks", "Adjustments"}},
	{"GridCraft", "Spreadsheets", Category::Documents, 0x88bb88, "Calculate, chart and explore data.",
	 "Organize data in worksheets, write formulas and summarize tables. Open and save Excel workbooks.",
	 "The touch layout provides a compact workspace for spreadsheets.", "0.16.0", "18.5 MiB", "3 Dec 2026",
	 {"Sales workbook", "Budget worksheet", "Pivot table"}},
	{"LightCraft", "Photography", Category::Design, 0x74b4c3, "Organize and develop RAW photos.",
	 "Browse a photo library and adjust tone, color and crops with a non-destructive development workflow.",
	 "Browse and develop photos in the new mobile layout.", "0.18.0", "56.3 MiB", "3 Dec 2026",
	 {"Develop workspace", "Crop tools", "Presets and mixer"}},
	{"EffectCraft", "Motion graphics", Category::Video, 0xd796a1, "Composite layers and animate effects.",
	 "Build compositions from layers, shape motion curves in the graph editor and queue renders.",
	 "Use the touch layout to work with compositions on mobile air/OS.", "0.21.0", "36.1 MiB", "3 Dec 2026",
	 {"Composition", "Graph editor", "Render queue"}},
	{"PdfCraft", "PDF editing", Category::Documents, 0xe6a18d, "Read, annotate and organize PDFs.",
	 "Navigate pages, review annotations and fill forms in a PDF workspace.",
	 "The touch layout adapts the document tools for phones and tablets.", "0.18.0", "42.9 MiB", "3 Dec 2026",
	 {"Document viewer", "Forms panel", nullptr}},
	{"VectorCraft", "Illustration", Category::Design, 0xd5b273, "Draw and refine vector artwork.",
	 "Create illustrations from paths and shapes, refine Bézier curves and add precise dimensions.",
	 "Draw and edit in the mobile workspace on air/OS.", "0.21.0", "74.9 MiB", "3 Dec 2026",
	 {"Illustration canvas", "Bézier curves", "Dimensions"}}
};

bool Listing::InCategory(Category selected) const
{
	if (selected == Category::All) return true;
	if (selected == Category::Craft) return family != Category::Communication;
	return family == selected;
}

void Artwork::Load()
{
	for (int app = 0; app < kAppCount; app++) {
		icons[app].reset(BTranslationUtils::GetBitmap('PNG ', app + 1));
		previews[app].reset(BTranslationUtils::GetBitmap('JPEG', 200 + app));
	}
}

std::unique_ptr<BBitmap> Artwork::LoadShot(int app, int shot)
{
	return std::unique_ptr<BBitmap>(BTranslationUtils::GetBitmap('JPEG', (app + 1) * 10 + shot));
}
