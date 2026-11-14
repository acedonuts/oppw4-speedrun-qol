#include <windows.h>
#include <stdint.h>

#define MAX_PAT 40
#define ICE_JUMP_OFFSET 0x7B

extern uint64_t fd_ret[9];
extern uint64_t fd_ice_jump;
extern uint16_t fd_mission_id;
extern void fd_stub_mission(void), fd_stub_treasure(void), fd_stub_pica(void), fd_stub_gate(void),
    fd_stub_cutscene(void), fd_stub_fade(void), fd_stub_door(void), fd_stub_wall(void), fd_stub_ice(void);

struct site {
    const char *name;
    const char *pattern;
    int offset;
    int len;
    void (*stub)(void);
    int ret;
    uint8_t *at;
};

static struct site sites[] = {
    {"fast dialogue a", "89 8E 90 02 00 00 48 8B 05 ?? ?? ?? ?? 48 8B 48 18 48 8B 41 60 8B 88 ?? ?? ?? ?? 89 8E 94 02 00 00",
     0x00, 6, 0, -1, 0},
    {"fast dialogue b", "89 8E 90 02 00 00 48 8B 05 ?? ?? ?? ?? 48 8B 48 18 48 8B 41 60 8B 88 ?? ?? ?? ?? 89 8E 94 02 00 00",
     0x1B, 6, 0, -1, 0},
    {"fast system dialogue", "F3 41 0F 11 8D 90 02 00 00", 0, 9, 0, -1, 0},
    {"system skip 1", "41 83 7E 10 04 75 17 41 B8 03 00 00 00 E8 ?? ?? ?? ?? 41 89 85 94 02 00 00", 0x12, 7, 0, -1, 0},
    {"system skip 2", "45 33 C0 E8 ?? ?? ?? ?? 41 89 85 94 02 00 00", 0x08, 7, 0, -1, 0},
    {"system skip 3", "41 B8 06 00 00 00 E8 ?? ?? ?? ?? 41 89 85 94 02 00 00", 0x0B, 7, 0, -1, 0},
    {"mission id", "0F B7 87 04 01 00 00", 0, 7, fd_stub_mission, 0, 0},
    {"mission id treasure log", "89 87 04 01 00 00 48 8B 87", 0, 6, fd_stub_treasure, 1, 0},
    {"pica fix", "F3 41 0F 11 0A 48 8B 56", 0, 5, fd_stub_pica, 2, 0},
    {"gate timer fix", "F3 0F 11 40 10 72 04", 0, 5, fd_stub_gate, 3, 0},
    {"cutscene skip", "F3 0F 11 4E 34 0F", 0, 5, fd_stub_cutscene, 4, 0},
    {"fade skip", "F3 41 0F 11 4D 68 8B", 0, 6, fd_stub_fade, 5, 0},
    {"door anim timer", "EB 7C F3 0F 10 87 E0 12 00 00", 0x02, 8, fd_stub_door, 6, 0},
    {"invisible door collision", "F3 0F 11 47 0C 48 8B 1B", 0, 5, fd_stub_wall, 7, 0},
    {"ice breaker 3-3", "48 8D B7 E4 12 00 00", 0, 7, fd_stub_ice, 8, 0},
};
#define NSITES ((int)(sizeof sites / sizeof sites[0]))

static const uint8_t ice_jump_bytes[] = {0xF3, 0x0F, 0x10, 0x8F, 0xD4, 0x12, 0x00, 0x00};

#ifndef FD_EMBED
static HMODULE self;
#endif
static WCHAR log_path[MAX_PATH];
#ifdef FD_EMBED
static const char *log_prefix = "";
#endif
static int installed;

#ifdef FD_TEST
uint8_t *fd_test_base;
int fd_test_result = -1;
#endif

#ifndef FD_EMBED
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
    put_text(out, n, "0x");
    do {
        tmp[k++] = digits[v & 15];
        v >>= 4;
    } while (v);
    while (k && *n < 400)
        out[(*n)++] = tmp[--k];
}

static void write_line(const char *buf, int n)
{
    HANDLE h = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD w;
    WriteFile(h, buf, (DWORD)n, &w, NULL);
    WriteFile(h, "\r\n", 2, &w, NULL);
    CloseHandle(h);
}

static void log_msg(const char *what, const char *name, uint64_t a, uint64_t b)
{
    char buf[420];
    int n = 0;
#ifdef FD_EMBED
    put_text(buf, &n, log_prefix);
#endif
    put_text(buf, &n, what);
    if (name) {
        put_text(buf, &n, " [");
        put_text(buf, &n, name);
        put_text(buf, &n, "]");
    }
    put_text(buf, &n, " ");
    put_hex(buf, &n, a);
    put_text(buf, &n, " ");
    put_hex(buf, &n, b);
    write_line(buf, n);
}

static uint8_t *base_ptr(void)
{
#ifdef FD_TEST
    return fd_test_base;
#else
    return (uint8_t *)GetModuleHandleW(NULL);
#endif
}

static int text_section(uint8_t *base, uint8_t **start, uint32_t *size)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (sec[i].Name[0] == '.' && sec[i].Name[1] == 't' && sec[i].Name[2] == 'e' && sec[i].Name[3] == 'x' &&
            sec[i].Name[4] == 't' && sec[i].Name[5] == 0) {
            *start = base + sec[i].VirtualAddress;
            *size = sec[i].Misc.VirtualSize;
            return 1;
        }
    }
    return 0;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

static int parse_pattern(const char *s, uint8_t *bytes, uint8_t *mask)
{
    int n = 0;
    while (*s && n < MAX_PAT) {
        if (*s == ' ') {
            s++;
            continue;
        }
        if (s[0] == '?') {
            bytes[n] = 0;
            mask[n++] = 0;
            s += (s[1] == '?') ? 2 : 1;
            continue;
        }
        bytes[n] = (uint8_t)(hexval(s[0]) << 4 | hexval(s[1]));
        mask[n++] = 1;
        s += 2;
    }
    return n;
}

static int scan(uint8_t *text, uint32_t size, const char *pattern, uint8_t **hit)
{
    uint8_t bytes[MAX_PAT], mask[MAX_PAT];
    int len = parse_pattern(pattern, bytes, mask), count = 0;
    for (uint32_t i = 0; i + (uint32_t)len <= size; i++) {
        int j = 0;
        while (j < len && (!mask[j] || text[i + j] == bytes[j]))
            j++;
        if (j == len) {
            if (!count)
                *hit = text + i;
            count++;
        }
    }
    return count;
}

static uint8_t *alloc_near(uintptr_t site, size_t size)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity, base = site & ~(gran - 1);
    for (uintptr_t d = gran; d < 0x70000000u; d += gran) {
        uintptr_t candidates[2] = {base + d, base > d ? base - d : 0};
        for (int i = 0; i < 2; i++) {
            if (!candidates[i])
                continue;
            void *p = VirtualAlloc((void *)candidates[i], size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p)
                return p;
        }
    }
    return NULL;
}

static int rel32(uint8_t *from_next, uint8_t *to, int32_t *out)
{
    int64_t rel = (int64_t)(uintptr_t)to - (int64_t)(uintptr_t)from_next;
    if (rel < INT32_MIN || rel > INT32_MAX)
        return 0;
    *out = (int32_t)rel;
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

static int install(void)
{
    uint8_t *base = base_ptr(), *text;
    uint32_t size;
    if (!base || !text_section(base, &text, &size)) {
        log_msg("not installed: no .text in the game module", 0, (uint64_t)base, 0);
        return 1;
    }
    for (int i = 0; i < NSITES; i++) {
        uint8_t *hit = 0;
        int count = scan(text, size, sites[i].pattern, &hit);
        if (count != 1) {
            log_msg("not installed: pattern match count is not 1 (count, 0)", sites[i].name, (uint64_t)count, 0);
            return 2;
        }
        sites[i].at = hit + sites[i].offset;
    }
    uint8_t *ice = sites[NSITES - 1].at + ICE_JUMP_OFFSET;
    for (int j = 0; j < (int)sizeof ice_jump_bytes; j++) {
        if (ice[j] != ice_jump_bytes[j]) {
            log_msg("not installed: ice jump target bytes differ (va, offset)", 0, (uint64_t)ice, (uint64_t)j);
            return 3;
        }
    }
    uint8_t *tramp = alloc_near((uintptr_t)base, 4096);
    if (!tramp) {
        log_msg("not installed: no trampoline memory near the module", 0, (uint64_t)base, 0);
        return 4;
    }
    uint8_t patches[NSITES][16];
    int t = 0;
    for (int i = 0; i < NSITES; i++) {
        uint8_t *p = patches[i];
        for (int k = 0; k < sites[i].len; k++)
            p[k] = 0x90;
        if (!sites[i].stub)
            continue;
        uint8_t *jmp = tramp + t;
        static const uint8_t abs_jmp[] = {0xFF, 0x25, 0, 0, 0, 0};
        for (int k = 0; k < 6; k++)
            jmp[k] = abs_jmp[k];
        uint64_t target = (uint64_t)(uintptr_t)sites[i].stub;
        for (int k = 0; k < 8; k++)
            jmp[6 + k] = (uint8_t)(target >> (8 * k));
        t += 16;
        int32_t r;
        if (!rel32(sites[i].at + 5, jmp, &r)) {
            VirtualFree(tramp, 0, MEM_RELEASE);
            log_msg("not installed: trampoline out of rel32 range (site, trampoline)", sites[i].name,
                    (uint64_t)sites[i].at, (uint64_t)jmp);
            return 5;
        }
        p[0] = 0xE9;
        for (int k = 0; k < 4; k++)
            p[1 + k] = (uint8_t)((uint32_t)r >> (8 * k));
        fd_ret[sites[i].ret] = (uint64_t)(uintptr_t)(sites[i].at + sites[i].len);
    }
    fd_ice_jump = (uint64_t)(uintptr_t)ice;
    fd_mission_id = 0;
    FlushInstructionCache(GetCurrentProcess(), tramp, 4096);
    for (int i = 0; i < NSITES; i++) {
        if (!write_code(sites[i].at, patches[i], sites[i].len)) {
            log_msg("VirtualProtect failed; sites before this one are patched (error, site)", sites[i].name,
                    GetLastError(), (uint64_t)sites[i].at);
            return 6;
        }
        log_msg("patched (rva, length)", sites[i].name, (uint64_t)(sites[i].at - base), (uint64_t)sites[i].len);
    }
    log_msg("installed (sites, trampoline)", 0, (uint64_t)NSITES, (uint64_t)tramp);
    return 0;
}

#ifdef FD_EMBED
int fd_install_embedded(const WCHAR *path)
{
    int i = 0;
    for (; path[i] && i < MAX_PATH - 1; i++)
        log_path[i] = path[i];
    log_path[i] = 0;
    log_prefix = "dialogue skip: ";
    if (installed)
        return 0;
    int result = install();
    if (result == 0)
        installed = 1;
#ifdef FD_TEST
    fd_test_result = result;
#endif
    return result;
}
#else
static void set_log_path(void)
{
    DWORD n = GetModuleFileNameW(self, log_path, MAX_PATH);
    while (n && log_path[n - 1] != L'\\' && log_path[n - 1] != L'/')
        n--;
    static const WCHAR name[] = L"fast_dialogue.log";
    for (int i = 0; i < (int)(sizeof name / sizeof name[0]) && n < MAX_PATH; i++)
        log_path[n++] = name[i];
    log_path[MAX_PATH - 1] = 0;
}

__declspec(dllexport) int oppw4_plugin_init(const void *api)
{
    (void)api;
    set_log_path();
    if (installed)
        return 0;
    int result = install();
    if (result == 0)
        installed = 1;
#ifdef FD_TEST
    fd_test_result = result;
#endif
    return 0;
}

#ifndef FD_TEST
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        self = instance;
    return TRUE;
}
#endif
#endif
