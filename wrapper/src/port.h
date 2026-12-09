#pragma once
#include <windows.h>

/* Folders, without a trailing backslash. */
extern char g_game[MAX_PATH];       /* the game folder (where runblack.exe is) */
extern char g_ini[MAX_PATH];        /* <game>\BlackAndWhiteRevived.ini: the port's settings */

/* Replaces mod's import of dll!fn; FALSE if mod does not import it. */
BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig);
int ini_int(const char *section, const char *key, int def);
void hook_game_module(HMODULE mod);   /* main.c: the hooks every module of the game folder gets */

void registry_init(void);           /* registry.c: HKLM/HKCU\Software\Lionhead Studios Ltd in registry.ini */
void registry_hook(HMODULE mod);
void registry_put(const char *key, const char *name, DWORD type, const void *data, DWORD size, BOOL only_new);

void game_init(HMODULE exe);        /* game.c: settings, window, patches of runblack.exe */
HWND game_window(void);

/* background.c: tests in the background (BWR_TEST_BACKGROUND=1) */
extern BOOL g_background;
void background_init(void);
void background_hook(HMODULE mod);
void background_new_window(DWORD *ex);
void background_window(HWND hwnd);

HRESULT WINAPI dd7_DirectDrawCreateEx(GUID *guid, void **out, const GUID *iid, void *outer);   /* dd7_ddraw.c */
