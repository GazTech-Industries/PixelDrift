#pragma once
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
void simLock();     // interrupts off, as portENTER_CRITICAL does on the interrupt's own core
void simUnlock();
#define portENTER_CRITICAL(lock) ((void)(lock), simLock())
#define portEXIT_CRITICAL(lock) ((void)(lock), simUnlock())
#define portENTER_CRITICAL_ISR(lock) ((void)0)
#define portEXIT_CRITICAL_ISR(lock) ((void)0)
inline int xPortGetCoreID() { return 1; }
