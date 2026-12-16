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

void toggle()
{
    ColorInfo c{};
    WCHAR device[CCHDEVICENAME]{};
    LONG e = primary(c, device);
    if (e == ERROR_DUP_NAME)
        return notify(L"Primary display is mirrored. No change made.");
    if (!e)
    {
        if (!(c.flags & Supported))
            return notify(L"HDR unavailable on the primary display.");
        SetHdr req{{DISPLAYCONFIG_DEVICE_INFO_TYPE(16), sizeof req, c.header.adapterId, c.header.id},
                   (c.flags & Enabled) ? 0u : 1u};
        e = DisplayConfigSetDeviceInfo(&req.header);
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
    // Monochrome sun, with a dark outline for light taskbars.
    WORD mask[16], pixels[16] = {0,      0x0180, 0x2184, 0x1008, 0x03c0, 0x0660, 0x0c30, 0x6c36,
                                 0x6c36, 0x0c30, 0x0660, 0x03c0, 0x1008, 0x2184, 0x0180, 0};
    for (int i = 0; i < 16; i++)
    {
        WORD row = pixels[i] | (i ? pixels[i - 1] : 0) | (i < 15 ? pixels[i + 1] : 0);
        mask[i] = _byteswap_ushort(WORD(~(row | (row << 1) | (row >> 1))));
    }
    for (auto &p : pixels)
        p = _byteswap_ushort(p);
    if (!icon.hIcon)
        icon.hIcon = CreateIcon(nullptr, 16, 16, 1, 1, (BYTE *)mask, (BYTE *)pixels);
    StringCchCopy(icon.szTip, 128,
                  hotkeyError ? L"Toggle primary HDR (shortcut unavailable)" : L"Toggle primary HDR (Win+Alt+B)");
    inTray = Shell_NotifyIcon(NIM_ADD, &icon) != FALSE;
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
        return (inTray ? 1 : 0) | (hotkeyError ? 0 : 2) | (hooked ? 4 : 0);
    case WM_TIMER:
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
            HMENU menu = CreatePopupMenu();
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
                            "tray=%d shortcutReady=%d hook=%d\r\n",
                            device, e, !!(c.flags & Supported), !!(c.flags & Enabled), c.mode, err, !!running,
                            !!(state & 1), !!(state & 2), !!(state & 4));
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
