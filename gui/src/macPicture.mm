// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "macPicture.h"

#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>

namespace p5m {

std::vector<uint8_t> pngFromBgra(const uint8_t *pixels, std::size_t width, std::size_t height, std::size_t bytes_per_row)
{
	std::vector<uint8_t> png;
	if(!pixels || !width || !height || bytes_per_row < width * 4)
		return png;
	@autoreleasepool {
		CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
		CGDataProviderRef source = CGDataProviderCreateWithData(nullptr, pixels, bytes_per_row * height, nullptr);
		CGImageRef image = CGImageCreate(width, height, 8, 32, bytes_per_row, srgb,
			kCGBitmapByteOrder32Little | CGBitmapInfo(kCGImageAlphaNoneSkipFirst), source, nullptr, false, kCGRenderingIntentDefault);
		NSMutableData *data = [NSMutableData data];
		CGImageDestinationRef out = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)data, CFSTR("public.png"), 1, nullptr);
		if(image && out)
		{
			CGImageDestinationAddImage(out, image, nullptr);
			if(CGImageDestinationFinalize(out))
				png.assign(static_cast<const uint8_t *>(data.bytes), static_cast<const uint8_t *>(data.bytes) + data.length);
		}
		if(out)
			CFRelease(out);
		CGImageRelease(image);
		CGDataProviderRelease(source);
		CGColorSpaceRelease(srgb);
	}
	return png;
}

bool copyPngToClipboard(const std::vector<uint8_t> &png, const char *pasteboard)
{
	if(png.empty())
		return false;
	@autoreleasepool {
		NSPasteboard *board = pasteboard ? [NSPasteboard pasteboardWithName:@(pasteboard)] : NSPasteboard.generalPasteboard;
		[board clearContents];
		return [board setData:[NSData dataWithBytes:png.data() length:png.size()] forType:NSPasteboardTypePNG];
	}
}

} // namespace p5m
