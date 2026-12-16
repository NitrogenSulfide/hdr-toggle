#include <windows.h>

#include <cstdio>
#include <shellapi.h>
#include <strsafe.h>
#include <vector>

// Windows 11 24H2 wingdi.h packets for building with older SDKs.
struct ColorInfo
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 flags, encoding, bits, mode;
};
struct SetHdr
{
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 enabled;
};
static_assert(sizeof(ColorInfo) == 36 && sizeof(SetHdr) == 24);
constexpr UINT32 Supported = 16, Enabled = 32;
constexpr UINT Callback = WM_APP + 1, Status = WM_APP + 2;
constexpr wchar_t Name[] = L"PrimaryHdrToggle.Win32.v1";
NOTIFYICONDATA icon{};
UINT taskbar;
DWORD hotkeyError;
bool inTray;
DWORD hookThreadId;
HANDLE hookThread;
HANDLE ready;
bool hooked;
HWND window;

// If the shell owns Win+Alt+B, suppress only that chord. No input is
// recorded. Defer all display work to the message loop.
LRESULT CALLBACK keyboard(int code, WPARAM wp, LPARAM lp)
{
    static bool held = false;
    if (code == HC_ACTION)
    {
        auto &key = *reinterpret_cast<const KBDLLHOOKSTRUCT *>(lp);
        if (key.vkCode == 'B' && !(key.flags & LLKHF_LOWER_IL_INJECTED))
        {
            if (held)
            {
                if (key.flags & LLKHF_UP)
                    held = false;
                return 1;
            }
            auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
            if (!(key.flags & LLKHF_UP) && (down(VK_LWIN) || down(VK_RWIN)) && down(VK_MENU) && !down(VK_CONTROL) &&
                !down(VK_SHIFT))
            {
                held = PostMessage(window, WM_HOTKEY, 1, 0) != FALSE;
                if (held)
                    return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// Keep the hook responsive even when the display driver blocks the UI thread.
DWORD WINAPI listen(void *)
{
    MSG msg{};
    PeekMessage(&msg, nullptr, 0, 0, PM_NOREMOVE);
    HHOOK hook = SetWindowsHookEx(WH_KEYBOARD_LL, keyboard, GetModuleHandle(nullptr), 0);
    hooked = hook != nullptr;
    SetEvent(ready);
    if (!hook)
        return 1;
    while (GetMessage(&msg, nullptr, 0, 0) > 0)
        DispatchMessage(&msg);
    UnhookWindowsHookEx(hook);
    return 0;
}

LONG primary(ColorInfo &info, WCHAR *device)
{
    MONITORINFOEX mon{};
    mon.cbSize = sizeof mon;
    if (!GetMonitorInfo(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mon))
        return ERROR_NOT_FOUND;
    StringCchCopy(device, CCHDEVICENAME, mon.szDevice);
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        UINT32 n, m;
        LONG e = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &n, &m);
        if (e)
            return e;
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(n);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
        e = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &n, paths.data(), &m, modes.data(), nullptr);
        if (e == ERROR_INSUFFICIENT_BUFFER)
            continue;
        if (e)
            return e;
        bool found = false;
        for (UINT32 i = 0; i < n; ++i)
        {
            const auto &s = paths[i].sourceInfo;
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof source, s.adapterId, s.id};
            e = DisplayConfigGetDeviceInfo(&source.header);
            if (e)
                return e;
            if (lstrcmpi(source.viewGdiDeviceName, device))
                continue;
            if (found)
                return ERROR_DUP_NAME;
            found = true;
            const auto &t = paths[i].targetInfo;
            info.header = {DISPLAYCONFIG_DEVICE_INFO_TYPE(15), sizeof info, t.adapterId, t.id};
        }
        if (!found)
            return ERROR_NOT_FOUND;
        return DisplayConfigGetDeviceInfo(&info.header);
    }
    return ERROR_RETRY;
}

void notify(const WCHAR *msg)
{
    auto note = icon;
    note.uFlags = NIF_INFO;
    note.dwInfoFlags = NIIF_WARNING | NIIF_NOSOUND;
    StringCchCopy(note.szInfoTitle, 64, L"HDR Toggle");
    StringCchCopy(note.szInfo, 256, msg);
    Shell_NotifyIcon(NIM_MODIFY, &note);
}

enum class HdrState { Unknown, Off, On, Unavailable };
HdrState shown = HdrState::Unknown;
constexpr const char *labels[] = {"unknown", "OFF", "ON", "unavailable"};

HdrState readState()
{
    ColorInfo c{};
    WCHAR device[CCHDEVICENAME]{};
    LONG error = primary(c, device);
    if (error == ERROR_DUP_NAME || (!error && !(c.flags & Supported)))
        return HdrState::Unavailable;
    if (error)
        return HdrState::Unknown;
    return c.mode == 2 ? HdrState::On : HdrState::Off; // DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR
}

// A color icon resource with a one-pixel border for light and dark taskbars.
HICON sun(HdrState state)
{
    struct
    {
        BITMAPINFOHEADER header;
        DWORD pixels[16][16];
        DWORD mask[16];
    } image{};
    image.header = {sizeof(BITMAPINFOHEADER), 16, 32, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    bool on = state == HdrState::On;
    bool off = state == HdrState::Off;
    WORD rows[18] = {0, 0, 0x0180, 0x2184, 0x1188, 0x03c0, 0x0660, 0x0c30, 0x7c3e,
                     0x7c3e, 0x0c30, 0x0660, 0x03c0, 0x1188, 0x2184, 0x0180, 0, 0};
    if (on)
        for (int i = 6; i <= 11; ++i)
            rows[i] |= 0x03c0;
    if (!on && !off)
    {
        ZeroMemory(rows, sizeof rows);
        rows[8] = rows[9] = 0x0ff0;
    }
    DWORD color = on ? 0xffffc431 : off ? 0xffd3deea : 0xffadb4be;
    for (int y = 0; y < 16; ++y)
    {
        unsigned nearBits = rows[y] | rows[y+1] | rows[y+2];
        unsigned border = nearBits | (nearBits << 1) | (nearBits >> 1);
        image.mask[y] = _byteswap_ushort(WORD(~border));
        for (int x = 0; x < 16; ++x)
        {
            unsigned bit = 1u << x;
            image.pixels[y][x] = (rows[y+1] & bit) ? color : (border & bit) ? 0xff202630 : 0;
        }
    }
    return CreateIconFromResourceEx(reinterpret_cast<BYTE *>(&image), sizeof image, TRUE,
                                    0x00030000, 16, 16, LR_DEFAULTCOLOR);
}

void refreshIcon(bool adding = false)
{
    HdrState state = readState();
    if (!adding && (!inTray || (state == shown && icon.hIcon)))
        return;
    auto next = icon;
    next.hIcon = sun(state);
    if (!next.hIcon)
        return;
    StringCchPrintf(next.szTip, 128, L"Primary HDR %hs  |  %s", labels[int(state)],
                    hotkeyError ? L"Shortcut unavailable" : L"Win+Alt+B");
    if (!Shell_NotifyIcon(adding ? NIM_ADD : NIM_MODIFY, &next))
    {
        DestroyIcon(next.hIcon);
        return;
    }
    if (icon.hIcon)
        DestroyIcon(icon.hIcon);
    icon = next;
    shown = state;
    inTray = true;
}

void toggle()
{
    ColorInfo c{};
    WCHAR device[CCHDEVICENAME]{};
    LONG e = primary(c, device);
    SetTimer(window, 2, 750, nullptr);
    if (e == ERROR_DUP_NAME)
        return notify(L"Primary display is mirrored. No change made.");
    if (!e)
    {
        if (!(c.flags & Supported))
            return notify(L"HDR unavailable on the primary display.");
        SetHdr req{{DISPLAYCONFIG_DEVICE_INFO_TYPE(16), sizeof req, c.header.adapterId, c.header.id},
                   (c.flags & Enabled) ? 0u : 1u};
        e = DisplayConfigSetDeviceInfo(&req.header);
        refreshIcon();
    }
    if (e)
    {
        WCHAR msg[128];
        StringCchPrintf(msg, 128, L"Could not switch primary HDR (Windows error %ld).", e);
        notify(msg);
    }
}

void addIcon(HWND w)
{
    icon.cbSize = sizeof icon;
    icon.hWnd = w;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = Callback;
    inTray = false;
    refreshIcon(true);
    static int retries = 0;
    if (!inTray)
    {
        if (++retries < 10)
            SetTimer(w, 1, 2000, nullptr);
        else
            KillTimer(w, 1);
    }
    else
    {
        retries = 0;
        KillTimer(w, 1);
        if (hotkeyError)
            notify(L"Win+Alt+B unavailable. Click the tray icon to toggle HDR.");
    }
}

LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (taskbar && msg == taskbar)
    {
        addIcon(w);
        return 0;
    }
    switch (msg)
    {
    case Status:
        return (inTray ? 1 : 0) | (hotkeyError ? 0 : 2) | (hooked ? 4 : 0) | (int(shown) << 3);
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_DEVICECHANGE:
    case WM_POWERBROADCAST:
        // Coalesce events while the display driver settles. No idle timer.
        SetTimer(w, 2, 500, nullptr);
        return DefWindowProc(w, msg, wp, lp);
    case WM_TIMER:
        if (wp == 2)
        {
            KillTimer(w, 2);
            refreshIcon();
            return 0;
        }
        if (!inTray)
            addIcon(w);
        return 0;
    case WM_HOTKEY:
        if (wp == 1)
            toggle();
        return 0;
    case Callback:
        if (lp == WM_LBUTTONUP)
            toggle();
        if (lp == WM_RBUTTONUP)
        {
            refreshIcon();
            HMENU menu = CreatePopupMenu();
            AppendMenu(menu, MF_STRING | MF_GRAYED, 0, icon.szTip);
            AppendMenu(menu, MF_STRING, 1, L"Toggle primary HDR");
            AppendMenu(menu, MF_STRING, 2, L"Exit");
            POINT p{};
            GetCursorPos(&p);
            SetForegroundWindow(w);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, w, nullptr);
            DestroyMenu(menu);
            PostMessage(w, WM_NULL, 0, 0);
            if (cmd == 1)
                toggle();
            if (cmd == 2)
                DestroyWindow(w);
        }
        return 0;
    case WM_DESTROY:
        if (hookThread)
        {
            PostThreadMessage(hookThreadId, WM_QUIT, 0, 0);
            WaitForSingleObject(hookThread, 2000);
            CloseHandle(hookThread);
        }
        UnregisterHotKey(w, 1);
        Shell_NotifyIcon(NIM_DELETE, &icon);
        DestroyIcon(icon.hIcon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(w, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int)
{
    constexpr UINT mods = MOD_ALT | MOD_WIN | MOD_NOREPEAT;
    if (!lstrcmpi(args, L"--check"))
    {
        ColorInfo c{};
        WCHAR device[CCHDEVICENAME]{};
        LONG e = primary(c, device);
        HWND running = FindWindow(Name, nullptr);
        DWORD err = 0;
        if (!running)
        {
            if (RegisterHotKey(nullptr, 1, mods, 'B'))
                UnregisterHotKey(nullptr, 1);
            else
                err = GetLastError();
        }
        DWORD_PTR state = 0;
        if (running && !SendMessageTimeout(running, Status, 0, 0, SMTO_ABORTIFHUNG, 2000, &state))
            err = ERROR_TIMEOUT;
        char line[256];
        int len = sprintf_s(line,
                            "Primary=%ls error=%ld HDRsupported=%d userEnabled=%d mode=%u shortcutError=%lu running=%d "
                            "tray=%d shortcutReady=%d hook=%d icon=%s\r\n",
                            device, e, !!(c.flags & Supported), !!(c.flags & Enabled), c.mode, err, !!running,
                            !!(state & 1), !!(state & 2), !!(state & 4), labels[(state >> 3) & 3]);
        DWORD written;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, len, &written, nullptr);
        return e || !(c.flags & Supported) || err || (running && (state & 3) != 3);
    }
    HANDLE lock = CreateMutex(nullptr, FALSE, Name);
    if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
        return 1;
    WNDCLASS wc{};
    wc.hInstance = inst;
    wc.lpfnWndProc = proc;
    wc.lpszClassName = Name;
    if (!RegisterClass(&wc))
        return 2;
    taskbar = RegisterWindowMessage(L"TaskbarCreated");
    HWND w = CreateWindow(Name, Name, 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!w)
        return 3;
    window = w;
    if (!RegisterHotKey(w, 1, mods, 'B'))
    {
        hotkeyError = GetLastError();
        if (hotkeyError == ERROR_HOTKEY_ALREADY_REGISTERED)
        {
            ready = CreateEvent(nullptr, TRUE, FALSE, nullptr);
            if (ready)
            {
                hookThread = CreateThread(nullptr, 0, listen, nullptr, 0, &hookThreadId);
                if (hookThread && WaitForSingleObject(ready, INFINITE) == WAIT_OBJECT_0 && hooked)
                    hotkeyError = 0;
                CloseHandle(ready);
            }
        }
    }
    addIcon(w);
    MSG msg{};
    while (GetMessage(&msg, nullptr, 0, 0) > 0)
        DispatchMessage(&msg);
    CloseHandle(lock);
    return 0;
}
