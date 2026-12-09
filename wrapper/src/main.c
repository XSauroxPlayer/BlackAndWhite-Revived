/* Black & White Revived: the port's ddraw.dll.

   runblack.exe imports ddraw.dll, so this DLL is loaded from the game folder before the game's code runs. It
   - keeps the game's registry keys in registry.ini (registry.c), hooked in every module of the game folder;
   - patches runblack.exe in memory for the window and the screen size (game.c);
   - is the game's DirectDraw 7 / Direct3D 7, drawn with Direct3D 9 (dd7_*.c, gpu9.c), or with [display]
     renderer=system hands the calls to the system ddraw.dll.
   Nothing is changed on disk but registry.ini, BlackAndWhiteRevived.ini and the log. */
#include "port.h"
#include "log.h"
#include <ddraw.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>

char g_game[MAX_PATH];
char g_ini[MAX_PATH];

int ini_int(const char *section, const char *key, int def)
{
    return GetPrivateProfileIntA(section, key, def, g_ini);
}

BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return FALSE;
    BOOL done = FALSE;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll)) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (lstrcmpA((char *)ibn->Name, fn)) continue;
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig && !done) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            done = TRUE;
        }
    }
    return done;
}

/* ---- modules of the game folder ---- */

static HMODULE g_hooked[64];
static int g_nhooked;
static CRITICAL_SECTION g_mod_lock;

static BOOL in_game_folder(HMODULE mod)
{
    char path[MAX_PATH];
    if (!GetModuleFileNameA(mod, path, MAX_PATH)) return FALSE;
    int n = lstrlenA(g_game);
    return !_strnicmp(path, g_game, n) && path[n] == '\\';
}

static HMODULE (WINAPI *real_LoadLibraryA)(LPCSTR);
static HMODULE (WINAPI *real_LoadLibraryExA)(LPCSTR, HANDLE, DWORD);

static void hook_new_modules(void);

static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    HMODULE m = real_LoadLibraryA(name);
    if (m) hook_new_modules();
    return m;
}

static HMODULE WINAPI my_LoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags)
{
    HMODULE m = real_LoadLibraryExA(name, file, flags);
    if (m && !(flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) hook_new_modules();
    return m;
}

void hook_game_module(HMODULE mod)
{
    registry_hook(mod);
    background_hook(mod);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryA", my_LoadLibraryA, NULL);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryExA", my_LoadLibraryExA, NULL);
}

/* Every module of the game folder not hooked yet (ours aside). */
static void hook_new_modules(void)
{
    HMODULE mods[256], self = NULL;
    DWORD need;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)hook_new_modules, &self);
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    EnterCriticalSection(&g_mod_lock);
    for (DWORD i = 0; i < need / sizeof *mods && i < ARRAYSIZE(mods); i++) {
        BOOL seen = mods[i] == self;
        for (int j = 0; j < g_nhooked && !seen; j++) seen = g_hooked[j] == mods[i];
        if (seen || !in_game_folder(mods[i]) || g_nhooked == ARRAYSIZE(g_hooked)) continue;
        g_hooked[g_nhooked++] = mods[i];
        char path[MAX_PATH];
        GetModuleFileNameA(mods[i], path, MAX_PATH);
        hook_game_module(mods[i]);
        log_line("hooked %s", path + lstrlenA(g_game) + 1);
    }
    LeaveCriticalSection(&g_mod_lock);
}

/* ---- the system ddraw.dll ([display] renderer=system, and what our renderer does not do) ---- */

static HMODULE g_sys;

/* Windows' Direct3D 7 (d3dim700.dll, loaded by the system ddraw.dll) imports these from "ddraw.dll", and Windows
   binds them to the ddraw.dll already loaded: this one. They jump to the system ddraw.dll's own. */
#define SYS_FORWARDS(X) X(AcquireDDThreadLock) X(ReleaseDDThreadLock) X(DDInternalLock) X(DDInternalUnlock) \
                        X(D3DParseUnknownCommand) X(CompleteCreateSysmemSurface)
#define DECLARE_FORWARD(name) static FARPROC sys_##name; \
    __declspec(naked) void fwd_##name(void) { __asm { jmp dword ptr [sys_##name] } }
SYS_FORWARDS(DECLARE_FORWARD)
#define RESOLVE_FORWARD(name) sys_##name = GetProcAddress(g_sys, #name);

static FARPROC sys_proc(const char *name)
{
    if (!g_sys) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, MAX_PATH);
        lstrcatA(path, "\\ddraw.dll");
        g_sys = LoadLibraryA(path);
        if (!g_sys) log_line("cannot load %s", path);
        else { SYS_FORWARDS(RESOLVE_FORWARD) }
    }
    return g_sys ? GetProcAddress(g_sys, name) : NULL;
}

static BOOL own_renderer(void)
{
    char v[16];
    GetPrivateProfileStringA("display", "renderer", "d3d9", v, sizeof v, g_ini);
    return lstrcmpiA(v, "system") != 0;
}

/* ---- exports ---- */

HRESULT WINAPI DirectDrawCreateEx(GUID *guid, void **out, const GUID *iid, IUnknown *outer)
{
    if (own_renderer()) return dd7_DirectDrawCreateEx(guid, out, iid, outer);
    HRESULT (WINAPI *f)(GUID *, void **, const GUID *, IUnknown *) = (void *)sys_proc("DirectDrawCreateEx");
    HRESULT hr = f ? f(guid, out, iid, outer) : E_FAIL;
    log_line("DirectDrawCreateEx (system) = %08lx", hr);
    return hr;
}

/* The game creates DirectDraw only with DirectDrawCreateEx; this one is for other programs that might load us. */
HRESULT WINAPI DirectDrawCreate(GUID *guid, LPDIRECTDRAW *out, IUnknown *outer)
{
    HRESULT (WINAPI *f)(GUID *, LPDIRECTDRAW *, IUnknown *) = (void *)sys_proc("DirectDrawCreate");
    HRESULT hr = f ? f(guid, out, outer) : E_FAIL;
    log_line("DirectDrawCreate (system) = %08lx", hr);
    return hr;
}

HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA cb, void *ctx)
{
    if (own_renderer()) {
        cb(NULL, "Primary Display Driver", "display", ctx);
        return DD_OK;
    }
    HRESULT (WINAPI *f)(LPDDENUMCALLBACKA, void *) = (void *)sys_proc("DirectDrawEnumerateA");
    return f ? f(cb, ctx) : E_FAIL;
}

HRESULT WINAPI DirectDrawEnumerateExA(LPDDENUMCALLBACKEXA cb, void *ctx, DWORD flags)
{
    if (own_renderer()) {
        cb(NULL, "Primary Display Driver", "display", ctx, NULL);
        return DD_OK;
    }
    HRESULT (WINAPI *f)(LPDDENUMCALLBACKEXA, void *, DWORD) = (void *)sys_proc("DirectDrawEnumerateExA");
    return f ? f(cb, ctx, flags) : E_FAIL;
}

/* ---- start-up ---- */

static void init(void)
{
    GetModuleFileNameA(NULL, g_game, MAX_PATH);
    *strrchr(g_game, '\\') = 0;
    wsprintfA(g_ini, "%s\\BlackAndWhiteRevived.ini", g_game);

    g_log_level = ini_int("port", "log", 1);
    char env[16];
    if (GetEnvironmentVariableA("BWR_LOG_LEVEL", env, sizeof env)) g_log_level = atoi(env);
    if (g_log_level > 0) {
        char path[MAX_PATH];
        wsprintfA(path, "%s\\BlackAndWhiteRevived.log", g_game);
        log_open(path);
    }
    HMODULE exe = GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    log_line("Black & White Revived: game %s, exe time stamp %08lx", g_game, nt->FileHeader.TimeDateStamp);

    InitializeCriticalSection(&g_mod_lock);
    HMODULE k32 = GetModuleHandleA("kernel32.dll");
    real_LoadLibraryA = (void *)GetProcAddress(k32, "LoadLibraryA");
    real_LoadLibraryExA = (void *)GetProcAddress(k32, "LoadLibraryExA");
    registry_init();
    background_init();
    game_init(exe);
    hook_new_modules();
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        init();
    } else if (reason == DLL_PROCESS_DETACH) {
        log_line("exit");
        log_close();
    }
    return TRUE;
}
