// SPDX-FileCopyrightText: 2026 Sven Gruenitz
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
// Content dimming: every colour drawn on M5.Display is scaled by level / 255 (255 = as drawn,
// black stays black). Used on the CoreS3 to fill the gaps between its few backlight steps
// (BacklightMap). It wraps M5GFX's colour converters (getColorConverter()), through which every
// colour passes (constants, color888(), text colours), so pages need no changes; only what is
// already on the screen keeps its old level until it is drawn again (PageManager::repaint()).
// Raw pixel pushes (pushImage) would bypass it; the UI has none.

#include <stdint.h>

namespace Dim {
void    begin();                 // after M5.begin() and setRotation(); installs the wrappers
void    setLevel(uint8_t level); // takes effect for everything drawn from now on
uint8_t level();
}  // namespace Dim
