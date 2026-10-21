/* The parts of unistd.h that eSpeak NG uses, for MSVC. */
#pragma once
#include <io.h>
#include <process.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static __inline int usleep(unsigned int microseconds)
{
    Sleep(microseconds / 1000);
    return 0;
}
