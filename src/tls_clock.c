#include "tls_build.h"
#include <mbedtls/platform_time.h>

#if defined(__WIIU__)
#include <coreinit/time.h>

#ifndef MBEDTLS_PLATFORM_MS_TIME_ALT
#error "Wii U TLS clock configuration missing"
#endif

mbedtls_ms_time_t mbedtls_ms_time(void) {
    return (mbedtls_ms_time_t) OSTicksToMilliseconds(OSGetSystemTime());
}
#endif
