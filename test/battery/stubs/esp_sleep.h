#pragma once
#include <cstdlib>
enum { ESP_SLEEP_WAKEUP_ALL };
inline void esp_sleep_disable_wakeup_source(int) {}
[[noreturn]] inline void esp_deep_sleep_start() { exit(1); }
