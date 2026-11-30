#include "aquatheme.h"
#include "settingspath.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

AquaTheme::AquaTheme(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("GoldenDictPP"), QStringLiteral("Aqua"))
{
    // Material switch precedence: explicit env override > saved setting.
    const QByteArray materialsEnv = qgetenv("AQUA_MATERIALS");
    if (!materialsEnv.isEmpty())
        m_materials = materialsEnv != "0";
    else
        m_materials = m_settings.value(QStringLiteral("theme/materials"), true).toBool();
    m_sidebarWidth = qBound(180, m_settings.value(QStringLiteral("theme/sidebarWidth"), 236).toInt(),
                            360);
    if (qEnvironmentVariableIsSet("QT_QPA_PLATFORM")
        && qgetenv("QT_QPA_PLATFORM") == "offscreen") {
        m_materials = false;
    }

    if (auto *hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this] { syncFromSystem(); });
    }

    readSystemAccent();

    const QString envMode = qEnvironmentVariable("AQUA_THEME");
    if (!envMode.isEmpty()) {
        applyMode(envMode);
    } else {
        const QString savedMode = m_settings.value(QStringLiteral("theme/mode"),
                                                   QStringLiteral("system")).toString();
        if (savedMode == QLatin1String("system"))
            syncFromSystem();
        else
            applyMode(savedMode);
    }
}

void AquaTheme::persist(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
}

void AquaTheme::readSystemAccent()
{
#ifdef Q_OS_WIN
    // Windows 11 keeps the user accent in the DWM key as ABGR (0xAABBGGRR).
    QSettings dwm(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"),
                  QSettings::NativeFormat);
    bool ok = false;
    uint value = dwm.value(QStringLiteral("AccentColor")).toUInt(&ok);
    if (!ok)
        value = dwm.value(QStringLiteral("ColorizationColor")).toUInt(&ok);
    if (!ok || value == 0)
        return;
    const int r = int(value & 0xFF);
    const int g = int((value >> 8) & 0xFF);
    const int b = int((value >> 16) & 0xFF);
    QColor c(r, g, b);
    if (!c.isValid())
        return;
    // Very dark, very light or near-neutral accents make the capsule unreadable
    // or wash out the Aqua look; keep Apple blue for those.
    const int lum = (c.red() * 299 + c.green() * 587 + c.blue() * 114) / 1000;
    const int chroma = qMax(c.red(), qMax(c.green(), c.blue()))
        - qMin(c.red(), qMin(c.green(), c.blue()));
    if (lum < 40 || lum > 225 || chroma < 48)
        return;
    if (m_accent != c) {
        m_accent = c;
        emit accentChanged();
    }
#endif
}

void AquaTheme::setMaterials(bool value)
{
    if (m_materials == value)
        return;
    m_materials = value;
    persist(QStringLiteral("theme/materials"), value);
    emit materialsChanged();
}

void AquaTheme::setSidebarWidth(int width)
{
    width = qBound(180, width, 360);
    if (m_sidebarWidth == width)
        return;
    m_sidebarWidth = width;
    persist(QStringLiteral("theme/sidebarWidth"), width);
    emit sidebarWidthChanged();
}

void AquaTheme::setDark(bool value)
{
    if (m_dark == value)
        return;
    m_dark = value;
    // An explicit flip leaves "system" mode behind.
    m_mode = value ? QStringLiteral("dark") : QStringLiteral("light");
    persist(QStringLiteral("theme/mode"), m_mode);
    emit darkChanged();
    emit accentChanged(); // accentSoft depends on the mode
}

void AquaTheme::setMode(const QString &mode)
{
    const QString normalized = mode.toLower();
    if (normalized != QLatin1String("system") && normalized != QLatin1String("dark")
        && normalized != QLatin1String("light")) {
        return;
    }
    applyMode(normalized);
}

void AquaTheme::applyMode(const QString &mode)
{
    if (mode == QLatin1String("system")) {
        m_mode = mode;
        syncFromSystem();
        return;
    }
    const bool dark = (mode == QLatin1String("dark"));
    if (m_mode == mode && m_dark == dark)
        return;
    m_mode = mode;
    persist(QStringLiteral("theme/mode"), mode);
    if (m_dark != dark) {
        m_dark = dark;
        emit darkChanged();
        emit accentChanged();
    }
}

void AquaTheme::syncFromSystem()
{
    if (!QGuiApplication::styleHints())
        return;
    const bool systemDark =
        QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    if (m_dark != systemDark) {
        m_dark = systemDark;
        emit darkChanged();
        emit accentChanged();
    }
}
