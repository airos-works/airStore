#pragma once

#include "Catalog.h"
#include <Window.h>

constexpr uint32 kGalleryClosed = 'gcls';
void ShowGallery(const Listing& app, int shot, BWindow* parent);
