/* Black & White: the settings the port gives the game, and its window.

   Build: runblack.exe 1.3 with the unofficial 1.42 patch (PE time stamp 3d0ecf82).

   The game reads its screen from HKCU\Software\Lionhead Studios Ltd\Black & White (0x642d80): ScreenW, ScreenH
   (default 800x600), ScreenD (16), FullScreen (1), VSync, and starts the screen at 0x7ddcb0:
   - full screen: the window (WS_POPUP, topmost) covers GetSystemMetrics' screen, SetDisplayMode, a flip chain;
   - window: a framed window, a primary surface with a clipper and an off-screen 3D render target.
   The port's renderer keeps the desktop's mode, so "full screen" is a borderless window over the monitor, and
   the picture is drawn at ScreenW x ScreenH and scaled to the window. [display] in BlackAndWhiteRevived.ini sets
   those values at every start:
     mode   = fullscreen (default) or window
     width, height = the picture's size; 0 = the monitor's (full screen) or 3/4 of it (window) */
#include "port.h"
#include "log.h"
#include <stdio.h>

#define KEY "HKCU\\Software\\Lionhead Studios Ltd\\Black & White"
#define SETUP KEY "\\BWSetup"   /* the display settings */
#define EXE_STAMP 0x3d0ecf82

static HWND g_hwnd;

HWND game_window(void) { return g_hwnd; }

static WNDPROC g_game_proc;

/* The game's window procedure, seen first by the port: tests log the input and focus messages. */
static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_ACTIVATE: case WM_ACTIVATEAPP: case WM_SETFOCUS:
    case WM_KILLFOCUS: case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        log_debug("message %04x %08lx %08lx (foreground %d)", msg, (DWORD)wp, (DWORD)lp, GetForegroundWindow() == hwnd);
        break;
    }
    return CallWindowProcA(g_game_proc, hwnd, msg, wp, lp);
}

/* Tests (log level 2): which window has the keyboard, every 2 seconds. */
static DWORD WINAPI focus_watch(void *arg)
{
    for (;;) {
        Sleep(2000);
        HWND fg = GetForegroundWindow();
        char cls[64] = "", title[64] = "";
        GetClassNameA(fg, cls, sizeof cls);
        GetWindowTextA(fg, title, sizeof title);
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        log_line("foreground: %p class %s '%s' pid %lu%s", fg, cls, title, pid, fg == g_hwnd ? " (the game)" : "");
    }
}

static HWND (WINAPI *real_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);

static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                      HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    BOOL main = !parent && !g_hwnd && HIWORD(cls) && !lstrcmpA(cls, "LIONHEAD");
    if (main) background_new_window(&ex);
    HWND hwnd = real_CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (hwnd && main) {
        g_hwnd = hwnd;
        SetWindowTextA(hwnd, "Black & White");
        g_game_proc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)window_proc);
        log_line("game window %p: style %08lx ex %08lx %dx%d", hwnd, style, ex, w, h);
        background_window(hwnd);
    }
    return hwnd;
}

static void put_dword(const char *name, DWORD v) { registry_put(SETUP, name, REG_DWORD, &v, 4, FALSE); }

static void settings(void)
{
    char mode[32];
    GetPrivateProfileStringA("display", "mode", "fullscreen", mode, sizeof mode, g_ini);
    BOOL full = lstrcmpiA(mode, "window") != 0 && !g_background;
    int mw = GetSystemMetrics(SM_CXSCREEN), mh = GetSystemMetrics(SM_CYSCREEN);
    int w = ini_int("display", "width", 0), h = ini_int("display", "height", 0);
    if (w <= 0 || h <= 0) {
        w = full ? mw : mw * 3 / 4;
        h = full ? mh : mh * 3 / 4;
    }
    w &= ~1;   /* the game makes both even */
    h &= ~1;
    put_dword("FullScreen", full);
    put_dword("ScreenW", w);
    put_dword("ScreenH", h);
    put_dword("ScreenD", 32);
    put_dword("VSync", ini_int("display", "vsync", 1) != 0);
    registry_put(KEY, "GameDir", REG_SZ, g_game, lstrlenA(g_game) + 1, FALSE);
    log_line("display: %s, %dx%d (monitor %dx%d)", full ? "full screen" : "window", w, h, mw, mh);
}

void game_init(HMODULE exe)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != EXE_STAMP)
        log_line("runblack.exe is not the 1.42 build (time stamp %08lx): no patches", nt->FileHeader.TimeDateStamp);
    settings();
    if (g_log_level >= 2) CloseHandle(CreateThread(NULL, 0, focus_watch, NULL, 0, NULL));
    hook_iat(exe, "USER32.dll", "CreateWindowExA", my_CreateWindowExA, (void **)&real_CreateWindowExA);
}
