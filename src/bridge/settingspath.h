#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

// Single shared settings store for the whole shell (theme, dictionary library,
// scan popup switches). INI on purpose: the registry backend returned
// QSettings::AccessError in this deployment environment, and an INI file is
// easy to inspect and back up (same approach as goldendict-ng's config file).
inline QString aquaSettingsPath()
{
    // AQUA_SETTINGS=<file> : run against an isolated INI (UI/drag tests), so a
    // test can rewrite dictionary folders and chip order without touching the
    // user's real profile.
    const QString override = qEnvironmentVariable("AQUA_SETTINGS");
    if (!override.isEmpty()) {
        const QFileInfo info(override);
        QDir().mkpath(info.absolutePath());
        return info.absoluteFilePath();
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("settings.ini"));
}
