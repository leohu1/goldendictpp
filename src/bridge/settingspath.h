#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QString>

// Single shared settings store for the whole shell (theme, dictionary library,
// scan popup switches). INI on purpose: the registry backend returned
// QSettings::AccessError in this deployment environment, and an INI file is
// easy to inspect and back up (same approach as goldendict-ng's config file).
inline QString aquaSettingsPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("settings.ini"));
}
