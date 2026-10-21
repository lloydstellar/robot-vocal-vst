/* macOS has no <endian.h>: the byte order macros eSpeak NG reads its data with, from the system's own. */
#pragma once
#include <libkern/OSByteOrder.h>
#define le16toh(x) OSSwapLittleToHostInt16 (x)
#define le32toh(x) OSSwapLittleToHostInt32 (x)
#define htole16(x) OSSwapHostToLittleInt16 (x)
#define htole32(x) OSSwapHostToLittleInt32 (x)
