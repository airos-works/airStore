#pragma once

#include <Bitmap.h>
#include <String.h>
#include <memory>
#include <vector>

enum class Category { All, Craft, Documents, Design, Video, Communication, Developer, Utilities, Count };
extern const char* const kCategories[];
extern const char* const kArch;
constexpr size_t kCatalogLimit = 1024 * 1024;

struct Listing {
	BString id, name, publisher, category, tagline, about, releaseNote, updated;
	Category family = Category::All;
	bool craft = false, hidden = false;
	uint32 accent = 0;
	BString version, size, digest, release, architecture;
	int64 bytes = 0;
	std::vector<BString> dependencies;
	int resource = 0;

	int ShotCount() const;
	const char* Caption(int shot) const;
	bool InCategory(Category selected) const;
	BString AssetURL() const;
};

using Catalog = std::vector<Listing>;
extern Catalog kCatalog;
inline int AppCount() { return static_cast<int>(kCatalog.size()); }
int FindApp(const Catalog& catalog, const BString& id);
bool ParseCatalog(const char* data, size_t length, Catalog& result);
bool LoadCatalog();

struct Artwork {
	std::vector<std::unique_ptr<BBitmap>> icons, previews;
	void Load();
	static std::unique_ptr<BBitmap> LoadShot(int app, int shot);
};
