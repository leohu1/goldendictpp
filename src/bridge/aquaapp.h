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

public:
    explicit AquaApp(QObject *parent = nullptr);

    QString version() const { return QStringLiteral("0.3.0-m2"); }
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }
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

    Q_INVOKABLE void showSettings();
    Q_INVOKABLE void showScanPopup(const QString &word = QString());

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
    void settingsRequested();
    void scanPopupRequested(const QString &word);

private:
    int m_dictBarCollapsed = 48;
    int m_dictBarExpanded = 96;
    void onClipboardChanged();

    QSettings m_settings{aquaSettingsPath(), QSettings::IniFormat};
    QString m_groupName = QStringLiteral("全部词典");
    bool m_scanPopupEnabled = true;
    bool m_scanPopupAutoHide = true;
    QString m_lastClipboardWord;
};
