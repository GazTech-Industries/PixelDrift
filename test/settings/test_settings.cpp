// PC test for src/config.cpp: what survives a save, a reload, a power cut and a full or failing board.
// Run it with: python3 test/settings/run.py

#include <stdlib.h>

#include <memory>
#include <string>

// ArduinoJson takes its memory from here, so a test can make one allocation fail
static int failAlloc = -1;   // allocations left before the one that fails; -1: none fails
static int allocs = 0;       // allocations so far
static bool allocFails() { allocs++; return failAlloc >= 0 && failAlloc-- == 0; }
static void* testMalloc(size_t n) { return allocFails() ? nullptr : malloc(n); }
static void* testRealloc(void* p, size_t n) { return allocFails() ? nullptr : realloc(p, n); }
#define malloc testMalloc
#define realloc testRealloc
#include <ArduinoJson.h>
#undef malloc
#undef realloc

#include "../../src/config.cpp"

using namespace pixeldrift;

static int failures = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if (!(cond)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #cond); \
            failures++;                                    \
        }                                                  \
    } while (0)

bool pixeldrift::ledRmtAvailable() { return true; }

// Stands in for main.cpp's factory defaults
void pixeldrift::configBuildDefaults(Config& cfg) {
    cfg = Config{};
    cfg.maxBrightness = 255;
    cfg.lampCount = 14;
    for (uint8_t i = 0; i < cfg.lampCount; i++) snprintf(cfg.lamps[i].name, LAMP_NAME_LEN, "LAMP_%u", i);
    cfg.wifi.apWindowS = 120;
    cfg.battery.cal = BATTERY_CAL_ONE;
}

static Print logText;
static void powerUp() {
    flash.cutAfter = -1;
    configBegin(logText);
}
static void newBoard() {
    flash = Flash();
    powerUp();
}
static std::string asJson(const Config& cfg) {
    JsonDocument doc;
    configToJson(cfg, doc);
    std::string s;
    serializeJson(doc, s);
    return s;
}
static void apply(Config& cfg, const char* json) {
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json));
    configFromJson(cfg, doc.as<JsonVariantConst>());
    configValidate(cfg);
}
static const char* saveProfile(const char* name, uint8_t brightness) {
    Config cfg = config;
    cfg.maxBrightness = brightness;
    return profileSave(cfg, name);
}
// The brightness saved in a profile, or -1 if it can't be loaded
static int profileBrightness(const char* name) {
    Config cfg = config;
    return profileLoad(name, cfg) == nullptr ? cfg.maxBrightness : -1;
}

static void testReload() {
    newBoard();
    config.lampCount = MAX_LAMPS;
    for (uint8_t i = 0; i < MAX_LAMPS; i++) config.lamps[i].x = config.lamps[i].y = i;
    config.maxBrightness = 111;
    CHECK(configSave());
    const std::string saved = asJson(config);
    powerUp();
    CHECK(asJson(config) == saved);
}

// Replacing a file and losing power at any point leaves the old one or the new one
static void testPowerCut() {
    for (int cut = 0; cut < 10; cut++) {
        newBoard();
        config.maxBrightness = 111;
        configSave();
        saveProfile("S15", 111);
        flash.changes = 0;
        flash.cutAfter = cut;
        config.maxBrightness = 222;
        configSave();
        powerUp();
        CHECK(config.maxBrightness == 111 || config.maxBrightness == 222);
        flash.changes = 0;
        flash.cutAfter = cut;
        saveProfile("S15", 222);
        powerUp();
        const int b = profileBrightness("S15");
        CHECK(b == 111 || b == 222);
    }
}

// A save that doesn't fit says so and keeps the old file
static void testFull() {
    newBoard();
    config.maxBrightness = 111;
    configSave();
    CHECK(saveProfile("S15", 111) == nullptr);
    flash.capacity = flash.used() + 1000;
    config.maxBrightness = 222;
    CHECK(!configSave());
    CHECK(saveProfile("S15", 222) != nullptr);
    powerUp();
    CHECK(config.maxBrightness == 111);
    CHECK(profileBrightness("S15") == 111);
}

// So does one that runs out of memory, whichever allocation fails
static void testLowMemory() {
    int badSettings = 0, badProfiles = 0;
    for (int n = 0; n < 200; n++) {
        newBoard();
        config.maxBrightness = 111;
        configSave();
        saveProfile("S15", 111);
        const std::string before = asJson(config);
        config.maxBrightness = 222;
        const std::string after = asJson(config);

        failAlloc = n;
        const bool ok = configSave();
        failAlloc = -1;
        powerUp();
        if (asJson(config) != (ok ? after : before)) badSettings++;

        allocs = 0;
        ProfileList list;
        profileList(list);
        failAlloc = allocs + n;   // profileSave() looks for the profile first, like this: fail after that
        const bool saved = saveProfile("S15", 222) == nullptr;
        failAlloc = -1;
        Config got = config;
        if (profileLoad("S15", got) != nullptr || got.maxBrightness != (saved ? 222 : 111) || got.lampCount != 14) badProfiles++;
    }
    CHECK(badSettings == 0);
    CHECK(badProfiles == 0);

    // A new profile never takes the place of one that just couldn't be read. (The first five allocations are
    // skipped: ArduinoJson 7.4.2 itself can crash if one of those fails.)
    int lost = 0;
    for (int n = 5; n < 200; n++) {
        newBoard();
        saveProfile("S15", 111);
        failAlloc = n;
        saveProfile("AE86", 222);
        failAlloc = -1;
        if (profileBrightness("S15") != 111) lost++;
    }
    CHECK(lost == 0);
}

// All eight slots can be used, and a damaged file's slot is used again once the others are taken
static void testSlots() {
    newBoard();
    char name[8];
    for (int i = 1; i <= MAX_PROFILES; i++) {
        snprintf(name, sizeof name, "Car %d", i);
        CHECK(profileSave(config, name) == nullptr);
    }
    CHECK(profileSave(config, "Car 9") != nullptr);
    flash.files["/profile3.json"].resize(50);
    CHECK(profileSave(config, "Car 9") == nullptr);
    ProfileList list;
    profileList(list);
    CHECK(list.count == MAX_PROFILES && std::string(list.names[2]) == "Car 9");
}

// Names too long for their space are cut between characters, so the page and the car agree on them
static void testNames() {
    newBoard();
    for (const char* name : {"S15 body", "S15 ドリフト仕様車", "Skyline R34 drift 🚗🏁🔥", "Nürburgring Silvia S15 Ü"}) {
        CHECK(profileSave(config, name) == nullptr);
        ProfileList list;
        profileList(list);
        CHECK(list.count == 1);
        const std::string n = list.names[0];
        CHECK(std::string(name).compare(0, n.size(), n) == 0);
        const size_t next = n.size();
        CHECK(name[next] == '\0' || (uint8_t(name[next]) & 0xC0) != 0x80);   // not part-way through a character
        CHECK(profileDelete(n.c_str()) == nullptr);
    }
    // One saved with a cut character by older firmware shows without it, and can be loaded and deleted
    flash.files["/profile1.json"] = "{\"name\":\"R34 \xF0\x9F\x9A\",\"config\":{\"maxBrightness\":99}}";
    ProfileList list;
    profileList(list);
    CHECK(list.count == 1 && std::string(list.names[0]) == "R34");
    CHECK(profileBrightness(list.names[0]) == 99);
    CHECK(profileDelete(list.names[0]) == nullptr);
}

static void testWifiPassword() {
    newBoard();
    const std::string longest(63, 'a'), tooLong(64, 'b');
    apply(config, "{\"wifi\":{\"password\":\"drift123\"}}");
    CHECK(std::string(config.wifi.password) == "drift123");
    apply(config, ("{\"wifi\":{\"password\":\"" + tooLong + "\"}}").c_str());
    CHECK(std::string(config.wifi.password) == "drift123");
    apply(config, "{\"wifi\":{\"password\":\"short\"}}");
    CHECK(std::string(config.wifi.password) == "drift123");
    apply(config, ("{\"wifi\":{\"password\":\"" + longest + "\"}}").c_str());
    CHECK(config.wifi.password == longest);
    apply(config, "{\"wifi\":{\"password\":\"\"}}");
    CHECK(config.wifi.password[0] == '\0');
}

int main() {
    testReload();
    testPowerCut();
    testFull();
    testLowMemory();
    testSlots();
    testNames();
    testWifiPassword();
    if (failures == 0) printf("all passed\n");
    return failures == 0 ? 0 : 1;
}
