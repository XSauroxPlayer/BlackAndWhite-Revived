/* Tests in the background (BWR_TEST_BACKGROUND=1), on a PC someone is using: the game's window is never activated
   and stays behind the others, the game makes no sound and does not touch the mouse pointer or the volume, and it
   reads no keys of the person at the PC. tools/run_test.ps1 sends its keys as window messages.

   - window: WS_EX_NOACTIVATE, shown and moved without activation, SetForegroundWindow / SetActiveWindow /
     BringWindowToTop of it ignored; the game gets WM_ACTIVATEAPP "active" once, and WM_ACTIVATE /
     WM_ACTIVATEAPP "inactive" never reach it;
   - sound: every DirectSound buffer of the process is silenced (Unlock clears what was written: the buffers'
     vtables, in dsound.dll, are shared by all of them), waveOutWrite too; waveOutSetVolume and
     mixerSetControlDetails do nothing;
   - dialog boxes are never activated and are accepted (default button) as they open;
   - SetCursorPos does nothing, GetCursorPos answers the window's centre, GetAsyncKeyState answers "up".
   Windows' volume mixer is not used: it would remember the muted program in the registry. */
#include "port.h"
#include "log.h"
#include <mmsystem.h>
#include <dsound.h>
#include <string.h>

#define ENV_NAME "BWR_TEST_BACKGROUND"

BOOL g_background;

static void patch_slot(void **vtbl, int i, void *fn, void **orig)
{
    if (vtbl[i] == fn) return;
    DWORD old;
    if (!VirtualProtect(&vtbl[i], sizeof *vtbl, PAGE_READWRITE, &old)) return;
    *orig = vtbl[i];
    vtbl[i] = fn;
    VirtualProtect(&vtbl[i], sizeof *vtbl, old, &old);
}

/* ---- the window ---- */

static WNDPROC g_proc;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if ((msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) || (msg == WM_ACTIVATEAPP && !wp))
        return 0;
    return CallWindowProcA(g_proc, hwnd, msg, wp, lp);
}

static void mute_directsound(HWND hwnd);

/* game.c, before it creates the game's window and after. */
void background_new_window(DWORD *ex)
{
    if (g_background) *ex = (*ex | WS_EX_NOACTIVATE) & ~WS_EX_TOPMOST;
}

void background_window(HWND hwnd)
{
    if (!g_background || g_proc) return;
    g_proc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)window_proc);
    SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    /* Games run only while their application is active: it is told so once. Not
       WM_ACTIVATE, whose default handling would really activate the window (SetFocus). */
    PostMessageA(hwnd, WM_ACTIVATEAPP, TRUE, 0);
    mute_directsound(hwnd);
}

static BOOL (WINAPI *real_ShowWindow)(HWND, int);
static BOOL (WINAPI *real_SetWindowPos)(HWND, HWND, int, int, int, int, UINT);

static BOOL WINAPI my_ShowWindow(HWND hwnd, int cmd)
{
    if (hwnd == game_window() && cmd != SW_HIDE && cmd != SW_MINIMIZE && cmd != SW_SHOWMINNOACTIVE)
        cmd = cmd == SW_SHOW ? SW_SHOWNA : SW_SHOWNOACTIVATE;
    return real_ShowWindow(hwnd, cmd);
}

static BOOL WINAPI my_SetWindowPos(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags)
{
    if (hwnd == game_window()) flags |= SWP_NOACTIVATE | SWP_NOZORDER;
    return real_SetWindowPos(hwnd, after, x, y, w, h, flags);
}

static BOOL WINAPI my_SetForegroundWindow(HWND hwnd) { return TRUE; }
static HWND WINAPI my_SetActiveWindow(HWND hwnd) { return NULL; }
static BOOL WINAPI my_BringWindowToTop(HWND hwnd) { return TRUE; }

static BOOL WINAPI my_SetCursorPos(int x, int y) { return TRUE; }

static BOOL WINAPI my_GetCursorPos(POINT *p)
{
    RECT r = { 0, 0, 0, 0 };
    HWND hwnd = game_window();
    if (hwnd) GetClientRect(hwnd, &r);
    p->x = r.right / 2;
    p->y = r.bottom / 2;
    if (hwnd) ClientToScreen(hwnd, p);
    return TRUE;
}

static SHORT WINAPI my_GetAsyncKeyState(int key) { return 0; }

/* Dialog boxes: Windows activates them itself, so a CBT hook of the thread refuses
   that while one is open, and the dialog is accepted as it opens (its default button). */
static DLGPROC g_dialog_proc;

static LRESULT CALLBACK no_activation(int code, WPARAM wp, LPARAM lp)
{
    return code == HCBT_ACTIVATE ? 1 : CallNextHookEx(NULL, code, wp, lp);
}

static INT_PTR CALLBACK dialog_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    INT_PTR r = g_dialog_proc(hwnd, msg, wp, lp);
    if (msg == WM_INITDIALOG) {   /* its default button, else OK */
        LRESULT def = SendMessageA(hwnd, DM_GETDEFID, 0, 0);
        WORD id = HIWORD(def) == DC_HASDEFID ? LOWORD(def) : IDOK;
        log_line("test: dialog button %04x pressed", id);
        PostMessageA(hwnd, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(hwnd, id));
    }
    return r;
}

static INT_PTR (WINAPI *real_DialogBoxParamA)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);

static INT_PTR WINAPI my_DialogBoxParamA(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp)
{
    HHOOK hook = SetWindowsHookExA(WH_CBT, no_activation, NULL, GetCurrentThreadId());
    DLGPROC outer = g_dialog_proc;
    g_dialog_proc = proc;
    INT_PTR r = real_DialogBoxParamA(inst, name, parent, proc ? dialog_proc : NULL, lp);
    g_dialog_proc = outer;
    if (hook) UnhookWindowsHookEx(hook);
    log_line("test: dialog %s accepted (%ld)", HIWORD(name) ? name : "#", (long)r);
    return r;
}

/* ---- the sound ---- */

static HRESULT (WINAPI *real_Unlock)(IDirectSoundBuffer *, LPVOID, DWORD, LPVOID, DWORD);
static HRESULT (WINAPI *real_Unlock8)(IDirectSoundBuffer *, LPVOID, DWORD, LPVOID, DWORD);

static void silence(IDirectSoundBuffer *b, LPVOID p1, DWORD n1, LPVOID p2, DWORD n2)
{
    BYTE fmt[64];
    DWORD got = 0;
    int fill = SUCCEEDED(IDirectSoundBuffer_GetFormat(b, (WAVEFORMATEX *)fmt, sizeof fmt, &got)) &&
               ((WAVEFORMATEX *)fmt)->wBitsPerSample == 8 ? 0x80 : 0;
    if (p1) memset(p1, fill, n1);
    if (p2) memset(p2, fill, n2);
}

static HRESULT WINAPI my_Unlock(IDirectSoundBuffer *b, LPVOID p1, DWORD n1, LPVOID p2, DWORD n2)
{
    silence(b, p1, n1, p2, n2);
    return real_Unlock(b, p1, n1, p2, n2);
}

static HRESULT WINAPI my_Unlock8(IDirectSoundBuffer *b, LPVOID p1, DWORD n1, LPVOID p2, DWORD n2)
{
    silence(b, p1, n1, p2, n2);
    return real_Unlock8(b, p1, n1, p2, n2);
}

enum { BUFFER_UNLOCK = 19 };   /* IDirectSoundBuffer vtable slot */

/* A buffer of our own shows dsound.dll's buffer vtables; the patch holds for every buffer of the process. */
static void mute_directsound(HWND hwnd)
{
    HMODULE ds = LoadLibraryA("dsound.dll");
    HRESULT (WINAPI *create)(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN) =
        ds ? (void *)GetProcAddress(ds, "DirectSoundCreate") : NULL;
    IDirectSound *dev = NULL;
    IDirectSoundBuffer *buf = NULL;
    HRESULT hr = create ? create(NULL, &dev, NULL) : E_FAIL;
    if (SUCCEEDED(hr)) hr = IDirectSound_SetCooperativeLevel(dev, hwnd, DSSCL_NORMAL);
    if (SUCCEEDED(hr)) {
        WAVEFORMATEX f = { WAVE_FORMAT_PCM, 1, 22050, 44100, 2, 16, 0 };
        DSBUFFERDESC d = { sizeof d, 0, 4096, 0, &f };
        hr = IDirectSound_CreateSoundBuffer(dev, &d, &buf, NULL);
    }
    if (SUCCEEDED(hr)) {
        patch_slot(*(void ***)buf, BUFFER_UNLOCK, my_Unlock, (void **)&real_Unlock);
        IDirectSoundBuffer *b8 = NULL;
        if (SUCCEEDED(IDirectSoundBuffer_QueryInterface(buf, &IID_IDirectSoundBuffer8, (void **)&b8))) {
            if (*(void ***)b8 != *(void ***)buf)
                patch_slot(*(void ***)b8, BUFFER_UNLOCK, my_Unlock8, (void **)&real_Unlock8);
            IDirectSoundBuffer_Release(b8);
        }
        IDirectSoundBuffer_Release(buf);
    }
    if (dev) IDirectSound_Release(dev);
    log_line("test: DirectSound buffers silenced (%08lx)", hr);
}

static WORD g_wave_bits[16];   /* by handle, for 8-bit silence */
static HWAVEOUT g_wave_out[16];
static MMRESULT (WINAPI *real_waveOutOpen)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD);
static MMRESULT (WINAPI *real_waveOutWrite)(HWAVEOUT, LPWAVEHDR, UINT);

static MMRESULT WINAPI my_waveOutOpen(LPHWAVEOUT h, UINT dev, LPCWAVEFORMATEX fmt, DWORD_PTR cb, DWORD_PTR inst, DWORD flags)
{
    MMRESULT r = real_waveOutOpen(h, dev, fmt, cb, inst, flags);
    if (!r && h && fmt)
        for (int i = 0; i < ARRAYSIZE(g_wave_out); i++)
            if (!g_wave_out[i] || g_wave_out[i] == *h) {
                g_wave_out[i] = *h;
                g_wave_bits[i] = fmt->wBitsPerSample;
                break;
            }
    return r;
}

static MMRESULT WINAPI my_waveOutWrite(HWAVEOUT h, LPWAVEHDR hdr, UINT size)
{
    int fill = 0;
    for (int i = 0; i < ARRAYSIZE(g_wave_out); i++)
        if (g_wave_out[i] == h) fill = g_wave_bits[i] == 8 ? 0x80 : 0;
    if (hdr && hdr->lpData) memset(hdr->lpData, fill, hdr->dwBufferLength);
    return real_waveOutWrite(h, hdr, size);
}

static MMRESULT WINAPI my_waveOutSetVolume(HWAVEOUT h, DWORD v) { return MMSYSERR_NOERROR; }
static MMRESULT WINAPI my_mixerSetControlDetails(HMIXEROBJ m, LPMIXERCONTROLDETAILS d, DWORD f) { return MMSYSERR_NOERROR; }

/* ---- set-up ---- */

void background_init(void)
{
    char v[8];
    g_background = GetEnvironmentVariableA(ENV_NAME, v, sizeof v) && v[0] == '1';
    if (!g_background) return;
    HMODULE u = GetModuleHandleA("user32.dll"), w = LoadLibraryA("winmm.dll");
    real_ShowWindow = (void *)GetProcAddress(u, "ShowWindow");
    real_SetWindowPos = (void *)GetProcAddress(u, "SetWindowPos");
    real_DialogBoxParamA = (void *)GetProcAddress(u, "DialogBoxParamA");
    real_waveOutOpen = (void *)GetProcAddress(w, "waveOutOpen");
    real_waveOutWrite = (void *)GetProcAddress(w, "waveOutWrite");
    log_line("test: in the background (window never activated, no sound, no pointer or key of the PC)");
}

/* The hooks for one module (the exe first: game.c's own hooks of the same functions then call these). */
void background_hook(HMODULE mod)
{
    if (!g_background) return;
    static const struct { const char *dll, *fn; void *hook; } HOOKS[] = {
        { "USER32.dll", "ShowWindow", my_ShowWindow },
        { "USER32.dll", "SetWindowPos", my_SetWindowPos },
        { "USER32.dll", "SetForegroundWindow", my_SetForegroundWindow },
        { "USER32.dll", "SetActiveWindow", my_SetActiveWindow },
        { "USER32.dll", "BringWindowToTop", my_BringWindowToTop },
        { "USER32.dll", "SetCursorPos", my_SetCursorPos },
        { "USER32.dll", "GetCursorPos", my_GetCursorPos },
        { "USER32.dll", "GetAsyncKeyState", my_GetAsyncKeyState },
        { "USER32.dll", "DialogBoxParamA", my_DialogBoxParamA },
        { "WINMM.dll", "waveOutOpen", my_waveOutOpen },
        { "WINMM.dll", "waveOutWrite", my_waveOutWrite },
        { "WINMM.dll", "waveOutSetVolume", my_waveOutSetVolume },
        { "WINMM.dll", "mixerSetControlDetails", my_mixerSetControlDetails },
    };
    for (int i = 0; i < ARRAYSIZE(HOOKS); i++) hook_iat(mod, HOOKS[i].dll, HOOKS[i].fn, HOOKS[i].hook, NULL);
}
