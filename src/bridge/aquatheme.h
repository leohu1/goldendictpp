#pragma once

#include <QColor>
#include "settingspath.h"
#include <QObject>
#include <QSettings>
#include <QString>

// AquaTheme — the single source of truth for every design token used by the shell.
// Values mirror docs/design-proposal.md §4 and mockup/index.html.
class AquaTheme : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY darkChanged)

    // Surfaces
    Q_PROPERTY(QColor window READ window NOTIFY darkChanged)
    Q_PROPERTY(QColor windowGlass READ windowGlass NOTIFY darkChanged)
    Q_PROPERTY(QColor sidebar READ sidebar NOTIFY darkChanged)
    Q_PROPERTY(QColor toolbar READ toolbar NOTIFY darkChanged)
    Q_PROPERTY(QColor surface1 READ surface1 NOTIFY darkChanged)
    Q_PROPERTY(QColor surface2 READ surface2 NOTIFY darkChanged)

    // Lines
    Q_PROPERTY(QColor separator READ separator NOTIFY darkChanged)
    Q_PROPERTY(QColor hairline READ hairline NOTIFY darkChanged)

    // Text
    Q_PROPERTY(QColor label READ label NOTIFY darkChanged)
    Q_PROPERTY(QColor label2 READ label2 NOTIFY darkChanged)
    Q_PROPERTY(QColor label3 READ label3 NOTIFY darkChanged)

    // Accents
    Q_PROPERTY(QColor accent READ accent NOTIFY accentChanged)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY accentChanged)
    Q_PROPERTY(QColor green READ green NOTIFY darkChanged)
    Q_PROPERTY(QColor orange READ orange NOTIFY darkChanged)
    Q_PROPERTY(QColor purple READ purple NOTIFY darkChanged)
    Q_PROPERTY(QColor red READ red NOTIFY darkChanged)

    // Fills
    Q_PROPERTY(QColor fill READ fill NOTIFY darkChanged)
    Q_PROPERTY(QColor fillHover READ fillHover NOTIFY darkChanged)
    Q_PROPERTY(QColor fillActive READ fillActive NOTIFY darkChanged)
    Q_PROPERTY(QColor mark READ mark NOTIFY darkChanged)
    Q_PROPERTY(QColor segThumb READ segThumb NOTIFY darkChanged)

    // Metrics
    Q_PROPERTY(int radiusWindow READ radiusWindow CONSTANT)
    Q_PROPERTY(int radiusCard READ radiusCard CONSTANT)
    Q_PROPERTY(int radiusControl READ radiusControl CONSTANT)
    Q_PROPERTY(int sidebarWidth READ sidebarWidth WRITE setSidebarWidth NOTIFY sidebarWidthChanged)
    Q_PROPERTY(int toolbarHeight READ toolbarHeight CONSTANT)

    // Materials (backdrop blur) — off under software rendering / smoke tests.
    Q_PROPERTY(bool materials READ materials WRITE setMaterials NOTIFY materialsChanged)

public:
    explicit AquaTheme(QObject *parent = nullptr);

    bool dark() const { return m_dark; }
    void setDark(bool value);
    QString mode() const { return m_mode; }
    void setMode(const QString &mode);

    QColor window() const { return m_dark ? QColor(0x1C, 0x1C, 0x1E) : QColor(0xFF, 0xFF, 0xFF); }
    QColor windowGlass() const { return m_dark ? QColor(24, 24, 27, 173) : QColor(255, 255, 255, 168); }
    QColor sidebar() const { return m_dark ? QColor(38, 38, 42, 140) : QColor(245, 245, 247, 140); }
    QColor toolbar() const { return m_dark ? QColor(30, 30, 34, 158) : QColor(250, 250, 252, 158); }
    QColor surface1() const { return m_dark ? QColor(0x2C, 0x2C, 0x2E) : QColor(0xFF, 0xFF, 0xFF); }
    QColor surface2() const { return m_dark ? QColor(0x3A, 0x3A, 0x3C) : QColor(0xF4, 0xF4, 0xF6); }

    QColor separator() const { return m_dark ? QColor(255, 255, 255, 28) : QColor(60, 60, 67, 36); }
    QColor hairline() const { return m_dark ? QColor(255, 255, 255, 20) : QColor(0, 0, 0, 18); }

    QColor label() const { return m_dark ? QColor(0xF5, 0xF5, 0xF7) : QColor(0x1D, 0x1D, 0x1F); }
    QColor label2() const { return m_dark ? QColor(235, 235, 245, 158) : QColor(60, 60, 67, 158); }
    QColor label3() const { return m_dark ? QColor(235, 235, 245, 87) : QColor(60, 60, 67, 97); }

    QColor accent() const { return m_accent.isValid() ? m_accent : fallbackAccent(); }
    QColor accentSoft() const
    {
        QColor c = accent();
        c.setAlpha(m_dark ? 46 : 26);
        return c;
    }
    QColor green() const { return m_dark ? QColor(0x30, 0xD1, 0x58) : QColor(0x34, 0xC7, 0x59); }
    QColor orange() const { return m_dark ? QColor(0xFF, 0x9F, 0x0A) : QColor(0xFF, 0x95, 0x00); }
    QColor purple() const { return m_dark ? QColor(0xBF, 0x5A, 0xF2) : QColor(0xAF, 0x52, 0xDE); }
    QColor red() const { return m_dark ? QColor(0xFF, 0x45, 0x3A) : QColor(0xFF, 0x3B, 0x30); }

    QColor fill() const { return m_dark ? QColor(120, 120, 128, 51) : QColor(120, 120, 128, 23); }
    QColor fillHover() const { return m_dark ? QColor(120, 120, 128, 71) : QColor(120, 120, 128, 36); }
    QColor fillActive() const { return m_dark ? QColor(120, 120, 128, 97) : QColor(120, 120, 128, 56); }
    QColor mark() const { return m_dark ? QColor(255, 214, 10, 61) : QColor(255, 214, 10, 77); }
    QColor segThumb() const { return m_dark ? QColor(0x4A, 0x4A, 0x4E) : QColor(0xFF, 0xFF, 0xFF); }

    int radiusWindow() const { return 10; }
    int radiusCard() const { return 12; }
    int radiusControl() const { return 8; }
    int sidebarWidth() const { return m_sidebarWidth; }
    void setSidebarWidth(int width);
    int toolbarHeight() const { return 52; }

    bool materials() const { return m_materials; }
    void setMaterials(bool value);

signals:
    void darkChanged();
    void accentChanged();
    void materialsChanged();
    void sidebarWidthChanged();

private:
    void applyMode(const QString &mode);
    bool followsSystem() const { return m_mode == QLatin1String("system"); }
    void syncFromSystem();
    QColor fallbackAccent() const { return m_dark ? QColor(0x0A, 0x84, 0xFF) : QColor(0x00, 0x7A, 0xFF); }
    void readSystemAccent();
    void persist(const QString &key, const QVariant &value);

    QSettings m_settings{aquaSettingsPath(), QSettings::IniFormat};
    bool m_dark = false;
    QString m_mode = QStringLiteral("system");
    bool m_materials = true;
    int m_sidebarWidth = 236;
    QColor m_accent;
};
