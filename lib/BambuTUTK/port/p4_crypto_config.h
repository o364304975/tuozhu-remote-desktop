#pragma once
#include <stddef.h>
#undef MBEDTLS_TIMING_C
#undef MBEDTLS_FS_IO
#undef MBEDTLS_PSA_ITS_FILE_C
#undef MBEDTLS_PSA_CRYPTO_STORAGE_C

#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#define MBEDTLS_PLATFORM_MS_TIME_ALT
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_PLATFORM_CALLOC_MACRO p4CameraCryptoCalloc
#define MBEDTLS_PLATFORM_FREE_MACRO p4CameraCryptoFree

#ifdef __cplusplus
extern "C" {
#endif
void* p4CameraCryptoCalloc(size_t count, size_t size);
void p4CameraCryptoFree(void* pointer);
#ifdef __cplusplus
}
#endif
