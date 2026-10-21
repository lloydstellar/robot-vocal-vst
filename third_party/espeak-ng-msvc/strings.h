/* The parts of strings.h that eSpeak NG uses, for MSVC. */
#pragma once
#include <string.h>
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
