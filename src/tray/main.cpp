/*
    SPDX-FileCopyrightText: 2026 KFenetre contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

// kfenetre-tray
//  * creates a window of class "Shell_TrayWnd" so Win32 apps' Shell_NotifyIcon() calls (delivered as
//    WM_COPYDATA, dwData == 1) reach us instead of Explorer's hidden taskbar;
//  * mirrors every notification icon as a StatusNotifierItem (KStatusNotifierItem) that Plasma's
//    system tray applet displays; clicks are sent back to the owning app's callback window;
//  * hosts a minimal org.kde.StatusNotifierWatcher;
//  * forwards everything else (AppBar messages, dwData == 0) to Explorer's real taskbar window.

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QMenu>
#include <QPixmap>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#include <KStatusNotifierItem>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace
{
// ---------------------------------------------------------------- StatusNotifierWatcher
class Watcher : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)
public:
    Watcher()
        : m_watcher(new QDBusServiceWatcher(this))
    {
        m_watcher->setConnection(QDBusConnection::sessionBus());
        m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &Watcher::serviceGone);
    }

    bool start()
    {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerObject(QStringLiteral("/StatusNotifierWatcher"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties)) {
            return false;
        }
        return bus.registerService(QStringLiteral("org.kde.StatusNotifierWatcher"));
    }

    QStringList items() const
    {
        return m_items;
    }
    bool hostRegistered() const
    {
        return true; // the Plasma system tray is the host; report ready so items register right away
    }
    int protocolVersion() const
    {
        return 0;
    }

public Q_SLOTS:
    void RegisterStatusNotifierItem(const QString &serviceOrPath)
    {
        QString service = serviceOrPath;
        QString path = QStringLiteral("/StatusNotifierItem");
        if (serviceOrPath.startsWith(QLatin1Char('/'))) {
            path = serviceOrPath;
            service = message().service();
        }
        const QString id = service + path;
        if (m_items.contains(id)) {
            return;
        }
        m_items.append(id);
        m_watcher->addWatchedService(service);
        Q_EMIT StatusNotifierItemRegistered(id);
    }
    void RegisterStatusNotifierHost(const QString &service)
    {
        m_watcher->addWatchedService(service);
        Q_EMIT StatusNotifierHostRegistered();
    }

Q_SIGNALS:
    void StatusNotifierItemRegistered(const QString &);
    void StatusNotifierItemUnregistered(const QString &);
    void StatusNotifierHostRegistered();
    void StatusNotifierHostUnregistered();

private:
    void serviceGone(const QString &service)
    {
        m_watcher->removeWatchedService(service);
        const QStringList copy = m_items;
        for (const QString &id : copy) {
            if (id.startsWith(service + QLatin1Char('/'))) {
                m_items.removeAll(id);
                Q_EMIT StatusNotifierItemUnregistered(id);
            }
        }
    }

    QDBusServiceWatcher *m_watcher;
    QStringList m_items;
};

// ---------------------------------------------------------------- tray data (Shell_NotifyIcon wire format)
// Explorer's WM_COPYDATA payload uses 32-bit handle values even on 64-bit Windows.
constexpr DWORD kTraySignature = 0x34753423;
constexpr ULONG_PTR kCopyDataTray = 1;

#pragma pack(push, 4)
struct Nid32 {
    DWORD cbSize;
    DWORD hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    DWORD hIcon;
    WCHAR szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    UINT uVersion; // union with uTimeout
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};
struct TrayData {
    DWORD signature;
    DWORD message;
    Nid32 nid;
};
#pragma pack(pop)

HWND hwndFrom32(DWORD v)
{
    return reinterpret_cast<HWND>(static_cast<LONG_PTR>(static_cast<INT32>(v)));
}

QImage imageFromHicon(HICON icon)
{
    ICONINFO ii{};
    if (!icon || !GetIconInfo(icon, &ii)) {
        return {};
    }
    QImage result;
    BITMAP bm{};
    if (ii.hbmColor && GetObject(ii.hbmColor, sizeof(bm), &bm)) {
        const int w = bm.bmWidth;
        const int h = bm.bmHeight;
        QImage img(w, h, QImage::Format_ARGB32);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h; // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        HDC dc = GetDC(nullptr);
        GetDIBits(dc, ii.hbmColor, 0, h, img.bits(), &bi, DIB_RGB_COLORS);
        bool hasAlpha = false;
        for (int y = 0; y < h && !hasAlpha; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < w; ++x) {
                if (qAlpha(line[x]) != 0) {
                    hasAlpha = true;
                    break;
                }
            }
        }
        if (!hasAlpha) {
            // Pre-XP style icon: transparency comes from the AND mask.
            QImage mask(w, h, QImage::Format_ARGB32);
            if (ii.hbmMask) {
                BITMAPINFO mi = bi;
                GetDIBits(dc, ii.hbmMask, 0, h, mask.bits(), &mi, DIB_RGB_COLORS);
            }
            for (int y = 0; y < h; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                const QRgb *m = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
                for (int x = 0; x < w; ++x) {
                    const bool transparent = (m[x] & 0x00ffffff) != 0;
                    line[x] = transparent ? 0 : (line[x] | 0xff000000);
                }
            }
        }
        ReleaseDC(nullptr, dc);
        result = img;
    }
    if (ii.hbmColor) {
        DeleteObject(ii.hbmColor);
    }
    if (ii.hbmMask) {
        DeleteObject(ii.hbmMask);
    }
    return result;
}

// ---------------------------------------------------------------- one Win32 tray icon
class TrayItem : public QObject
{
    Q_OBJECT
public:
    TrayItem(HWND owner, UINT uid, QObject *parent)
        : QObject(parent)
        , m_owner(owner)
        , m_uid(uid)
    {
        const QString id = QStringLiteral("kfenetre-%1-%2").arg(quintptr(owner), 0, 16).arg(uid);
        m_item = new KStatusNotifierItem(id, this);
        m_item->setCategory(KStatusNotifierItem::ApplicationStatus);
        m_item->setStandardActionsEnabled(false);
        // The menu is only a trigger: when Plasma asks for it we forward a right click to the app,
        // which pops up its own native menu at the cursor.
        m_menu = new QMenu();
        m_menu->setAttribute(Qt::WA_DontShowOnScreen); // never visible: it only exists to be asked for
        m_menu->addAction(QStringLiteral(" "));
        connect(m_menu, &QMenu::aboutToShow, this, [this]() {
            sendMouse(true);
            // KStatusNotifierItem toggles: if it still thinks the menu is open the next click only hides it.
            QTimer::singleShot(0, m_menu, &QMenu::hide);
        });
        m_item->setContextMenu(m_menu);
        connect(m_item, &KStatusNotifierItem::activateRequested, this, [this](bool, const QPoint &) {
            sendMouse(false);
        });
        connect(m_item, &KStatusNotifierItem::secondaryActivateRequested, this, [this](const QPoint &) {
            send(WM_MBUTTONDOWN);
            send(WM_MBUTTONUP);
        });
    }
    ~TrayItem() override
    {
        // KStatusNotifierItem may own/delete the menu itself: destroy it first, then the menu only if still alive.
        delete m_item;
        m_item = nullptr;
        if (m_menu) {
            delete m_menu;
        }
    }

    HWND owner() const
    {
        return m_owner;
    }

    void update(const Nid32 &nid, bool add)
    {
        if (nid.uFlags & 0x1) { // NIF_MESSAGE
            m_callback = nid.uCallbackMessage;
        }
        if (nid.uFlags & 0x2) { // NIF_ICON
            const QImage img = imageFromHicon(reinterpret_cast<HICON>(static_cast<LONG_PTR>(static_cast<INT32>(nid.hIcon))));
            if (!img.isNull()) {
                m_item->setIconByPixmap(QIcon(QPixmap::fromImage(img)));
            }
        }
        if (nid.uFlags & 0x4) { // NIF_TIP
            m_tip = QString::fromWCharArray(nid.szTip);
            m_item->setToolTip(QIcon(), m_tip, QString());
            m_item->setTitle(m_tip);
        }
        if (nid.uFlags & 0x8) { // NIF_STATE
            if (nid.dwStateMask & 0x1) { // NIS_HIDDEN
                m_item->setStatus((nid.dwState & 0x1) ? KStatusNotifierItem::Passive : KStatusNotifierItem::Active);
            }
        } else if (add) {
            m_item->setStatus(KStatusNotifierItem::Active);
        }
    }

    void setVersion(UINT version)
    {
        m_version = version;
    }

private:
    void send(UINT event)
    {
        if (!m_callback || !IsWindow(m_owner)) {
            return;
        }
        WPARAM wp;
        LPARAM lp;
        if (m_version >= 4) {
            POINT pt;
            GetCursorPos(&pt);
            wp = MAKEWPARAM(pt.x, pt.y);
            lp = MAKELPARAM(event, m_uid);
            qInfo("kfenetre-tray: v4 callback event=0x%x pos=%ld,%ld", event, pt.x, pt.y);
        } else {
            wp = m_uid;
            lp = event;
        }
        PostMessageW(m_owner, m_callback, wp, lp);
    }

    void sendMouse(bool right)
    {
        // Menus created with TrackPopupMenu only work for the foreground window.
        DWORD pid = 0;
        GetWindowThreadProcessId(m_owner, &pid);
        AllowSetForegroundWindow(pid);
        SetForegroundWindow(m_owner);
        if (right) {
            send(WM_RBUTTONDOWN);
            send(WM_RBUTTONUP);
            if (m_version >= 4) {
                send(WM_CONTEXTMENU);
            }
        } else {
            send(WM_LBUTTONDOWN);
            send(WM_LBUTTONUP);
            if (m_version >= 4) {
                send(0x0400 /* NIN_SELECT */);
            }
        }
    }

    HWND m_owner;
    UINT m_uid;
    UINT m_callback = 0;
    UINT m_version = 0;
    QString m_tip;
    KStatusNotifierItem *m_item = nullptr;
    QPointer<QMenu> m_menu;
};

// ---------------------------------------------------------------- Shell_TrayWnd host
class TrayHost : public QObject
{
    Q_OBJECT
public:
    static TrayHost *instance;

    bool start()
    {
        instance = this;
        WNDCLASSW wc{};
        wc.lpfnWndProc = &TrayHost::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"Shell_TrayWnd";
        RegisterClassW(&wc);
        WNDCLASSW nc{};
        nc.lpfnWndProc = DefWindowProcW;
        nc.hInstance = wc.hInstance;
        nc.lpszClassName = L"TrayNotifyWnd";
        RegisterClassW(&nc);

        // Small, off-screen, topmost: FindWindow("Shell_TrayWnd") walks the z-order top-down and must
        // find us before Explorer's (hidden) taskbar.
        m_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Shell_TrayWnd", L"KFenetreTray", WS_POPUP, -32000, -32000, 40, 40, nullptr, nullptr, wc.hInstance, nullptr);
        if (!m_hwnd) {
            return false;
        }
        CreateWindowExW(0, L"TrayNotifyWnd", nullptr, WS_CHILD, 0, 0, 40, 40, m_hwnd, nullptr, wc.hInstance, nullptr);
        ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

        // Keep above Explorer's taskbar in the z-order, and re-announce ourselves so apps re-add icons.
        auto *timer = new QTimer(this);
        timer->setInterval(2000);
        connect(timer, &QTimer::timeout, this, [this]() {
            SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            cleanDead();
        });
        timer->start();
        QTimer::singleShot(500, this, [this]() {
            m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
            PostMessageW(HWND_BROADCAST, m_taskbarCreated, 0, 0);
        });
        return true;
    }

    void stop()
    {
        qDeleteAll(m_items);
        m_items.clear();
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
        }
    }

private:
    struct Key {
        HWND hwnd;
        UINT uid;
        bool operator==(const Key &o) const
        {
            return hwnd == o.hwnd && uid == o.uid;
        }
    };
    friend size_t qHash(const Key &k, size_t seed)
    {
        return qHashMulti(seed, quintptr(k.hwnd), k.uid);
    }

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        if (msg == WM_COPYDATA && instance) {
            return instance->copyData(hwnd, wp, lp);
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    LRESULT forwardToExplorer(WPARAM wp, LPARAM lp)
    {
        HWND other = nullptr;
        while ((other = FindWindowExW(nullptr, other, L"Shell_TrayWnd", nullptr))) {
            if (other == m_hwnd) {
                continue;
            }
            DWORD_PTR result = 0;
            if (SendMessageTimeoutW(other, WM_COPYDATA, wp, lp, SMTO_ABORTIFHUNG, 1000, &result)) {
                return LRESULT(result);
            }
        }
        return FALSE;
    }

    LRESULT copyData(HWND, WPARAM wp, LPARAM lp)
    {
        const auto *cds = reinterpret_cast<const COPYDATASTRUCT *>(lp);
        qInfo("kfenetre-tray: WM_COPYDATA dwData=%llu cbData=%lu", cds ? (unsigned long long)cds->dwData : 0ULL, cds ? (unsigned long)cds->cbData : 0UL);
        if (!cds || cds->dwData != kCopyDataTray || !cds->lpData || cds->cbData < sizeof(DWORD) * 2) {
            return forwardToExplorer(wp, lp); // AppBar messages etc.
        }
        TrayData td{};
        memcpy(&td, cds->lpData, qMin<size_t>(cds->cbData, sizeof(td)));
        if (td.signature != kTraySignature) {
            return forwardToExplorer(wp, lp);
        }
        handle(td.message, td.nid);
        return TRUE;
    }

    void handle(DWORD message, const Nid32 &nid)
    {
        const Key key{hwndFrom32(nid.hWnd), nid.uID};
        qInfo("kfenetre-tray: NIM %lu hwnd=%p uid=%u flags=0x%x", (unsigned long)message, (void *)key.hwnd, key.uid, nid.uFlags);
        DWORD ownerPid = 0;
        GetWindowThreadProcessId(key.hwnd, &ownerPid);
        if (ownerPid == GetCurrentProcessId()) {
            return; // never mirror our own icons (would recurse)
        }
        switch (message) {
        case 0: // NIM_ADD
        case 1: { // NIM_MODIFY
            TrayItem *item = m_items.value(key);
            const bool add = !item;
            if (!item) {
                item = new TrayItem(key.hwnd, key.uid, this);
                m_items.insert(key, item);
            }
            item->update(nid, add);
            break;
        }
        case 2: // NIM_DELETE
            if (TrayItem *gone = m_items.take(key)) {
                gone->deleteLater(); // never destroy inside the WM_COPYDATA handler
            }
            break;
        case 4: // NIM_SETVERSION
            if (TrayItem *item = m_items.value(key)) {
                item->setVersion(nid.uVersion);
            }
            break;
        default:
            break;
        }
    }

    void cleanDead()
    {
        for (auto it = m_items.begin(); it != m_items.end();) {
            if (!IsWindow(it.key().hwnd)) {
                it.value()->deleteLater();
                it = m_items.erase(it);
            } else {
                ++it;
            }
        }
    }

    HWND m_hwnd = nullptr;
    UINT m_taskbarCreated = 0;
    QHash<Key, TrayItem *> m_items;
};

TrayHost *TrayHost::instance = nullptr;
} // namespace

int main(int argc, char **argv)
{
    // Match the DPI awareness of the apps we talk to: the cursor position we hand to them in tray
    // callback messages must be in physical pixels, not DPI-virtualised ones.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Do not export the placeholder menu over DBusMenu: the Plasma tray would render it itself (as a blank
    // popup). Without a Menu object Plasma calls ContextMenu(x, y), which our hidden QMenu turns into a
    // right-click on the owning Win32 app.
    qputenv("KSNI_NO_DBUSMENU", "1");
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName(QStringLiteral("kfenetre-tray"));

    // The watcher runs in its own process: KStatusNotifierItem queries it synchronously over D-Bus,
    // which cannot work against a service living in the same event loop.
    if (app.arguments().contains(QStringLiteral("--watcher"))) {
        Watcher watcher;
        if (!watcher.start()) {
            qWarning("kfenetre-tray: org.kde.StatusNotifierWatcher is already owned");
            return 1;
        }
        return app.exec();
    }
    TrayHost host;
    if (!host.start()) {
        qCritical("kfenetre-tray: cannot create Shell_TrayWnd");
        return 1;
    }
    const int rc = app.exec();
    host.stop();
    return rc;
}

#include "main.moc"
