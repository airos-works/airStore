#pragma once

#include <Bitmap.h>
#include <memory>

enum class Category { All, Craft, Documents, Design, Video, Communication, Count };
constexpr int kAppCount = 11;
constexpr int kShots = 3;
struct Listing {
	const char* name;
	const char* category;
	Category family;
	uint32 accent;
	const char* tagline;
	const char* about;
	const char* releaseNote;
	const char* version;
	const char* size;
	const char* updated;
	const char* captions[kShots];

	int ShotCount() const { return captions[2] ? 3 : 2; }
	bool InCategory(Category selected) const;
};

extern const Listing kCatalog[kAppCount];
extern const char* const kCategories[];
struct Artwork {
	std::unique_ptr<BBitmap> icons[kAppCount];
	std::unique_ptr<BBitmap> previews[kAppCount];
	void Load();
	static std::unique_ptr<BBitmap> LoadShot(int app, int shot);
};
