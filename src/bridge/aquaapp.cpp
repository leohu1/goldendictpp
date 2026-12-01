#include "aquaapp.h"

#include "core/linkutils.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QTimer>
#include <QScreen>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#endif
#include "settingspath.h"

#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QGuiApplication>
#include <QTimer>
#include <QScreen>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

#ifdef Q_OS_WIN
namespace {
constexpr int kHotkeyId = 0xA0A0;

// ---- configurable global hotkey ------------------------------------------
UINT g_hotkeyMods = MOD_CONTROL | MOD_ALT;
UINT g_hotkeyVk = 'Q';
bool g_hotkeyRegistered = false;

bool parseHotkey(const QString &sequence, UINT *mods, UINT *vk)
{
    *mods = MOD_NOREPEAT;
    *vk = 0;
    const QStringList parts = sequence.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    for (const QString &raw : parts) {
        const QString part = raw.trimmed().toLower();
        if (part == QLatin1String("ctrl") || part == QLatin1String("control"))
            *mods |= MOD_CONTROL;
        else if (part == QLatin1String("alt"))
            *mods |= MOD_ALT;
        else if (part == QLatin1String("shift"))
            *mods |= MOD_SHIFT;
        else if (part == QLatin1String("win") || part == QLatin1String("meta")
                 || part == QLatin1String("super"))
            *mods |= MOD_WIN;
        else if (part == QLatin1String("space"))
            *vk = VK_SPACE;
        else if (part.size() == 1 && part.at(0).isLetterOrNumber())
            *vk = UINT(part.at(0).toUpper().unicode());
        else if (part.size() >= 2 && part.at(0) == QLatin1Char('f')) {
            bool ok = false;
            const int n = part.mid(1).toInt(&ok);
            if (ok && n >= 1 && n <= 24)
                *vk = UINT(VK_F1 + n - 1);
        }
    }
    return *vk != 0;
}

// ---- Ctrl+C+C scan trigger ------------------------------------------------
HHOOK g_keyboardHook = nullptr;
AquaApp *g_hookOwner = nullptr;
qint64 g_lastCopyMs = 0;
qint64 g_lastClipboardEventMs = 0;

LRESULT CALLBACK keyboardProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && g_hookOwner
        && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
        auto *info = reinterpret_cast<KBDLLHOOKSTRUCT *>(lParam);
        const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        if (info && ctrl && info->vkCode == 'C') {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (g_lastCopyMs != 0 && now - g_lastCopyMs < 550) {
                g_lastCopyMs = 0;
                QMetaObject::invokeMethod(g_hookOwner, "handleDoubleCopy",
                                          Qt::QueuedConnection);
            } else {
                g_lastCopyMs = now;
            }
        }
    }
    return CallNextHookEx(g_keyboardHook, code, wParam, lParam);
}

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
        if (!g_hotkeyRegistered)
            return false;
        QString text = QGuiApplication::clipboard()->text().trimmed();
        // Only hand over single-token text (same rule as the clipboard watcher):
        // long paragraphs/sentences would produce a pointless "not found" page.
        bool usable = !text.isEmpty() && text.size() <= 64
            && !text.contains(QLatin1Char('\n')) && !text.contains(QLatin1Char('\r'));
        if (usable) {
            for (const QChar c : text) {
                if (c.isSpace()) {
                    usable = false;
                    break;
                }
            }
        }
        if (!usable)
            text.clear();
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
    m_scanHotkey = m_settings.value(QStringLiteral("scan/hotkey"),
                                    QStringLiteral("Ctrl+Alt+Q")).toString();
    m_doubleCopyEnabled = m_settings.value(QStringLiteral("scan/doubleCopy"), false).toBool();
    if (auto *clip = QGuiApplication::clipboard())
        connect(clip, &QClipboard::dataChanged, this, &AquaApp::onClipboardChanged);
    registerGlobalHotkey();
    if (m_doubleCopyEnabled)
        setupDoubleCopyMonitor(true);
}

void AquaApp::onClipboardChanged()
{
    // Double Ctrl+C gesture: two clipboard updates in quick succession while
    // another app is focused. Works even when the popup watcher itself is off.
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const bool background =
        QGuiApplication::applicationState() != Qt::ApplicationActive;
    if (m_doubleCopyEnabled && background) {
        if (g_lastClipboardEventMs != 0 && nowMs - g_lastClipboardEventMs < 700) {
            g_lastClipboardEventMs = 0;
            handleDoubleCopy();
            return;
        }
        g_lastClipboardEventMs = nowMs;
    }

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
    UINT mods = 0;
    UINT vk = 0;
    if (!parseHotkey(m_scanHotkey, &mods, &vk)) {
        fprintf(stderr, "[aqua] cannot parse hotkey <%s>\n", qUtf8Printable(m_scanHotkey));
        return false;
    }
    if (g_hotkeyRegistered) {
        UnregisterHotKey(nullptr, kHotkeyId);
        g_hotkeyRegistered = false;
    }
    if (RegisterHotKey(nullptr, kHotkeyId, mods, vk)) {
        g_hotkeyMods = mods;
        g_hotkeyVk = vk;
        g_hotkeyRegistered = true;
        fprintf(stderr, "[aqua] global hotkey <%s> registered\n",
                qUtf8Printable(m_scanHotkey));
        return true;
    }
    fprintf(stderr, "[aqua] global hotkey <%s> unavailable (already in use)\n",
            qUtf8Printable(m_scanHotkey));
    return false;
#endif
    return false;
}

bool AquaApp::setScanHotkey(const QString &sequence)
{
    const QString previous = m_scanHotkey;
    m_scanHotkey = sequence.trimmed();
    if (!registerGlobalHotkey()) {
        m_scanHotkey = previous;
        registerGlobalHotkey();
        return false;
    }
    m_settings.setValue(QStringLiteral("scan/hotkey"), m_scanHotkey);
    m_settings.sync();
    emit scanHotkeyChanged();
    return true;
}

void AquaApp::setDoubleCopyEnabled(bool value)
{
    if (m_doubleCopyEnabled == value)
        return;
    m_doubleCopyEnabled = value;
    m_settings.setValue(QStringLiteral("scan/doubleCopy"), value);
    m_settings.sync();
    setupDoubleCopyMonitor(value);
    emit doubleCopyEnabledChanged();
}

void AquaApp::setupDoubleCopyMonitor(bool enabled)
{
    // Double Ctrl+C is detected through clipboard-update timing (see
    // onClipboardChanged): low-level keyboard hooks and GetAsyncKeyState both
    // proved unreliable while another application owns the foreground.
    g_lastClipboardEventMs = 0;
}


void AquaApp::handleDoubleCopy()
{
    if (!m_doubleCopyEnabled)
        return;
    // Same rule as the clipboard watcher: only react when another app owns the
    // foreground, so copying inside our own search field stays normal.
    if (QGuiApplication::applicationState() != Qt::ApplicationInactive)
        return;
    const QString text = QGuiApplication::clipboard()->text().trimmed();
    if (text.isEmpty() || text.size() > 64)
        return;
    if (text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r')))
        return;
    m_lastClipboardWord = text;
    fprintf(stderr, "[aqua] double-copy scan: <%s>\n", qUtf8Printable(text));
    emit scanPopupRequested(text);
}

void AquaApp::showSettings()
{
    emit settingsRequested();
}

void AquaApp::activateMainWindow()
{
    for (QWindow *window : QGuiApplication::topLevelWindows()) {
        if (!window || window->title().contains(QLatin1String("取词")))
            continue;
        if (window->windowState() & Qt::WindowMinimized)
            window->showNormal();
        window->show();
        window->raise();
        window->requestActivate();
        return;
    }
}

QVariantMap AquaApp::scanPopupPlacement(int width, int height) const
{
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect geo = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    QVariantMap result;
    result.insert(QStringLiteral("x"), geo.x() + (geo.width() - width) / 2);
    result.insert(QStringLiteral("y"), geo.y() + qRound(geo.height() * 0.18));
    return result;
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
void AquaApp::setLanguage(const QString &language)
{
    if (m_language == language)
        return;
    m_language = language;
    m_settings.setValue(QStringLiteral("ui/language"), language);
    m_settings.sync();
    emit languageChanged();
    // QML strings are cached; a restart is the reliable way to retranslate.
    fprintf(stderr, "[aqua] language set to <%s> (restart to apply)\n",
            qUtf8Printable(language));
}
