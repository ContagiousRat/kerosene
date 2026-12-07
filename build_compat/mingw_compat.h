#pragma once
// MinGW/GCC compatibility shims for the MSVC-targeted kerosene sources.
// Only used by the local MinGW build (build.ninja), never by the MSVC project.
#ifdef __MINGW32__

#ifndef NOMINMAX
#define NOMINMAX
#endif

// Intentionally not defining WIN32_LEAN_AND_MEAN: the sources use shellapi.h
// and mmsystem.h symbols that the non-lean windows.h provides.
#include <windows.h>
#include <wincodec.h>
#include <string.h>

// MinGW-w64's wincodec.h omits this Windows SDK typedef.
#ifndef WIC_INPROC_POINTER_DEFINED
typedef BYTE* WICInProcPointer;
#define WIC_INPROC_POINTER_DEFINED
#endif

#endif // __MINGW32__
