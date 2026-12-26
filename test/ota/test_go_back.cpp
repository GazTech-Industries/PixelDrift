// "Go back": offered only when it would work, and with the right version. The running firmware is
// this one (FIRMWARE_TAG below) throughout; what changes is the other slot.
#include "ota_test.h"

extern const char FIRMWARE_TAG[] = "PDFW1:esp32s3_supermini;2.0.0;";

using namespace pixeldrift;

int main() {
    Print log;
    String error;
    const auto older = makeFirmware("PDFW1:esp32s3_supermini;1.0.0;", 1);
    const auto newer = makeFirmware("PDFW1:esp32s3_supermini;3.0.0;", 2);
    const auto pcb = makeFirmware("PDFW1:pixeldrift_rev-1_0;1.0.0;", 3);
    const auto untagged = makeFirmware("DLFW1:esp32s3_supermini;0.9.0;", 4);
    const auto intoOtherSlot = [](const std::vector<uint8_t>& f) { std::copy(f.begin(), f.end(), testFlash[1].begin()); };

    puts("an empty other slot");
    otaBegin(log);
    CHECK(!otaCanGoBack());

    puts("updated over Wi-Fi from 1.0.0");
    intoOtherSlot(older);
    testNvs = {{"prev", "1.0.0"}, {"next", "2.0.0"}};
    CHECK(otaCanGoBack());
    CHECK(said("previous") == "1.0.0");

    puts("flashed over USB since: the saved version isn't the one in the other slot");
    testNvs = {{"prev", "1.5.0"}, {"next", "1.0.0"}};
    CHECK(said("previous") == "1.0.0");
    CHECK(otaRollBack());
    CHECK(testNvs["next"] == "1.0.0");

    puts("the other slot has another board's firmware");
    intoOtherSlot(pcb);
    CHECK(!otaCanGoBack());
    CHECK(said("canGoBack") == "false");
    CHECK(!otaRollBack());

    puts("firmware from before the PDFW1 tag: allowed, with no name");
    intoOtherSlot(untagged);
    CHECK(otaCanGoBack());
    CHECK(said("previous") == "");

    puts("an upload that was damaged on the way");
    intoOtherSlot(older);
    testBootNext = 0;
    testNvs = {{"prev", "1.0.0"}, {"next", "2.0.0"}};
    auto damaged = newer;
    damaged[200000] ^= 1;
    CHECK(!upload(damaged, error));
    CHECK(testBootNext == 0);
    CHECK((said("canGoBack") == "true") == otaRollBack());   // offered only if it works
    CHECK(!otaCanGoBack());

    puts("a good upload after it");
    CHECK(upload(newer, error));
    CHECK(testBootNext == 1);

    puts(failures ? "FAILED" : "all passed");
    return failures != 0;
}
