/* Configuration of libespeak-ng for Robot Vocal: synchronous synthesis to memory, with the Klatt voices. */
/* mkstemp is POSIX; on Windows the sound icons are not read from temporary files */
#if defined(_WIN32)
#define HAVE_MKSTEMP 0
#else
#define HAVE_MKSTEMP 1
#endif
#define USE_ASYNC 0
#define USE_KLATT 1
#define USE_LIBPCAUDIO 0
#define USE_LIBSONIC 0
#define USE_MBROLA 0
#define USE_SPEECHPLAYER 0
#define PACKAGE_VERSION "1.52.0"
