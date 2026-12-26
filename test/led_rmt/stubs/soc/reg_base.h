#pragma once
#include <cstdint>
extern volatile uint32_t simRam[8 * 48];   // the RMT's memory
#define DR_REG_RMT_BASE (reinterpret_cast<uintptr_t>(simRam) - 0x800)
