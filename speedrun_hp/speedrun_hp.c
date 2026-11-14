#include <windows.h>
#include <stdint.h>

#ifndef SRHP_EMBED
#include "../shared/ini_values.h"
#endif

#define IMAGE_BASE 0x140000000ULL
#define TICK_VA 0x1411bc120ULL
#define TICK_LEN 16
#define CTOR_VA 0x1411bcaf0ULL
#define CTOR_LEN 19
#define RATIO_LOAD_VA 0x1411bc190ULL
#define RATIO_DIV_VA 0x1411bc23bULL
#define PLAYER_BITS 3u
#define PLACEHOLDER_MAX 4000
#define PLACEHOLDER_WAIT 120
#define PENDING 256
#define LOG_CAP 400

struct site {
    uint64_t va;
    uint8_t len;
    uint8_t bytes[19];
};

static const struct site tick_site = {TICK_VA, TICK_LEN,
    {0x48,0x89,0x5c,0x24,0x18, 0x57, 0x48,0x83,0xec,0x50, 0x48,0x8b,0xd9, 0x48,0x8b,0xfa}};
static const struct site ctor_site = {CTOR_VA, CTOR_LEN,
    {0x45,0x33,0xd2, 0xc7,0x81,0xa8,0x00,0x00,0x00,0x00,0x00,0xff,0xff, 0x41,0xb9,0x05,0x00,0x00,0x00}};
static const struct site ratio_load = {RATIO_LOAD_VA, 8, {0xf3,0x0f,0x10,0x05,0x10,0x55,0x8b,0x00}};
static const struct site ratio_div = {RATIO_DIV_VA, 5, {0xf3,0x41,0x0f,0x5e,0xc0}};
static const uint8_t ratio_load_patch[8] = {0x0f,0x57,0xc0, 0x90,0x90,0x90,0x90,0x90};
static const uint8_t ratio_div_patch[5] = {0x0f,0x57,0xc0, 0x90,0x90};

#ifndef SRHP_EMBED
static HMODULE self;
static WCHAR ini_path[MAX_PATH];
#endif
static WCHAR log_path[MAX_PATH];
#ifdef SRHP_EMBED
static const char *log_prefix = "";
#endif
static volatile LONG log_lines;
static volatile LONG pending_lock;
static uint8_t *pending[PENDING];
static unsigned pending_next;
static float start_percent = 7.5f;
static int block_food = 1;
static int installed;

static int placeholder_ticks;

#ifndef SRHP_EMBED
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
#endif

#ifdef SRHP_TEST
uint8_t *srhp_test_base;
int srhp_test_result = -1;
#define MODULE_BASE srhp_test_base
#else
#define MODULE_BASE ((uint8_t *)GetModuleHandleW(NULL))
#endif

static uint8_t *at(uint64_t va)
{
    return MODULE_BASE + (va - IMAGE_BASE);
}

static void put_text(char *out, int *n, const char *s)
{
    while (*s && *n < 400)
        out[(*n)++] = *s++;
}

static void put_hex(char *out, int *n, uint64_t v)
{
    static const char digits[] = "0123456789abcdef";
    char tmp[16];
    int k = 0;
    out[(*n)++] = '0';
    out[(*n)++] = 'x';
    do {
        tmp[k++] = digits[v & 15];
        v >>= 4;
    } while (v);
    while (k)
        out[(*n)++] = tmp[--k];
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

static void put_field(char *out, int *n, const char *name, uint64_t v, int hex)
{
    out[(*n)++] = ' ';
    put_text(out, n, name);
    out[(*n)++] = '=';
    if (hex)
        put_hex(out, n, v);
    else
        put_dec(out, n, (uint32_t)v);
}

static void write_line(char *buf, int n)
{
    if (InterlockedIncrement(&log_lines) > LOG_CAP)
        return;
    buf[n++] = '\r';
    buf[n++] = '\n';
    HANDLE h = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD written;
#ifdef SRHP_EMBED
    if (log_prefix[0]) {
        DWORD len = 0;
        while (log_prefix[len])
            len++;
        WriteFile(h, log_prefix, len, &written, NULL);
    }
#endif
    WriteFile(h, buf, (DWORD)n, &written, NULL);
    CloseHandle(h);
}

static void log_msg(const char *text)
{
    char buf[420];
    int n = 0;
    put_text(buf, &n, text);
    write_line(buf, n);
}

static void log_hp(const char *text, uint8_t *unit, uint8_t *block, uint32_t max, float before, float after)
{
    char buf[420];
    int n = 0;
    put_text(buf, &n, text);
    put_field(buf, &n, "unit", (uint64_t)unit, 1);
    put_field(buf, &n, "block", (uint64_t)block, 1);
    put_field(buf, &n, "bits", unit ? *(volatile uint64_t *)(unit + 0x238) & 0xff : 0, 1);
    put_field(buf, &n, "max", max, 0);
    put_field(buf, &n, "before", (uint32_t)(before + 0.5f), 0);
    put_field(buf, &n, "after", (uint32_t)(after + 0.5f), 0);
    write_line(buf, n);
}

static void lock(void)
{
    while (InterlockedCompareExchange(&pending_lock, 1, 0) != 0)
        Sleep(0);
}

static void unlock(void)
{
    InterlockedExchange(&pending_lock, 0);
}

__attribute__((used)) void srhp_ctor_arm(uint8_t *block)
{
    lock();
    for (unsigned i = 0; i < PENDING; i++) {
        if (pending[i] == block) {
            unlock();
            return;
        }
    }
    pending[pending_next] = block;
    pending_next = (pending_next + 1) % PENDING;
    unlock();
}

static int take_pending(uint8_t *block, int remove)
{
    int found = 0;
    lock();
    for (unsigned i = 0; i < PENDING; i++) {
        if (pending[i] == block) {
            found = 1;
            if (remove)
                pending[i] = NULL;
            break;
        }
    }
    unlock();
    return found;
}

__attribute__((used)) void srhp_tick_pre(uint8_t *block, uint8_t *ctx)
{
    uint8_t *unit = ctx ? *(uint8_t *volatile *)(ctx + 8) : NULL;
    if (block && unit && (*(volatile uint64_t *)(unit + 0x238) & PLAYER_BITS) == PLAYER_BITS &&
        *(uint8_t *volatile *)(unit + 0x2c0) == block) {
        volatile int32_t *max_hp = (volatile int32_t *)(block + 0x24);
        volatile float *cur = (volatile float *)(block + 0x28);
        volatile float *copy = (volatile float *)(block + 0x2c);
        if (take_pending(block, 0)) {
            int32_t max = *max_hp;
            if (max == PLACEHOLDER_MAX && placeholder_ticks < PLACEHOLDER_WAIT) {
                if (placeholder_ticks++ == 0)
                    log_hp("waiting for max HP (still 4000)", unit, block, (uint32_t)max, *cur, *cur);
            } else if (max > 0) {
                take_pending(block, 1);
                placeholder_ticks = 0;
                float before = *cur;
                float target = (float)max * start_percent / 100.0f;
                if (target < 1.0f)
                    target = 1.0f;
                if (target < before) {
                    *cur = target;
                    *copy = target;
                }
                log_hp("battle start: set HP", unit, block, (uint32_t)max, before, *cur);
            }
        }
    }
}

static int bytes_match(const struct site *s)
{
    uint8_t *p = at(s->va);
    for (unsigned i = 0; i < s->len; i++) {
        if (p[i] != s->bytes[i]) {
            char buf[420];
            int n = 0;
            put_text(buf, &n, "not installed: unexpected bytes");
            put_field(buf, &n, "va", s->va, 1);
            put_field(buf, &n, "offset", i, 0);
            put_field(buf, &n, "found", p[i], 1);
            put_field(buf, &n, "expected", s->bytes[i], 1);
            write_line(buf, n);
            return 0;
        }
    }
    return 1;
}

static int write_code(uint8_t *dst, const uint8_t *src, int len)
{
    DWORD old;
    if (!VirtualProtect(dst, (SIZE_T)len, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    for (int i = 0; i < len; i++)
        dst[i] = src[i];
    VirtualProtect(dst, (SIZE_T)len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), dst, (SIZE_T)len);
    return 1;
}

static void put_abs_jmp(uint8_t *p, void *target)
{
    uint64_t t = (uint64_t)target;
    p[0] = 0xff;
    p[1] = 0x25;
    p[2] = p[3] = p[4] = p[5] = 0;
    for (int i = 0; i < 8; i++)
        p[6 + i] = (uint8_t)(t >> (8 * i));
}

static void emit(uint8_t *code, int *n, const uint8_t *bytes, int len)
{
    for (int i = 0; i < len; i++)
        code[(*n)++] = bytes[i];
}

static int emit_stub(uint8_t *code, const struct site *s, void *fn)
{
    static const uint8_t save[] = {
        0x9c, 0x50, 0x51, 0x52, 0x41,0x50, 0x41,0x51, 0x41,0x52, 0x41,0x53, 0x55,
        0x48,0x89,0xe5, 0x48,0x83,0xe4,0xf0, 0x48,0x81,0xec,0x80,0x00,0x00,0x00,
    };
    static const uint8_t restore[] = {
        0x48,0x89,0xec, 0x5d, 0x41,0x5b, 0x41,0x5a, 0x41,0x59, 0x41,0x58, 0x5a, 0x59, 0x58, 0x9d,
    };
    uint8_t *site = at(s->va);
    int n = 0;
    emit(code, &n, save, sizeof save);
    for (int i = 0; i < 6; i++) {
        uint8_t inst[6] = {0xf3, 0x0f, 0x7f, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + i * 0x10)};
        emit(code, &n, inst, 6);
    }
    uint64_t f = (uint64_t)fn;
    code[n++] = 0x48;
    code[n++] = 0xb8;
    for (int i = 0; i < 8; i++)
        code[n++] = (uint8_t)(f >> (8 * i));
    code[n++] = 0xff;
    code[n++] = 0xd0;
    for (int i = 0; i < 6; i++) {
        uint8_t inst[6] = {0xf3, 0x0f, 0x6f, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + i * 0x10)};
        emit(code, &n, inst, 6);
    }
    emit(code, &n, restore, sizeof restore);
    for (unsigned i = 0; i < s->len; i++)
        code[n++] = site[i];
    put_abs_jmp(code + n, site + s->len);
    return n + 14;
}

static int hook(const struct site *s, void *stub)
{
    uint8_t patch[19];
    put_abs_jmp(patch, stub);
    for (unsigned i = 14; i < s->len; i++)
        patch[i] = 0x90;
    return write_code(at(s->va), patch, s->len);
}

static int install(void)
{
    const struct site *all[4] = {&tick_site, &ctor_site, &ratio_load, &ratio_div};
    for (int i = 0; i < 4; i++)
        if (!bytes_match(all[i]))
            return 1;
    uint8_t *stubs = VirtualAlloc(NULL, 512, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stubs) {
        log_msg("not installed: VirtualAlloc failed");
        return 2;
    }
    emit_stub(stubs, &tick_site, (void *)srhp_tick_pre);
    emit_stub(stubs + 256, &ctor_site, (void *)srhp_ctor_arm);
    FlushInstructionCache(GetCurrentProcess(), stubs, 512);
    if (!hook(&ctor_site, stubs + 256) || !hook(&tick_site, stubs)) {
        log_msg("not installed: VirtualProtect failed at a hook site");
        return 3;
    }
    if (block_food) {
        if (!write_code(at(RATIO_LOAD_VA), ratio_load_patch, 8) || !write_code(at(RATIO_DIV_VA), ratio_div_patch, 5)) {
            log_msg("food patch failed: VirtualProtect");
            return 4;
        }
    }
    char buf[420];
    int n = 0;
    put_text(buf, &n, "installed");
    put_field(buf, &n, "starting_hp_percentage_x100", (uint32_t)(start_percent * 100.0f + 0.5f), 0);
    put_field(buf, &n, "stop_healing_from_food", (uint64_t)block_food, 0);
    write_line(buf, n);
    return 0;
}

#ifdef SRHP_EMBED
int srhp_install_embedded(const WCHAR *path, float percent, int food)
{
    int i = 0;
    for (; path[i] && i < MAX_PATH - 1; i++)
        log_path[i] = path[i];
    log_path[i] = 0;
    log_prefix = "speedrun hp: ";
    start_percent = (percent > 0.0f && percent <= 100.0f) ? percent : 7.5f;
    block_food = food != 0;
    if (installed)
        return 0;
    int result = install();
    if (result == 0)
        installed = 1;
#ifdef SRHP_TEST
    srhp_test_result = result;
#endif
    return result;
}
#else
static void set_paths(void)
{
    DWORD n = GetModuleFileNameW(self, log_path, MAX_PATH);
    while (n && log_path[n - 1] != L'\\' && log_path[n - 1] != L'/')
        n--;
    for (DWORD i = 0; i < n; i++)
        ini_path[i] = log_path[i];
    static const WCHAR log_name[] = L"speedrun_hp.log";
    static const WCHAR ini_name[] = L"speedrun_hp.ini";
    DWORD k = n;
    for (int i = 0; i < (int)(sizeof log_name / sizeof log_name[0]) && k < MAX_PATH; i++)
        log_path[k++] = log_name[i];
    k = n;
    for (int i = 0; i < (int)(sizeof ini_name / sizeof ini_name[0]) && k < MAX_PATH; i++)
        ini_path[k++] = ini_name[i];
    log_path[MAX_PATH - 1] = 0;
    ini_path[MAX_PATH - 1] = 0;
}

static void read_settings(void)
{
    WCHAR text[64];
    GetPrivateProfileStringW(L"speedrun_hp", L"starting_hp_percentage", L"", text, 64, ini_path);
    start_percent = parse_percent(text);
    GetPrivateProfileStringW(L"speedrun_hp", L"stop_healing_from_food", L"", text, 64, ini_path);
    block_food = parse_switch(text, 1);
}

__declspec(dllexport) int oppw4_plugin_init(const void *api)
{
    (void)api;
    if (installed)
        return 0;
    set_paths();
    read_settings();
    int result = install();
    if (result == 0)
        installed = 1;
#ifdef SRHP_TEST
    srhp_test_result = result;
#endif
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        self = instance;
    return TRUE;
}
#endif
