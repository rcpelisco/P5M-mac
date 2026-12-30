// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <CoreFoundation/CoreFoundation.h>
#include <cstdint>
#include <ctime>

namespace p5m {

// Sleeps until the deadline while serving this thread's run loop. With nothing
// scheduled on it (the controller is off) CFRunLoopRunInMode returns at once,
// and asking again until the deadline kept a whole core busy.
template <class Now>
void runLoopWaitUntil(uint64_t deadline_ns, Now now)
{
	for(uint64_t t = now(); t < deadline_ns; t = now())
	{
		const uint64_t left = deadline_ns - t;
		if(CFRunLoopRunInMode(kCFRunLoopDefaultMode, double(left) / 1e9, true) != kCFRunLoopRunFinished)
			continue;
		const timespec rest = { time_t(left / 1'000'000'000), long(left % 1'000'000'000) };
		nanosleep(&rest, nullptr);
	}
}
}
