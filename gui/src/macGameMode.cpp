// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "macGameMode.h"

#include <notify.h>

bool macGameModeOn()
{
    // The notification bluetoothd itself follows to speed controllers up.
    // Undocumented, and only read: checked on macOS 27.
    static const int token = [] {
        int t = NOTIFY_TOKEN_INVALID;
        if (notify_register_check("com.apple.system.console_mode_changed", &t) != NOTIFY_STATUS_OK)
            return int(NOTIFY_TOKEN_INVALID);
        return t;
    }();
    uint64_t state = 0;
    return token != NOTIFY_TOKEN_INVALID && notify_get_state(token, &state) == NOTIFY_STATUS_OK && state != 0;
}
