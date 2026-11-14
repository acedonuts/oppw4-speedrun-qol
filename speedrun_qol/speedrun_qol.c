#include <windows.h>
#include <stdint.h>

#ifdef QOL_TEST
#define INI_VALUES_EXPORT
#endif
#include "../shared/ini_values.h"

int fd_install_embedded(const WCHAR *log_path);
int srhp_install_embedded(const WCHAR *log_path, float start_percent, int block_food);

#ifndef QOL_TEST
static HMODULE self;
#endif
static WCHAR log_path[MAX_PATH];
static WCHAR ini_path[MAX_PATH];
static int initialized;

#ifdef QOL_TEST
const WCHAR *qol_test_dir;
#endif

void *memcpy(void *dst, const void *src, size_t n)
{
    volatile uint8_t *d = dst;
    const volatile uint8_t *s = src;
    for (size_t i = 0; i < n; i++)
        d[i] = s[i];
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    volatile uint8_t *d = dst;
    for (size_t i = 0; i < n; i++)
        d[i] = (uint8_t)c;
    return dst;
}

static void put_text(char *out, int *n, const char *s)
{
    while (*s && *n < 400)
        out[(*n)++] = *s++;
}

static void put_dec(char *out, int *n, uint32_t v)
{
    char tmp[12];
    int k = 0;
    do {
        tmp[k++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (k)
        out[(*n)++] = tmp[--k];
}

static void write_line(char *buf, int n)
{
    buf[n++] = '\r';
    buf[n++] = '\n';
    HANDLE h = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD written;
    WriteFile(h, buf, (DWORD)n, &written, NULL);
    CloseHandle(h);
}

static int read_switch(const WCHAR *key)
{
    WCHAR text[32];
    GetPrivateProfileStringW(L"speedrun_qol", key, L"", text, 32, ini_path);
    return parse_switch(text, 1);
}

static void set_paths(void)
{
    DWORD n = 0;
#ifdef QOL_TEST
    while (qol_test_dir[n] && n < MAX_PATH - 40) {
        log_path[n] = qol_test_dir[n];
        n++;
    }
#else
    n = GetModuleFileNameW(self, log_path, MAX_PATH);
    while (n && log_path[n - 1] != L'\\' && log_path[n - 1] != L'/')
        n--;
#endif
    for (DWORD i = 0; i < n; i++)
        ini_path[i] = log_path[i];
    static const WCHAR log_name[] = L"speedrun_qol.log";
    static const WCHAR ini_name[] = L"speedrun_qol.ini";
    DWORD k = n;
    for (int i = 0; i < (int)(sizeof log_name / sizeof log_name[0]) && k < MAX_PATH; i++)
        log_path[k++] = log_name[i];
    k = n;
    for (int i = 0; i < (int)(sizeof ini_name / sizeof ini_name[0]) && k < MAX_PATH; i++)
        ini_path[k++] = ini_name[i];
    log_path[MAX_PATH - 1] = 0;
    ini_path[MAX_PATH - 1] = 0;
}

__declspec(dllexport) int oppw4_plugin_init(const void *api)
{
    (void)api;
    if (initialized)
        return 0;
    initialized = 1;
    set_paths();
    int dialogue = read_switch(L"dialogue_skip");
    int hp = read_switch(L"speedrun_hp");
    WCHAR text[64];
    GetPrivateProfileStringW(L"speedrun_qol", L"starting_hp_percentage", L"", text, 64, ini_path);
    float percent = parse_percent(text);
    int food = read_switch(L"stop_healing_from_food");

    char buf[420];
    int n = 0;
    put_text(buf, &n, "settings dialogue_skip=");
    put_text(buf, &n, dialogue ? "on" : "off");
    put_text(buf, &n, " speedrun_hp=");
    put_text(buf, &n, hp ? "on" : "off");
    uint32_t hundredths = (uint32_t)(percent * 100.0f + 0.5f);
    put_text(buf, &n, " starting_hp_percentage=");
    put_dec(buf, &n, hundredths / 100);
    put_text(buf, &n, ".");
    put_dec(buf, &n, hundredths / 10 % 10);
    put_dec(buf, &n, hundredths % 10);
    put_text(buf, &n, " stop_healing_from_food=");
    put_text(buf, &n, food ? "on" : "off");
    write_line(buf, n);

    if (dialogue)
        fd_install_embedded(log_path);
    if (hp)
        srhp_install_embedded(log_path, percent, food);
    return 0;
}

#ifndef QOL_TEST
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        self = instance;
    return TRUE;
}
#endif
