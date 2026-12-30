// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace p5m {

// PNG (sRGB, no transparency) of 8-bit BGRA pixels; empty if it fails. Any
// thread: it takes tens of milliseconds at 1080p.
std::vector<uint8_t> pngFromBgra(const uint8_t *pixels, std::size_t width, std::size_t height, std::size_t bytes_per_row);

// Replaces what is on the clipboard. Main thread. `pasteboard` names another
// one, for the tests.
bool copyPngToClipboard(const std::vector<uint8_t> &png, const char *pasteboard = nullptr);

} // namespace p5m
