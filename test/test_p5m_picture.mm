#include "macPicture.h"
#import <AppKit/AppKit.h>
#include <cassert>
#include <cmath>

int main()
{
	@autoreleasepool {
		// Padded rows, as Metal gives them: red, green, blue, white per column.
		constexpr size_t W = 4, H = 2, ROW = 32;
		uint8_t px[ROW * H] = {};
		const uint8_t bgr[W][3] = { { 0, 0, 255 }, { 0, 255, 0 }, { 255, 0, 0 }, { 255, 255, 255 } };
		for(size_t y = 0; y < H; y++)
			for(size_t x = 0; x < W; x++)
				for(size_t c = 0; c < 3; c++)
					px[y * ROW + x * 4 + c] = bgr[x][c]; // alpha left at 0: must be ignored
		assert(p5m::pngFromBgra(nullptr, W, H, ROW).empty());
		assert(p5m::pngFromBgra(px, W, H, 8).empty());
		const auto png = p5m::pngFromBgra(px, W, H, ROW);
		assert(!png.empty());

		// Its own pasteboard: never the user's clipboard.
		const char *name = "io.github.beecrepaldi-afk.p5m.test-picture";
		assert(!p5m::copyPngToClipboard({}, name));
		assert(p5m::copyPngToClipboard(png, name));
		NSPasteboard *board = [NSPasteboard pasteboardWithName:@(name)];
		NSData *data = [board dataForType:NSPasteboardTypePNG];
		NSBitmapImageRep *rep = [NSBitmapImageRep imageRepWithData:data];
		assert(rep.pixelsWide == NSInteger(W) && rep.pixelsHigh == NSInteger(H));
		for(size_t x = 0; x < W; x++)
		{
			NSColor *c = [rep colorAtX:NSInteger(x) y:1];
			assert(std::fabs(c.redComponent * 255 - bgr[x][2]) < 1);
			assert(std::fabs(c.greenComponent * 255 - bgr[x][1]) < 1);
			assert(std::fabs(c.blueComponent * 255 - bgr[x][0]) < 1);
			assert(c.alphaComponent == 1);
		}
		// What an app that pastes images asks for.
		assert([NSImage canInitWithPasteboard:board]);
		[board releaseGlobally];
	}
}
