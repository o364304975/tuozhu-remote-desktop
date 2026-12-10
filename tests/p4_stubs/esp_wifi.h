#pragma once

using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_NO_MEM = 0x101, ESP_ERR_INVALID_ARG = 0x102, ESP_ERR_TIMEOUT = 0x107;
constexpr esp_err_t ESP_ERR_WIFI_NOT_INIT = 0x3001, ESP_ERR_WIFI_CONN = 0x3007;
constexpr esp_err_t ESP_ERR_WIFI_TIMEOUT = 0x300c, ESP_ERR_WIFI_NOT_CONNECT = 0x300f;

enum wifi_mode_t { WIFI_MODE_NULL, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA, WIFI_MODE_NAN, WIFI_MODE_MAX };
