#include "aquaapp.h"

#include "core/linkutils.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QClipboard>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#endif
#include "settingspath.h"

#include <QClipboard>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QGuiApplication>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

#ifdef Q_OS_WIN
namespace {
constexpr int kHotkeyId = 0xA0A0;

// Windows delivers WM_HOTKEY to the thread message queue, not to a widget, so a
// native event filter is the simplest hook for a system-wide shortcut.
class HotkeyFilter : public QAbstractNativeEventFilter
{
public:
    explicit HotkeyFilter(AquaApp *owner)
        : m_owner(owner)
    {
    }

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
    {
        if (eventType != QByteArrayLiteral("windows_generic_MSG"))
            return false;
        auto *msg = static_cast<MSG *>(message);
        if (msg->message != WM_HOTKEY || int(msg->wParam) != kHotkeyId)
            return false;
        const QString text = QGuiApplication::clipboard()->text().trimmed();
        emit m_owner->globalHotkeyTriggered(text);
        return true;
    }

private:
    AquaApp *m_owner;
};
} // namespace
#endif

AquaApp::AquaApp(QObject *parent)
    : QObject(parent)
    , m_settings(aquaSettingsPath(), QSettings::IniFormat)
{
    m_scanPopupEnabled =
        m_settings.value(QStringLiteral("scan/enabled"), false).toBool();
    m_scanPopupAutoHide =
        m_settings.value(QStringLiteral("scan/autoHide"), true).toBool();

    m_dictBarCollapsed = m_settings.value(QStringLiteral("ui/dictBarCollapsed"), 48).toInt();
    m_dictBarExpanded = m_settings.value(QStringLiteral("ui/dictBarExpanded"), 96).toInt();
    if (auto *clip = QGuiApplication::clipboard())
        connect(clip, &QClipboard::dataChanged, this, &AquaApp::onClipboardChanged);
}

void AquaApp::onClipboardChanged()
{
    if (!m_scanPopupEnabled)
        return;
    // Only react while another application is in the foreground ("select and
    // copy" in a browser/PDF). Note: focusWindow() alone is not enough — during
    // our own paste flows Qt may report no focused window while this app is
    // still the active one, which used to pop a scan window over the app and
    // steal the keyboard from the search field.
    if (QGuiApplication::applicationState() != Qt::ApplicationInactive)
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

bool AquaApp::registerGlobalHotkey()
{
#ifdef Q_OS_WIN
    static HotkeyFilter *filter = nullptr;
    if (!filter) {
        filter = new HotkeyFilter(this);
        qApp->installNativeEventFilter(filter);
    }
    if (RegisterHotKey(nullptr, kHotkeyId, MOD_CONTROL | MOD_ALT, 'Q'))
        return true;
    fprintf(stderr, "[aqua] global hotkey Ctrl+Alt+Q unavailable (already in use)\n");
#endif
    return false;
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

QVariantMap AquaApp::resolveArticleLink(const QString &url, const QString &) const
{
    return LinkUtils::resolve(url);
}
QString AquaApp::autoClickLink() const
{
    // Test hook: after an article loads, the QML view clicks the first matching
    // link so link navigation can be verified headlessly.
    return qEnvironmentVariable("AQUA_CLICK_LINK");
}
void AquaApp::setDictBarCollapsedHeight(int value)
{
    const int bounded = qBound(36, value, 220);
    if (m_dictBarCollapsed == bounded)
        return;
    m_dictBarCollapsed = bounded;
    m_settings.setValue(QStringLiteral("ui/dictBarCollapsed"), m_dictBarCollapsed);
    m_settings.sync();
    emit dictBarHeightChanged();
}

void AquaApp::setDictBarExpandedHeight(int value)
{
    const int bounded = qBound(60, value, 420);
    if (m_dictBarExpanded == bounded)
        return;
    m_dictBarExpanded = bounded;
    m_settings.setValue(QStringLiteral("ui/dictBarExpanded"), m_dictBarExpanded);
    m_settings.sync();
    emit dictBarHeightChanged();
}