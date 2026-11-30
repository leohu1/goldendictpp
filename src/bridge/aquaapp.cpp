#include "aquaapp.h"
#include "settingspath.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

AquaApp::AquaApp(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("GoldenDictPP"), QStringLiteral("Aqua"))
{
    m_scanPopupEnabled =
        m_settings.value(QStringLiteral("scan/enabled"), true).toBool();
    m_scanPopupAutoHide =
        m_settings.value(QStringLiteral("scan/autoHide"), true).toBool();

    if (auto *clip = QGuiApplication::clipboard())
        connect(clip, &QClipboard::dataChanged, this, &AquaApp::onClipboardChanged);
}

void AquaApp::onClipboardChanged()
{
    if (!m_scanPopupEnabled)
        return;
    // Only react when the user is working in another app (classic GoldenDict
    // "select + copy" scanning). Skip when one of our windows owns focus.
    if (QGuiApplication::focusWindow())
        return;

    const QString text = QGuiApplication::clipboard()->text().trimmed();
    if (text.isEmpty() || text.size() > 64)
        return;
    if (text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r')))
        return;
    // Only single-token text; sentences would fire on every copy.
    for (const QChar c : text) {
        if (c.isSpace())
            return;
    }
    if (text.compare(m_lastClipboardWord, Qt::CaseInsensitive) == 0)
        return;
    m_lastClipboardWord = text;
    emit scanPopupRequested(text);
}

QStringList AquaApp::groupNames() const
{
    return {QStringLiteral("全部词典"), QStringLiteral("英汉双解"), QStringLiteral("专业词库"),
            QStringLiteral("我的生词本")};
}

void AquaApp::setGroupName(const QString &name)
{
    if (m_groupName == name)
        return;
    m_groupName = name;
    emit groupNameChanged();
}

void AquaApp::setScanPopupEnabled(bool value)
{
    if (m_scanPopupEnabled == value)
        return;
    m_scanPopupEnabled = value;
    m_settings.setValue(QStringLiteral("scan/enabled"), value);
    emit scanPopupEnabledChanged();
}

void AquaApp::setScanPopupAutoHide(bool value)
{
    if (m_scanPopupAutoHide == value)
        return;
    m_scanPopupAutoHide = value;
    m_settings.setValue(QStringLiteral("scan/autoHide"), value);
    emit scanPopupAutoHideChanged();
}

void AquaApp::showSettings()
{
    emit settingsRequested();
}

void AquaApp::showScanPopup(const QString &word)
{
    emit scanPopupRequested(word);
}

void AquaApp::applyNativeChrome(QObject *window, bool dark)
{
#ifdef Q_OS_WIN
    auto *w = qobject_cast<QWindow *>(window);
    if (!w)
        return;
    const HWND hwnd = reinterpret_cast<HWND>(w->winId());
    if (!hwnd)
        return;

    // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
    const DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));

    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
    const BOOL useDark = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}
