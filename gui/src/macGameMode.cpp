// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "macGameMode.h"

#include <QLoggingCategory>
#include <QProcess>
#include <notify.h>
#include <unistd.h>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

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

std::string macGameModeTool()
{
    // Looked for here and not through xcrun, which offers to install the
    // developer tools on a Mac without them.
    for (const char *developer : {"/var/db/xcode_select_link", "/Applications/Xcode.app/Contents/Developer"})
    {
        const std::string tool = std::string(developer) + "/usr/bin/gamepolicyctl";
        if (access(tool.c_str(), X_OK) == 0)
            return tool;
    }
    return {};
}

bool macSetGameMode(bool on)
{
    const std::string tool = macGameModeTool();
    if (tool.empty())
        return false;
    // It takes a few milliseconds, and when quitting it has to be done before
    // P5M is gone, so it is waited for.
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QString::fromStdString(tool), {QStringLiteral("game-mode"), QStringLiteral("set"), on ? QStringLiteral("on") : QStringLiteral("auto")});
    const bool ok = process.waitForFinished(2000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (ok)
        qCInfo(chiakiGui) << "[game-mode]" << (on ? "held on while playing" : "handed back to macOS");
    else
        qCWarning(chiakiGui) << "[game-mode] could not" << (on ? "hold it on:" : "hand it back:") << process.errorString() << process.readAll().trimmed();
    return ok;
}
