#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include "settingspath.h"

// AquaApp — application-level state that QML binds to (metadata, dictionary
// group, scan-popup switches, native window chrome).
class AquaApp : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString buildDate READ buildDate CONSTANT)
    Q_PROPERTY(QStringList groupNames READ groupNames CONSTANT)
    Q_PROPERTY(QString groupName READ groupName WRITE setGroupName NOTIFY groupNameChanged)
    Q_PROPERTY(bool scanPopupEnabled READ scanPopupEnabled WRITE setScanPopupEnabled NOTIFY
                   scanPopupEnabledChanged)
    Q_PROPERTY(QString autoClickLink READ autoClickLink CONSTANT)
    Q_PROPERTY(int dictBarCollapsedHeight READ dictBarCollapsedHeight WRITE setDictBarCollapsedHeight
               NOTIFY dictBarHeightChanged)
    Q_PROPERTY(int dictBarExpandedHeight READ dictBarExpandedHeight WRITE setDictBarExpandedHeight
               NOTIFY dictBarHeightChanged)
    Q_PROPERTY(bool scanPopupAutoHide READ scanPopupAutoHide WRITE setScanPopupAutoHide NOTIFY
                   scanPopupAutoHideChanged)
    Q_PROPERTY(bool doubleCopyEnabled READ doubleCopyEnabled WRITE setDoubleCopyEnabled NOTIFY
                   doubleCopyEnabledChanged)
    Q_PROPERTY(QString scanHotkey READ scanHotkey NOTIFY scanHotkeyChanged)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)

public:
    explicit AquaApp(QObject *parent = nullptr);

    QString version() const
    {
#ifdef GDPP_VERSION
        return QStringLiteral(GDPP_VERSION);
#else
        return QStringLiteral("0.3.0");
#endif
    }
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }
    QString buildDate() const { return QStringLiteral(__DATE__ " " __TIME__); }
    QStringList groupNames() const;
    QString groupName() const { return m_groupName; }
    void setGroupName(const QString &name);

    QString autoClickLink() const;
    int dictBarCollapsedHeight() const { return m_dictBarCollapsed; }
    void setDictBarCollapsedHeight(int value);
    int dictBarExpandedHeight() const { return m_dictBarExpanded; }
    void setDictBarExpandedHeight(int value);
    bool scanPopupEnabled() const { return m_scanPopupEnabled; }
    void setScanPopupEnabled(bool value);
    bool scanPopupAutoHide() const { return m_scanPopupAutoHide; }
    void setScanPopupAutoHide(bool value);
    bool doubleCopyEnabled() const { return m_doubleCopyEnabled; }
    void setDoubleCopyEnabled(bool value);
    QString scanHotkey() const { return m_scanHotkey; }
    // Re-registers the system-wide hotkey; returns false when the sequence is
    // invalid or already owned by another application (the old one is restored).
    Q_INVOKABLE bool setScanHotkey(const QString &sequence);
    // "system" | "zh_CN" | "en_US". Applied at startup (restart required).
    QString language() const { return m_language; }
    void setLanguage(const QString &language);

    Q_INVOKABLE void showSettings();
    Q_INVOKABLE void showScanPopup(const QString &word = QString());
    // Brings the main window to the foreground (used by the scan popup's
    // "open in main window" button).
    Q_INVOKABLE void activateMainWindow();
    // Preferred popup position: horizontally centred on the screen under the
    // mouse cursor, slightly below the top (multi-monitor friendly).
    Q_INVOKABLE QVariantMap scanPopupPlacement(int width, int height) const;

    // Registers the system-wide hotkey (Ctrl+Alt+D). Returns false when another
    // application already owns it.
    bool registerGlobalHotkey();

    // Applies native window chrome that QML cannot reach: Win11 rounded corners
    // and a dark/light aware frame for frameless windows.
    Q_INVOKABLE void applyNativeChrome(QObject *window, bool dark);

    // Article hyperlinks: maps a link URL to an action the QML view can apply.
    // Returns { action: "word"|"anchor"|"external"|"audio"|"ignore",
    //           word, anchor, url }
    Q_INVOKABLE QVariantMap resolveArticleLink(const QString &url,
                                               const QString &baseWord = QString()) const;

signals:
    void dictBarHeightChanged();
    void groupNameChanged();
    // Emitted when the global hotkey fires; QML opens the scan popup with it.
    void globalHotkeyTriggered(const QString &clipboardWord);
    void scanPopupEnabledChanged();
    void scanPopupAutoHideChanged();
    void doubleCopyEnabledChanged();
    void scanHotkeyChanged();
    void languageChanged();
    void settingsRequested();
    void scanPopupRequested(const QString &word);

private:
    int m_dictBarCollapsed = 48;
    int m_dictBarExpanded = 96;
    void onClipboardChanged();
    // Ctrl+C pressed twice while another app is in the foreground.
    Q_INVOKABLE void handleDoubleCopy();
    void setupDoubleCopyMonitor(bool enabled);

    QSettings m_settings{aquaSettingsPath(), QSettings::IniFormat};
    QString m_groupName = QStringLiteral("全部词典");
    bool m_scanPopupEnabled = true;
    bool m_scanPopupAutoHide = true;
    QString m_lastClipboardWord;
    bool m_doubleCopyEnabled = false;
    QString m_scanHotkey = QStringLiteral("Ctrl+Alt+Q");
    QString m_language = QStringLiteral("system");
};
