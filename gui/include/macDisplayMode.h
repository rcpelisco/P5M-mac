#ifndef CHIAKI_MACDISPLAYMODE_H
#define CHIAKI_MACDISPLAYMODE_H

#include <CoreGraphics/CoreGraphics.h>

class QWindow;

// While streaming, a fixed-refresh screen whose rate is not a multiple of the
// stream's (75 Hz for 60 fps) repeats frames unevenly. These put it on a rate
// that is, at the same resolution, and put it back afterwards. macOS undoes the
// change by itself if the app quits or crashes. Main thread only.

// Matches the window's screen to `fps`. Safe to call again when the window
// moves to another screen: the previous one is restored first.
void matchMacDisplayToStream(QWindow *window, double fps);

// Restores the screen, unless its mode was changed by someone else meanwhile.
void restoreMacDisplay();

// The same, for a given display; true if its mode was changed.
bool matchMacDisplayToStream(CGDirectDisplayID display, double fps);

#endif // CHIAKI_MACDISPLAYMODE_H
