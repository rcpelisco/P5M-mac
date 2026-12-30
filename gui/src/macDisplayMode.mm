#include "macDisplayMode.h"
#include "macRefreshMatch.h"

#include <QWindow>

#import <AppKit/AppKit.h>

static CGDirectDisplayID changed_display = kCGNullDirectDisplay;
static CGDisplayModeRef original_mode = nullptr;
static CGDisplayModeRef stream_mode = nullptr;

static bool setMode(CGDirectDisplayID display, CGDisplayModeRef mode)
{
	CGDisplayConfigRef config = nullptr;
	if (CGBeginDisplayConfiguration(&config) != kCGErrorSuccess)
		return false;
	// App only: macOS goes back to the user's mode when the process ends,
	// however it ends.
	if (CGConfigureDisplayWithDisplayMode(config, display, mode, nullptr) != kCGErrorSuccess) {
		CGCancelDisplayConfiguration(config);
		return false;
	}
	return CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly) == kCGErrorSuccess;
}

static void forgetModes()
{
	CGDisplayModeRelease(original_mode);
	CGDisplayModeRelease(stream_mode);
	original_mode = stream_mode = nullptr;
	changed_display = kCGNullDirectDisplay;
}

void restoreMacDisplay()
{
	if (changed_display == kCGNullDirectDisplay)
		return;
	CGDisplayModeRef now = CGDisplayCopyDisplayMode(changed_display); // null once unplugged
	if (now && CGDisplayModeGetIODisplayModeID(now) == CGDisplayModeGetIODisplayModeID(stream_mode)) {
		const bool ok = setMode(changed_display, original_mode);
		NSLog(@"P5M: display %u %@ %.2f Hz", changed_display, ok ? @"back to" : @"could not go back to",
		      CGDisplayModeGetRefreshRate(original_mode));
	} else {
		NSLog(@"P5M: display %u unplugged or changed by the user; left as it is", changed_display);
	}
	CGDisplayModeRelease(now);
	forgetModes();
}

bool matchMacDisplayToStream(CGDirectDisplayID display, double fps)
{
	if (display == changed_display && display != kCGNullDirectDisplay)
		return false;
	restoreMacDisplay();
	CGDisplayModeRef current = CGDisplayCopyDisplayMode(display);
	if (!current)
		return false;

	CFArrayRef all = CGDisplayCopyAllDisplayModes(display, (__bridge CFDictionaryRef)@{
		(__bridge NSString *)kCGDisplayShowDuplicateLowResolutionModes: @YES });
	std::vector<CGDisplayModeRef> modes;
	std::vector<double> rates;
	for (CFIndex i = 0; all && i < CFArrayGetCount(all); i++) {
		CGDisplayModeRef mode = (CGDisplayModeRef)CFArrayGetValueAtIndex(all, i);
		if (CGDisplayModeIsUsableForDesktopGUI(mode)
		    && CGDisplayModeGetWidth(mode) == CGDisplayModeGetWidth(current)
		    && CGDisplayModeGetHeight(mode) == CGDisplayModeGetHeight(current)
		    && CGDisplayModeGetPixelWidth(mode) == CGDisplayModeGetPixelWidth(current)
		    && CGDisplayModeGetPixelHeight(mode) == CGDisplayModeGetPixelHeight(current)) {
			modes.push_back(mode);
			rates.push_back(CGDisplayModeGetRefreshRate(mode));
		}
	}

	const double before = CGDisplayModeGetRefreshRate(current);
	const int choice = p5m::display::chooseStreamRefresh(before, fps, rates);
	bool changed = false;
	if (choice >= 0) {
		changed = setMode(display, modes[choice]);
		NSLog(@"P5M: display %u %@ %.2f Hz -> %.2f Hz for a %.0f fps stream", display,
		      changed ? @"changed" : @"refused", before, rates[choice], fps);
		if (changed) {
			changed_display = display;
			original_mode = CGDisplayModeRetain(current);
			stream_mode = CGDisplayModeRetain(modes[choice]);
		}
	}
	if (all)
		CFRelease(all);
	CGDisplayModeRelease(current);
	return changed;
}

void matchMacDisplayToStream(QWindow *window, double fps)
{
	NSView *view = reinterpret_cast<NSView *>(window->winId());
	NSScreen *screen = view.window.screen;
	if (!screen)
		return;
	// A variable-refresh screen already follows the stream's own rhythm.
	if (screen.maximumRefreshInterval - screen.minimumRefreshInterval > 0.0001 * screen.maximumRefreshInterval) {
		restoreMacDisplay();
		return;
	}
	matchMacDisplayToStream([screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue], fps);
}
