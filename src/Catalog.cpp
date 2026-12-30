#include "Catalog.h"

#include <Application.h>
#include <Json.h>
#include <JsonMessageWriter.h>
#include <Resources.h>
#include <package/PackageVersion.h>
#include <cmath>
#include <cstring>

#if defined(__x86_64__)
const char* const kArch = "x86_64";
#elif defined(__aarch64__)
const char* const kArch = "arm64";
#else
#error No airStore package catalog for this architecture
#endif

Catalog kCatalog;
const char* const kCategories[] = {
	"All apps", "Craft suite", "Documents", "Design & photo", "Video", "Communication",
	"Developer", "Utilities"
};

namespace {
// Embedded galleries are keyed by package ID. Reordering a feed never reassigns art.
struct Gallery {
	const char* id;
	const char* captions[3];
};
const Gallery galleries[] = {
	{"", {}},
	{"deckcraft", {"Slide editor", "Slide sorter", "Charts in dark mode"}},
	{"msga", {"Channel and thread", "Shared media", "Direct messages"}},
	{"figcraft", {"Design canvas", "Component library", "Prototype links"}},
	{"wordcraft", {"Document editor", "Review tools", "Page layout"}},
	{"filmcraft", {"Timeline editor", "Video scopes", "Keyframes"}},
	{"photocraft", {"Image editor", "Layer masks", "Adjustments"}},
	{"gridcraft", {"Sales workbook", "Budget worksheet", "Pivot table"}},
	{"lightcraft", {"Develop workspace", "Crop tools", "Presets and mixer"}},
	{"effectcraft", {"Composition", "Graph editor", "Render queue"}},
	{"pdfcraft", {"Document viewer", "Forms panel", nullptr}},
	{"vectorcraft", {"Illustration canvas", "Bézier curves", "Dimensions"}},
	{"airmesh", {"Desktop channel chat", "Mobile conversation list", nullptr}}
};

bool Token(const BString& value, const char* extra)
{
	if (value.IsEmpty() || value.Length() > 128) return false;
	for (int i = 0; i < value.Length(); i++) {
		char c = value[i];
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) continue;
		if (!strchr(extra, c) || (i == 0 && strchr("_.+-", c))) return false;
	}
	return true;
}

bool Hex(const BString& value, int length)
{
	return value.Length() == length && strspn(value.String(), "0123456789abcdef") == size_t(length);
}

bool ReadListing(BMessage& app, BMessage& build, Listing& item)
{
	item.id = app.GetString("id", "");
	item.name = app.GetString("name", "");
	item.publisher = app.GetString("publisher", "");
	item.category = app.GetString("category", "");
	item.tagline = app.GetString("tagline", "");
	item.about = app.GetString("about", "");
	item.releaseNote = app.GetString("notes", "");
	item.updated = app.GetString("updated", "");
	item.craft = app.GetBool("craft", false);
	item.hidden = app.GetBool("hidden", false);
	BString accent(app.GetString("accent", ""));
	item.architecture = build.GetBool("any", false) ? "any" : kArch;
	if (item.hidden) {
		item.name = item.id;
		item.family = Category::Utilities;
		accent = "000000";
	}
	item.version = build.GetString("version", "");
	item.digest = build.GetString("sha256", "");
	item.release = build.GetString("release", "");
	double bytes = build.GetDouble("bytes", 0);
	BString group(app.GetString("group", ""));
	for (int c = int(Category::Documents); c < int(Category::Count); ++c)
		if (group == kCategories[c]) item.family = Category(c);
	if (!Token(item.id, "_.+") || !Token(item.release, "ABCDEFGHIJKLMNOPQRSTUVWXYZ_.-")
		|| !Token(item.version, "ABCDEFGHIJKLMNOPQRSTUVWXYZ_.+~-")
		|| !Hex(item.digest, 64) || !Hex(accent, 6) || item.family == Category::All
		|| !(bytes > 0 && bytes <= INT32_MAX && floor(bytes) == bytes)
		|| BPackageKit::BPackageVersion(item.version, false).InitCheck() != B_OK)
		return false;
	if (!item.hidden) {
		for (const auto* field : {&item.name, &item.publisher, &item.category, &item.tagline,
				&item.about, &item.releaseNote, &item.updated})
			if (field->IsEmpty() || field->Length() > 2400) return false;
	}
	item.accent = strtoul(accent.String(), nullptr, 16);
	item.bytes = int64(bytes);
	item.size.SetToFormat("%.1f MiB", bytes / 1048576);
	for (size_t i = 1; i < sizeof(galleries) / sizeof(Gallery); i++)
		if (item.id == galleries[i].id) item.resource = i;
	BMessage deps;
	if (build.FindMessage("requires", &deps) != B_OK || deps.what != B_JSON_MESSAGE_WHAT_ARRAY)
		return false;
	for (int i = 0; i < deps.CountNames(B_ANY_TYPE); i++) {
		BString index;
		index << i;
		BString dep(deps.GetString(index, ""));
		if (!Token(dep, "_.+")) return false;
		item.dependencies.push_back(dep);
	}
	return true;
}

bool Visit(const Catalog& apps, int index, std::vector<int>& states)
{
	if (index < 0 || states[index] == 1) return false;
	if (states[index] == 2) return true;
	states[index] = 1;
	for (const auto& dep : apps[index].dependencies)
		if (!Visit(apps, FindApp(apps, dep), states)) return false;
	states[index] = 2;
	return true;
}

bool ReadApps(BMessage& apps, bool external, Catalog& next)
{
	int count = apps.CountNames(B_ANY_TYPE);
	if (apps.what != B_JSON_MESSAGE_WHAT_ARRAY || next.size() + count > 500)
		return false;
	for (int i = 0; i < count; i++) {
		BString index;
		index << i;
		BMessage app, builds, build;
		if (apps.FindMessage(index, &app) != B_OK || app.FindMessage("builds", &builds) != B_OK)
			return false;
		if (builds.FindMessage(kArch, &build) != B_OK) continue;
		Listing item;
		if (!ReadListing(app, build, item) || FindApp(next, item.id) >= 0) return false;
		item.repository = app.GetString("repository", "");
		if (external) {
			BString expected("sente-os/");
			expected << item.id;
			BString prefix(item.release);
			prefix << "-";
			if (item.repository != expected || item.publisher != "Sente" || item.hidden
				|| item.architecture != kArch || !item.version.StartsWith(prefix))
				return false;
		} else if (!item.repository.IsEmpty())
			return false;
		next.push_back(item);
	}
	return true;
}
}

int FindApp(const Catalog& catalog, const BString& id)
{
	for (size_t i = 0; i < catalog.size(); i++)
		if (catalog[i].id == id) return i;
	return -1;
}

bool ParseCatalog(const char* data, size_t length, Catalog& result)
{
	BMessage root, apps, external;
	Catalog next;
	if (!data || !length || length > kCatalogLimit
		|| BJson::Parse(data, length, root) != B_OK || root.GetDouble("schema", 0) != 1
		|| root.FindMessage("apps", &apps) != B_OK || !ReadApps(apps, false, next)) return false;
	// Older clients only read "apps" and always download from airStore.
	std::vector<int> states(next.size());
	bool visible = false;
	for (size_t i = 0; i < next.size(); i++) {
		visible |= !next[i].hidden;
		if (!Visit(next, i, states)) return false;
	}
	if (!visible) return false;
	size_t firstExternal = next.size();
	status_t status = root.FindMessage("external", &external);
	if (status != B_NAME_NOT_FOUND && (status != B_OK || !ReadApps(external, true, next)))
		return false;
	states.resize(next.size());
	for (size_t i = firstExternal; i < next.size(); i++)
		if (!Visit(next, i, states)) return false;
	result.swap(next);
	return true;
}

bool LoadCatalog()
{
	size_t length = 0;
	auto* data = be_app->AppResources()->LoadResource('JSON', 1, &length);
	return ParseCatalog(static_cast<const char*>(data), length, kCatalog);
}

BString Listing::AssetURL() const
{
	if (!repository.IsEmpty()) {
		BString url("https://github.com/");
		url << repository << "/releases/download/" << release << "/" << id << "-" << version
			<< (architecture == "arm64" ? "-airos-" : "-haiku-") << architecture << ".hpkg";
		return url;
	}
	BString url("https://github.com/airos-works/airStore/releases/download/");
	url << release << "/" << id << "-" << kArch << "-" << digest << ".hpkg";
	return url;
}

bool Listing::InCategory(Category selected) const
{
	if (hidden) return false;
	if (selected == Category::All) return true;
	if (selected == Category::Craft) return craft;
	return family == selected;
}

int Listing::ShotCount() const { return resource ? (Caption(2) ? 3 : 2) : 0; }
const char* Listing::Caption(int shot) const { return galleries[resource].captions[shot]; }

const Listing* find_app(const char* id)
{
	int index = id ? FindApp(kCatalog, id) : -1;
	return index < 0 || kCatalog[index].hidden ? nullptr : &kCatalog[index];
}
