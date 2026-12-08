#pragma once

#include <Bitmap.h>
#include <memory>

constexpr int kAppCount = 2;
constexpr int kShots = 3;
struct Listing {
	const char* name;
	const char* category;
	const char* tagline;
	const char* about;
	const char* releaseNote;
	const char* version;
	const char* size;
	const char* captions[kShots];
};

extern const Listing kCatalog[kAppCount];
struct Artwork {
	std::unique_ptr<BBitmap> icons[kAppCount];
	std::unique_ptr<BBitmap> shots[kAppCount][kShots];
	void Load();
};
