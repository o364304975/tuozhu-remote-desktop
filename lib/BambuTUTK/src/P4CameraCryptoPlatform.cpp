#if defined(BOARD_IS_WS_P4_7B) && defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
#include <esp_random.h>
#include <esp_timer.h>
#include <mbedtls/entropy.h>
#include <mbedtls/platform_time.h>

extern "C" int mbedtls_hardware_poll(void*, unsigned char* output, size_t length, size_t* used) {
  esp_fill_random(output, length);
  *used = length;
  return 0;
}

extern "C" mbedtls_ms_time_t mbedtls_ms_time() {
  return esp_timer_get_time() / 1000;
}
#endif
