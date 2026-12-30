#include <windows.h>

#include <cstdio>

#ifndef ONZ_VERSION
#define ONZ_VERSION "0.0.0"
#endif

int wmain(int argc, wchar_t** argv) {
    (void)argc;
    (void)argv;
    std::printf("onz-core %s (x64 · C++%ld · MSVC _MSC_VER=%d)\n", ONZ_VERSION, __cplusplus, _MSC_VER);
    std::printf("S0.1 ok: toolchain Win32 compilando e linkando com CRT estatico.\n");
    return 0;
}
