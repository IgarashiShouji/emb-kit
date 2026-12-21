/**
 * Windows XP (32 bit) build: the functions of Vista and later that libgit2 and mruby import.
 * Each one calls the function of the system when it is there (Vista and later) and does the
 * work with the functions of XP when it is not. The import pointers (__imp__NAME@N) are
 * defined here, so that the linker does not take them from the import libraries.
 * WideCharToMultiByte: XP refuses the flag WC_ERR_INVALID_CHARS; the call is made again without it.
 *
 * @file xp-compat.c
 */
#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static FARPROC sys_proc(const char * dll, const char * name)
{
    HMODULE mod = GetModuleHandleA(dll);
    if(mod == NULL)
    {
        mod = LoadLibraryA(dll);
    }
    return (mod != NULL) ? GetProcAddress(mod, name) : NULL;
}

/* ------------------------------------------------------------------ GetTickCount64 */
static ULONGLONG WINAPI xp_GetTickCount64(void)
{
    typedef ULONGLONG (WINAPI * fn_t)(void);
    static fn_t fn = NULL;
    static int  init = 0;
    static DWORD last = 0, high = 0;
    DWORD now;
    if(!init)
    {
        fn = (fn_t)sys_proc("kernel32.dll", "GetTickCount64");
        init = 1;
    }
    if(fn != NULL)
    {
        return fn();
    }
    now = GetTickCount();       /* wraps after 49.7 days: count the wraps */
    if(now < last)
    {
        high ++;
    }
    last = now;
    return ((ULONGLONG)high << 32) | now;
}
void * xp_imp_GetTickCount64 __asm__("__imp__GetTickCount64@0") = (void *)xp_GetTickCount64;

/* ------------------------------------------------------------------ Fls*: Tls* on XP (no destructor) */
static DWORD WINAPI xp_FlsAlloc(void * callback)
{
    typedef DWORD (WINAPI * fn_t)(void *);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "FlsAlloc");
    return (fn != NULL) ? fn(callback) : TlsAlloc();
}
static BOOL WINAPI xp_FlsFree(DWORD idx)
{
    typedef BOOL (WINAPI * fn_t)(DWORD);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "FlsFree");
    return (fn != NULL) ? fn(idx) : TlsFree(idx);
}
static PVOID WINAPI xp_FlsGetValue(DWORD idx)
{
    typedef PVOID (WINAPI * fn_t)(DWORD);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "FlsGetValue");
    return (fn != NULL) ? fn(idx) : TlsGetValue(idx);
}
static BOOL WINAPI xp_FlsSetValue(DWORD idx, PVOID val)
{
    typedef BOOL (WINAPI * fn_t)(DWORD, PVOID);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "FlsSetValue");
    return (fn != NULL) ? fn(idx, val) : TlsSetValue(idx, val);
}
void * xp_imp_FlsAlloc    __asm__("__imp__FlsAlloc@4")    = (void *)xp_FlsAlloc;
void * xp_imp_FlsFree     __asm__("__imp__FlsFree@4")     = (void *)xp_FlsFree;
void * xp_imp_FlsGetValue __asm__("__imp__FlsGetValue@4") = (void *)xp_FlsGetValue;
void * xp_imp_FlsSetValue __asm__("__imp__FlsSetValue@8") = (void *)xp_FlsSetValue;

/* ------------------------------------------------------------------ symbolic links: none on XP */
static BOOLEAN WINAPI xp_CreateSymbolicLinkW(LPCWSTR link, LPCWSTR target, DWORD flags)
{
    typedef BOOLEAN (WINAPI * fn_t)(LPCWSTR, LPCWSTR, DWORD);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "CreateSymbolicLinkW");
    if(fn != NULL)
    {
        return fn(link, target, flags);
    }
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
static DWORD WINAPI xp_GetFinalPathNameByHandleW(HANDLE file, LPWSTR path, DWORD size, DWORD flags)
{
    typedef DWORD (WINAPI * fn_t)(HANDLE, LPWSTR, DWORD, DWORD);
    fn_t fn = (fn_t)sys_proc("kernel32.dll", "GetFinalPathNameByHandleW");
    if(fn != NULL)
    {
        return fn(file, path, size, flags);
    }
    SetLastError(ERROR_NOT_SUPPORTED);  /* libgit2 calls it only for a symbolic link */
    return 0;
}
void * xp_imp_CreateSymbolicLinkW       __asm__("__imp__CreateSymbolicLinkW@12")       = (void *)xp_CreateSymbolicLinkW;
void * xp_imp_GetFinalPathNameByHandleW __asm__("__imp__GetFinalPathNameByHandleW@16") = (void *)xp_GetFinalPathNameByHandleW;

/* ------------------------------------------------------------------ WSAPoll (libgit2: network is off) */
int __stdcall WSAPoll(void * fds, unsigned long count, int timeout)
{
    typedef int (__stdcall * fn_t)(void *, unsigned long, int);
    fn_t fn = (fn_t)sys_proc("ws2_32.dll", "WSAPoll");
    if(fn != NULL)
    {
        return fn(fds, count, timeout);
    }
    WSASetLastError(WSAEOPNOTSUPP);
    return SOCKET_ERROR;
}

/* ------------------------------------------------------------------ msvcrt of XP: no qsort_s, _putenv_s */
typedef int (__cdecl * qsort_s_cmp)(void *, const void *, const void *);

static void xp_swap(char * a, char * b, size_t size)
{
    while(size --)
    {
        char t = *a;
        *a ++ = *b;
        *b ++ = t;
    }
}

/* heap sort: no recursion, no memory (the order of equal items is not kept, as in qsort_s) */
static void xp_sift(char * base, size_t root, size_t count, size_t size, qsort_s_cmp cmp, void * ctx)
{
    for(;;)
    {
        size_t child = root * 2 + 1;
        if(count <= child)
        {
            return;
        }
        if(((child + 1) < count) && (cmp(ctx, base + child * size, base + (child + 1) * size) < 0))
        {
            child ++;
        }
        if(cmp(ctx, base + root * size, base + child * size) >= 0)
        {
            return;
        }
        xp_swap(base + root * size, base + child * size, size);
        root = child;
    }
}

static void __cdecl xp_qsort_s(void * base, size_t count, size_t size, qsort_s_cmp cmp, void * ctx)
{
    char * b = (char *)base;
    size_t idx;
    if(count < 2)
    {
        return;
    }
    for(idx = count / 2; 0 < idx; idx --)
    {
        xp_sift(b, idx - 1, count, size, cmp, ctx);
    }
    for(idx = count - 1; 0 < idx; idx --)
    {
        xp_swap(b, b + idx * size, size);
        xp_sift(b, 0, idx, size, cmp, ctx);
    }
}
void * xp_imp_qsort_s __asm__("__imp__qsort_s") = (void *)xp_qsort_s;

static int __cdecl xp_putenv_s(const char * name, const char * value)
{
    size_t nlen, vlen;
    char * str;
    int    res;
    if((name == NULL) || (value == NULL))
    {
        return EINVAL;
    }
    nlen = strlen(name);
    vlen = strlen(value);
    str  = (char *)malloc(nlen + vlen + 2);    /* _putenv keeps the string: not freed */
    if(str == NULL)
    {
        return ENOMEM;
    }
    memcpy(str, name, nlen);
    str[nlen] = '=';
    memcpy(str + nlen + 1, value, vlen + 1);
    res = _putenv(str);
    return (res == 0) ? 0 : EINVAL;
}
void * xp_imp_putenv_s __asm__("__imp___putenv_s") = (void *)xp_putenv_s;

/* ------------------------------------------------------------------ WideCharToMultiByte: XP has no WC_ERR_INVALID_CHARS */
static int WINAPI xp_WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR src, int len, LPSTR dst, int size, LPCSTR def, LPBOOL used)
{
    typedef int (WINAPI * fn_t)(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL);
    static fn_t fn = NULL;
    int res;
    if(fn == NULL)
    {
        fn = (fn_t)sys_proc("kernel32.dll", "WideCharToMultiByte");
    }
    res = fn(cp, flags, src, len, dst, size, def, used);
    if((res == 0) && (flags & 0x80) && (GetLastError() == ERROR_INVALID_FLAGS))
    {
        res = fn(cp, flags & ~0x80UL, src, len, dst, size, def, used);     /* XP: without the check */
    }
    return res;
}
void * xp_imp_WideCharToMultiByte __asm__("__imp__WideCharToMultiByte@32") = (void *)xp_WideCharToMultiByte;
