#include <windows.h>
#include <stdint.h>

extern uint8_t *fd_test_base, *srhp_test_base;
extern int fd_test_result, srhp_test_result;
extern const WCHAR *qol_test_dir;
int oppw4_plugin_init(const void *api);
float parse_percent(const WCHAR *s);
int parse_switch(const WCHAR *raw, int fallback);
void srhp_ctor_arm(uint8_t *block);
void srhp_tick_pre(uint8_t *block, uint8_t *ctx);

static int failures;

static void out(const char *s)
{
    DWORD w, n = 0;
    while (s[n])
        n++;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, n, &w, NULL);
}

static void check(int ok, const char *what)
{
    out(ok ? "PASS " : "FAIL ");
    out(what);
    out("\r\n");
    if (!ok)
        failures++;
}

static const WCHAR *game_exe(void)
{
    static WCHAR path[MAX_PATH];
    if (!GetEnvironmentVariableW(L"OPPW4_EXE", path, MAX_PATH)) {
        DWORD w;
        static const char msg[] = "Set OPPW4_EXE to the game's OPPW4.exe as a Windows path, such as Z:\\games\\OPPW4\\OPPW4.exe\r\n";
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), msg, sizeof msg - 1, &w, NULL);
        ExitProcess(2);
    }
    return path;
}

static uint8_t *map_image(const WCHAR *path)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    DWORD hi = 0, lo = GetFileSize(h, &hi);
    uint8_t *file = VirtualAlloc(NULL, lo, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD got = 0;
    ReadFile(h, file, lo, &got, NULL);
    CloseHandle(h);
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(file + ((IMAGE_DOS_HEADER *)file)->e_lfanew);
    uint8_t *img = VirtualAlloc(NULL, nt->OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    for (DWORD i = 0; i < nt->OptionalHeader.SizeOfHeaders; i++)
        img[i] = file[i];
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (int s = 0; s < nt->FileHeader.NumberOfSections; s++)
        for (DWORD i = 0; i < sec[s].SizeOfRawData && i < sec[s].Misc.VirtualSize; i++)
            img[sec[s].VirtualAddress + i] = file[sec[s].PointerToRawData + i];
    return img;
}

void start(void)
{
    WCHAR dir[MAX_PATH], cs[8] = {0};
    GetEnvironmentVariableW(L"QOL_DIR", dir, MAX_PATH);
    GetEnvironmentVariableW(L"QOL_CASE", cs, 8);
    qol_test_dir = dir;
    uint8_t *img = map_image(game_exe());
    check(img != NULL, "map OPPW4.exe");
    if (!img)
        ExitProcess(1);
    fd_test_base = srhp_test_base = img;
    oppw4_plugin_init(NULL);
    int want_fd = cs[0] != L'd', want_hp = cs[0] != L'h', want_food = cs[0] != L'f' && want_hp;
    int fd_on = img[0x14265d6] == 0x90 && img[0x1424a85] == 0x90 && img[0x1338d8f] == 0xE9;
    int hp_on = img[0x11bc120] == 0xFF && img[0x11bcaf0] == 0xFF;
    int food_on = img[0x11bc190] == 0x0F && img[0x11bc23b] == 0x0F;
    check(fd_on == want_fd, want_fd ? "dialogue skip patched" : "dialogue skip left alone");
    check(!want_fd || fd_test_result == 0, "dialogue skip install result");
    check(hp_on == want_hp, want_hp ? "speedrun hp hooked" : "speedrun hp left alone");
    check(!want_hp || srhp_test_result == 0, "speedrun hp install result");
    check(food_on == want_food, want_food ? "food blocked" : "food left alone");
    static const struct { const WCHAR *in; float want; const char *name; } cases[] = {
        {L"7.5", 7.5f, "parse 7.5"}, {L"7.5%", 7.5f, "parse 7.5%"}, {L" 33 % ", 33.0f, "parse ' 33 % '"},
        {L"100", 100.0f, "parse 100"}, {L"0.25", 0.25f, "parse 0.25"}, {L"12.", 12.0f, "parse 12."},
        {L".5", 0.5f, "parse .5"}, {L"0", 7.5f, "parse 0 -> default"}, {L"150", 7.5f, "parse 150 -> default"},
        {L"abc", 7.5f, "parse abc -> default"}, {L"", 7.5f, "parse empty -> default"},
        {L"-5", 7.5f, "parse -5 -> default"}, {L"7.5%%", 7.5f, "parse 7.5%% -> default"},
        {L"1,5", 7.5f, "parse 1,5 -> default"},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        float got = parse_percent(cases[i].in), d = got - cases[i].want;
        check(d < 0.0001f && d > -0.0001f, cases[i].name);
    }
    static const struct { const WCHAR *in; int want; const char *name; } sw[] = {
        {L"on", 1, "switch on"}, {L"off", 0, "switch off"}, {L"OFF", 0, "switch OFF"}, {L" On ", 1, "switch ' On '"},
        {L"1", 1, "switch 1"}, {L"0", 0, "switch 0"}, {L"", 1, "switch empty -> default on"},
        {L"maybe", 1, "switch maybe -> default on"}, {L"offf", 1, "switch offf -> default on"},
    };
    for (unsigned i = 0; i < sizeof sw / sizeof sw[0]; i++)
        check(parse_switch(sw[i].in, 1) == sw[i].want, sw[i].name);
    if (want_hp) {
        static uint8_t block[0x40], unit[0x300], ctx[0x10];
        *(uint64_t *)(unit + 0x238) = 3;
        *(uint8_t **)(unit + 0x2c0) = block;
        *(uint8_t **)(ctx + 8) = unit;
        *(int32_t *)(block + 0x24) = 10080;
        *(float *)(block + 0x28) = 10080.0f;
        *(float *)(block + 0x2c) = 10080.0f;
        srhp_ctor_arm(block);
        srhp_tick_pre(block, ctx);
        float cur = *(float *)(block + 0x28), d = cur - 3326.4f;
        check(d < 0.05f && d > -0.05f, "33% of 10080 max HP sets HP to 3326.4");
    }
    out(failures ? "FAILED\r\n" : "ALL PASS\r\n");
    ExitProcess((UINT)failures);
}
