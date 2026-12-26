#pragma once
#define ESP_INTR_FLAG_LEVEL1 2
#define ESP_INTR_FLAG_LEVEL2 4
#define ESP_INTR_FLAG_LEVEL3 8
#define ESP_INTR_FLAG_IRAM 1024
#define ESP_OK 0
#define ESP_FAIL -1
typedef int esp_err_t; typedef void* intr_handle_t;
esp_err_t esp_intr_alloc(int, int, void (*)(void*), void*, intr_handle_t*);
