#ifndef OPPW4_INI_VALUES_H
#define OPPW4_INI_VALUES_H

#define DEFAULT_PERCENT 7.5f

#ifdef INI_VALUES_EXPORT
#define INI_API
#else
#define INI_API static
#endif

INI_API float parse_percent(const WCHAR *s)
{
    float v = 0.0f, scale = 0.1f;
    int digits = 0;
    while (*s == L' ' || *s == L'\t')
        s++;
    while (*s >= L'0' && *s <= L'9') {
        v = v * 10.0f + (float)(*s++ - L'0');
        digits++;
    }
    if (*s == L'.') {
        s++;
        while (*s >= L'0' && *s <= L'9') {
            v += scale * (float)(*s++ - L'0');
            scale *= 0.1f;
            digits++;
        }
    }
    while (*s == L' ' || *s == L'\t')
        s++;
    if (*s == L'%')
        s++;
    while (*s == L' ' || *s == L'\t')
        s++;
    if (!digits || *s || v <= 0.0f || v > 100.0f)
        return DEFAULT_PERCENT;
    return v;
}

static WCHAR lower(WCHAR c)
{
    return (c >= L'A' && c <= L'Z') ? (WCHAR)(c + 32) : c;
}

static int word_is(const WCHAR *s, const WCHAR *word)
{
    while (*word && lower(*s) == *word) {
        s++;
        word++;
    }
    return !*word && !*s;
}

INI_API int parse_switch(const WCHAR *raw, int fallback)
{
    WCHAR s[16];
    int n = 0;
    while (*raw == L' ' || *raw == L'\t')
        raw++;
    while (*raw && n < 15)
        s[n++] = *raw++;
    while (n && (s[n - 1] == L' ' || s[n - 1] == L'\t'))
        n--;
    s[n] = 0;
    if (word_is(s, L"on") || word_is(s, L"1"))
        return 1;
    if (word_is(s, L"off") || word_is(s, L"0"))
        return 0;
    return fallback;
}

#endif
