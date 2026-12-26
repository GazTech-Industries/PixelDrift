// Done pressed during an upload: the main loop stops the update (otaAbort) while the web server's
// task is writing a piece of it. Built with ThreadSanitizer, which fails the test if the two touch
// the update's memory without a lock.
#include "ota_test.h"
#include <atomic>
#include <thread>

extern const char FIRMWARE_TAG[] = "PDFW1:esp32s3_supermini;2.0.0;";

int main() {
    Print log;
    const auto file = makeFirmware("PDFW1:esp32s3_supermini;3.0.0;", 2);
    pixeldrift::otaBegin(log);
    for (int i = 0; i < 20; i++) {
        std::atomic<bool> started{false};
        std::thread web([&] {
            String error;
            if (!pixeldrift::otaStart(file.size(), error)) return;
            started = true;
            for (size_t at = 0; at < 200000; at += 1000) {
                if (!pixeldrift::otaWrite(&file[at], 1000, at, error)) return;
            }
        });
        while (!started) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::microseconds(50 * i));
        pixeldrift::otaAbort();
        web.join();
        pixeldrift::otaAbort();
        if (pixeldrift::otaBusy()) return puts("FAILED: still busy"), 1;
    }
    puts("stopped 20 uploads");
    return 0;
}
