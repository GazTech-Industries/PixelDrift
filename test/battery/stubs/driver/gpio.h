#pragma once
// battery.cpp's pin holding isn't tested here: these do nothing
typedef int gpio_num_t;
enum { GPIO_MODE_OUTPUT, GPIO_PULLDOWN_ONLY };
#define GPIO_IS_VALID_OUTPUT_GPIO(n) ((n) >= 0 && (n) < 49)
inline void gpio_set_level(gpio_num_t, int) {}
inline void gpio_set_direction(gpio_num_t, int) {}
inline void gpio_set_pull_mode(gpio_num_t, int) {}
inline void gpio_hold_en(gpio_num_t) {}
inline void gpio_deep_sleep_hold_en() {}
