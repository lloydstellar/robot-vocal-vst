/* POSIX names eSpeak NG uses without a header of their own; forced into every eSpeak NG file on MSVC. */
#pragma once
#include <string.h>
#include <sys/stat.h>

#ifndef S_ISDIR
#define S_ISDIR(mode) (((mode) & _S_IFMT) == _S_IFDIR)
#endif

#define strerror_r(errnum, buffer, length) strerror_s(buffer, length, errnum)
