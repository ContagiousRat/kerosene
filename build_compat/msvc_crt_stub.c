// MinGW-only shims for the MSVC-built FreeType static library.
// The MSVC objects reference the compiler's /GS security helpers and its
// stack-probe helper, which do not exist in libstdc++/mingw-w64.
#ifdef __MINGW32__

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

// Avoid <stdio.h> here: in C++ mode mingw-w64 declares sprintf with C++
// linkage, which would clash with the raw C symbol the MSVC objects need.
int vsnprintf(char* buffer, size_t count, const char* format, va_list args);

// The MSVC FreeType objects call the raw ucrt `sprintf` symbol. MinGW maps
// `sprintf` to `__mingw_sprintf`, so provide the plain symbol here.
int sprintf(char* buffer, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int const result = vsnprintf(buffer, (size_t)-1, format, args);
    va_end(args);
    return result;
}

// Matches the default MSVC x64 cookie so the checks are self-consistent.
uintptr_t __security_cookie = 0x00002B992DDFA232ULL;

void __security_check_cookie(uintptr_t /*cookie*/) {}

void __GSHandlerCheck(void) {}

void __report_rangecheckfailure(void) { abort(); }

#ifdef __cplusplus
}
#endif

#endif // __MINGW32__
