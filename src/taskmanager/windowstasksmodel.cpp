/*
    SPDX-FileCopyrightText: 2026 KFenetre contributors

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "windowstasksmodel.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <dwmapi.h>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <QTimer>
#include <QHash>
#include <QUrl>

#include <KApplicationTrader>
#include <KService>

#include <algorithm>

namespace
{
// HSHELL_* values (not all are in the public SDK headers)
constexpr WPARAM kWindowCreated = 1;
constexpr WPARAM kWindowDestroyed = 2;
constexpr WPARAM kWindowActivated = 4;
constexpr WPARAM kRedraw = 6;
constexpr WPARAM kRudeAppActivated = 0x8004;
constexpr WPARAM kFlash = 0x8006;

const wchar_t kHookClass[] = L"KFenetreTasksShellHook";

// Map an executable (by lower-case base name) to the .desktop entry whose Exec runs it, so that
// windows match pinned launchers and show the application name. Rebuilt when the sycoca changes.
KService::Ptr serviceForExe(const QString &exePath)
{
    static QHash<QString, KService::Ptr> cache;
    static bool built = false;
    const QString key = QFileInfo(exePath).completeBaseName().toLower();
    if (key.isEmpty()) {
        return {};
    }
    auto build = [] {
        cache.clear();
        const auto services = KApplicationTrader::query([](const KService::Ptr &) {
            return true;
        });
        for (const KService::Ptr &svc : services) {
            QString exec = svc->exec().trimmed();
            QString first;
            if (exec.startsWith(QLatin1Char('"'))) {
                first = exec.mid(1, qMax(0, exec.indexOf(QLatin1Char('"'), 1) - 1));
            } else {
                first = exec.section(QLatin1Char(' '), 0, 0);
            }
            const QString base = QFileInfo(first).completeBaseName().toLower();
            if (!base.isEmpty() && !cache.contains(base)) {
                cache.insert(base, svc);
            }
        }
        built = true;
    };
    if (!built) {
        build();
    }
    return cache.value(key);
}

QIcon windowIcon(HWND hwnd)
{
    HICON hicon = nullptr;
    DWORD_PTR r = 0;
    for (WPARAM kind : {ICON_BIG, ICON_SMALL2, ICON_SMALL}) {
        if (SendMessageTimeoutW(hwnd, WM_GETICON, kind, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 50, &r) && r) {
            hicon = reinterpret_cast<HICON>(r);
            break;
        }
    }
    if (!hicon) {
        hicon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON));
    }
    if (!hicon) {
        hicon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM));
    }
    if (!hicon) {
        return {};
    }
    ICONINFO info{};
    if (!GetIconInfo(hicon, &info)) {
        return {};
    }
    BITMAP bm{};
    GetObject(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof(bm), &bm);
    const int w = bm.bmWidth, h = bm.bmHeight;
    QImage img;
    if (info.hbmColor && w > 0 && h > 0) {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        img = QImage(w, h, QImage::Format_ARGB32);
        HDC dc = GetDC(nullptr);
        GetDIBits(dc, info.hbmColor, 0, h, img.bits(), &bi, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        // Icons without an alpha channel decode with alpha 0; make them opaque.
        bool anyAlpha = false;
        for (int y = 0; y < h && !anyAlpha; ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < w; ++x) {
                if (qAlpha(line[x])) {
                    anyAlpha = true;
                    break;
                }
            }
        }
        if (!anyAlpha) {
            img = img.convertToFormat(QImage::Format_RGB32);
        }
    }
    if (info.hbmColor) {
        DeleteObject(info.hbmColor);
    }
    if (info.hbmMask) {
        DeleteObject(info.hbmMask);
    }
    return img.isNull() ? QIcon() : QIcon(QPixmap::fromImage(img));
}

QString windowTitle(HWND hwnd)
{
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) {
        return {};
    }
    QString title(len + 1, QChar());
    const int got = GetWindowTextW(hwnd, reinterpret_cast<wchar_t *>(title.data()), len + 1);
    title.truncate(got);
    return title;
}

QString processPath(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return {};
    }
    wchar_t buffer[MAX_PATH * 4];
    DWORD size = static_cast<DWORD>(std::size(buffer));
    QString path;
    if (QueryFullProcessImageNameW(process, 0, buffer, &size)) {
        path = QString::fromWCharArray(buffer, static_cast<int>(size));
    }
    CloseHandle(process);
    return path;
}

bool isCloaked(HWND hwnd)
{
    BOOL cloaked = FALSE;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
}

/// The usual "would the Windows taskbar list this window" filter.
bool isTaskbarWindow(HWND hwnd)
{
    if (!IsWindow(hwnd) || !IsWindowVisible(hwnd) || isCloaked(hwnd)) {
        return false;
    }
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_NOACTIVATE) {
        return false;
    }
    const bool appWindow = ex & WS_EX_APPWINDOW;
    if ((ex & WS_EX_TOOLWINDOW) && !appWindow) {
        return false;
    }
    if (GetWindow(hwnd, GW_OWNER) && !appWindow) {
        return false;
    }
    return GetWindowTextLengthW(hwnd) > 0;
}
} // namespace

namespace TaskManager
{
class WindowsTasksModel::Private
{
public:
    explicit Private(WindowsTasksModel *q)
        : q(q)
    {
    }

    HWND hwndAt(const QModelIndex &index) const
    {
        if (!index.isValid() || index.row() >= windows.size()) {
            return nullptr;
        }
        return windows.at(index.row());
    }

    int rowOf(HWND hwnd) const
    {
        const auto it = std::find(windows.cbegin(), windows.cend(), hwnd);
        return it == windows.cend() ? -1 : int(it - windows.cbegin());
    }

    void add(HWND hwnd)
    {
        if (rowOf(hwnd) >= 0 || !isTaskbarWindow(hwnd)) {
            return;
        }
        q->beginInsertRows(QModelIndex(), windows.size(), windows.size());
        windows.append(hwnd);
        q->endInsertRows();
    }

    void remove(HWND hwnd)
    {
        const int row = rowOf(hwnd);
        if (row < 0) {
            return;
        }
        q->beginRemoveRows(QModelIndex(), row, row);
        windows.removeAt(row);
        q->endRemoveRows();
        flashing.removeAll(hwnd);
        if (active == hwnd) {
            active = nullptr;
        }
    }

    void changed(HWND hwnd, const QList<int> &roles = {})
    {
        const int row = rowOf(hwnd);
        if (row >= 0) {
            Q_EMIT q->dataChanged(q->index(row), q->index(row), roles);
        }
    }

    void setActive(HWND hwnd)
    {
        const HWND old = active;
        active = hwnd;
        lastActivated[hwnd] = QDateTime::currentDateTime();
        if (old && old != hwnd) {
            changed(old, {AbstractTasksModel::IsActive});
        }
        changed(hwnd, {AbstractTasksModel::IsActive, AbstractTasksModel::LastActivated});
    }

    void handleShellHook(WPARAM what, LPARAM lparam)
    {
        const HWND hwnd = reinterpret_cast<HWND>(lparam);
        switch (what) {
        case kWindowCreated:
            add(hwnd);
            break;
        case kWindowDestroyed:
            remove(hwnd);
            break;
        case kWindowActivated:
        case kRudeAppActivated:
            // The activated window may only now become eligible (e.g. late title).
            add(hwnd);
            setActive(hwnd);
            flashing.removeAll(hwnd);
            changed(hwnd, {AbstractTasksModel::IsDemandingAttention});
            break;
        case kRedraw:
            if (rowOf(hwnd) < 0) {
                add(hwnd);
            }
            changed(hwnd, {Qt::DisplayRole, AbstractTasksModel::IsMinimized, AbstractTasksModel::IsMaximized});
            break;
        case kFlash:
            if (!flashing.contains(hwnd)) {
                flashing.append(hwnd);
            }
            changed(hwnd, {AbstractTasksModel::IsDemandingAttention});
            break;
        default:
            break;
        }
    }

    static LRESULT CALLBACK hookProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto *self = reinterpret_cast<Private *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && msg == self->shellHookMessage) {
            self->handleShellHook(wp, lp);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void start()
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = &Private::hookProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kHookClass;
        RegisterClassW(&wc); // fails harmlessly if already registered

        // Shell hooks need a real top-level window (not message-only); it is never shown.
        hookWindow = CreateWindowExW(WS_EX_TOOLWINDOW, kHookClass, L"KFenetre shell hook", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
        if (hookWindow) {
            SetWindowLongPtrW(hookWindow, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            shellHookMessage = RegisterWindowMessageW(L"SHELLHOOK");
            RegisterShellHookWindow(hookWindow);
        }

        EnumWindows(
            [](HWND hwnd, LPARAM param) -> BOOL {
                auto *self = reinterpret_cast<Private *>(param);
                if (isTaskbarWindow(hwnd)) {
                    self->windows.append(hwnd);
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(this));
        // EnumWindows is top-to-bottom z-order; keep it for StackingOrder
        active = GetForegroundWindow();

        // Shell hook activation events are unreliable when Explorer is not the shell (replacement
        // mode) or for windows that activate before the hook sees them, so also poll the foreground.
        auto *poll = new QTimer(q);
        poll->setInterval(500);
        QObject::connect(poll, &QTimer::timeout, q, [this]() {
            HWND fg = GetForegroundWindow();
            if (!fg) {
                return;
            }
            HWND root = GetAncestor(fg, GA_ROOTOWNER);
            if (root) {
                fg = root;
            }
            if (fg != active && rowOf(fg) >= 0) {
                setActive(fg);
            }
        });
        poll->start();
    }

    void stop()
    {
        if (hookWindow) {
            DeregisterShellHookWindow(hookWindow);
            SetWindowLongPtrW(hookWindow, GWLP_USERDATA, 0);
            DestroyWindow(hookWindow);
            hookWindow = nullptr;
        }
    }

    WindowsTasksModel *const q;
    QList<HWND> windows;
    QList<HWND> flashing;
    QHash<HWND, QDateTime> lastActivated;
    HWND hookWindow = nullptr;
    HWND active = nullptr;
    UINT shellHookMessage = 0;
};

WindowsTasksModel::WindowsTasksModel(QObject *parent)
    : AbstractWindowTasksModel(parent)
    , d(new Private(this))
{
    d->start();
}

WindowsTasksModel::~WindowsTasksModel()
{
    d->stop();
}

int WindowsTasksModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : d->windows.size();
}

QModelIndex WindowsTasksModel::index(int row, int column, const QModelIndex &parent) const
{
    if (parent.isValid() || row < 0 || row >= d->windows.size() || column != 0) {
        return {};
    }
    return createIndex(row, column, quintptr(d->windows.at(row)));
}

QVariant WindowsTasksModel::data(const QModelIndex &index, int role) const
{
    const HWND hwnd = d->hwndAt(index);
    if (!hwnd) {
        return {};
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);

    switch (role) {
    case Qt::DisplayRole:
        return windowTitle(hwnd);
    case Qt::DecorationRole:
        return windowIcon(hwnd);
    case AppId:
    case AppName:
    case GenericName:
    case LauncherUrl:
    case LauncherUrlWithoutIcon: {
        const QString path = processPath(pid);
        const KService::Ptr svc = serviceForExe(path);
        if (role == AppId) {
            return svc ? svc->desktopEntryName() : QFileInfo(path).completeBaseName().toLower();
        }
        if (role == AppName) {
            return svc ? svc->name() : QFileInfo(path).completeBaseName().toLower();
        }
        if (role == GenericName) {
            return svc ? svc->genericName() : QString();
        }
        if (svc) {
            // Our AppDirs are not XDG data dirs, so storage ids are absolute paths: use a file URL.
            if (QDir::isAbsolutePath(svc->storageId())) {
                return QUrl::fromLocalFile(svc->entryPath());
            }
            return QUrl(QStringLiteral("applications:") + svc->storageId());
        }
        return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
    }
    case WinIdList:
        return QVariantList{qulonglong(reinterpret_cast<quintptr>(hwnd))};
    case MimeType:
        return QStringLiteral("windows/winid");
    case MimeData:
        return QByteArray::number(qulonglong(reinterpret_cast<quintptr>(hwnd)));
    case IsWindow:
        return true;
    case IsStartup:
    case IsLauncher:
    case HasLauncher:
    case IsGroupParent:
    case IsKeepBelow:
    case IsFullScreen:
    case IsFullScreenable:
    case IsVirtualDesktopsChangeable:
    case HasNoBorder:
    case CanSetNoBorder:
    case IsExcludedFromCapture:
    case SkipTaskbar:
    case SkipPager:
    case IsHidden:
        return false;
    case ChildCount:
        return 0;
    case IsGroupable:
    case IsClosable:
    case IsMovable:
    case IsResizable:
    case IsMaximizable:
    case IsMinimizable:
    case IsOnAllVirtualDesktops:
    case CanLaunchNewInstance:
    case IsMapped:
        return true;
    case IsActive:
        return hwnd == d->active;
    case IsMaximized:
        return bool(IsZoomed(hwnd));
    case IsMinimized:
        return bool(IsIconic(hwnd));
    case IsKeepAbove:
        return bool(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST);
    case VirtualDesktops:
        return QVariantList();
    case Geometry: {
        RECT r;
        return GetWindowRect(hwnd, &r) ? QRect(r.left, r.top, r.right - r.left, r.bottom - r.top) : QRect();
    }
    case ScreenGeometry: {
        RECT r;
        if (GetWindowRect(hwnd, &r)) {
            const QPoint center((r.left + r.right) / 2, (r.top + r.bottom) / 2);
            if (QScreen *screen = QGuiApplication::screenAt(center)) {
                return screen->geometry();
            }
        }
        return QRect();
    }
    case Activities:
        return QStringList();
    case IsDemandingAttention:
        return d->flashing.contains(hwnd);
    case AppPid:
        return int(pid);
    case StackingOrder:
        return d->windows.size() - index.row();
    case LastActivated:
        return d->lastActivated.value(hwnd);
    default:
        return {};
    }
}

void WindowsTasksModel::requestActivate(const QModelIndex &index)
{
    if (const HWND hwnd = d->hwndAt(index)) {
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        }
        SetForegroundWindow(hwnd);
    }
}

void WindowsTasksModel::requestClose(const QModelIndex &index)
{
    if (const HWND hwnd = d->hwndAt(index)) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
}

void WindowsTasksModel::requestToggleMinimized(const QModelIndex &index)
{
    if (const HWND hwnd = d->hwndAt(index)) {
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_MINIMIZE);
    }
}

void WindowsTasksModel::requestToggleMaximized(const QModelIndex &index)
{
    if (const HWND hwnd = d->hwndAt(index)) {
        ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    }
}

void WindowsTasksModel::requestToggleKeepAbove(const QModelIndex &index)
{
    if (const HWND hwnd = d->hwndAt(index)) {
        const bool top = GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST;
        SetWindowPos(hwnd, top ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        d->changed(hwnd, {IsKeepAbove});
    }
}

}

#include "moc_windowstasksmodel.cpp"
