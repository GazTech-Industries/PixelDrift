// Wi-Fi access point and the config web API. See web.h.
//
// Pages (gzipped, built into the firmware from ui/ by tools/embed_ui.py):
//   GET  /               the welcome page (ui/welcome.html): buttons for the two profiles used
//                        last, which load one and go to driving, and a Settings button
//   GET  /settings       the settings page (ui/index.html)
// Home screen app files, so "Add to Home Screen" gives a PixelDrift icon that opens full screen:
//   GET  /manifest.webmanifest, /icon-192.png, /icon-512.png, /apple-touch-icon.png, /favicon.ico
//        (also /apple-touch-icon-precomposed.png, which iPhones ask for anyway)
// Anything else that isn't /api/ is redirected to /.
//
// API (all JSON). Reboot, reset, exit, update, rollback and restarts refuse (403) a web page from another site:
//   GET  /api/config     the current settings. A Wi-Fi password shows as "********", and
//                        sending "********" back leaves the password as it is.
//   POST /api/config     change settings. Any part of config.json can be sent; keys that are
//                        left out keep their value. Replies {"ok":true,"reboot":<bool>}, where
//                        reboot says a change only takes effect after a reboot.
//   GET  /config.json    the settings as a file download (export), named after the loaded
//                        profile if there is one. Import is a POST /api/config.
//   GET  /api/status     firmware, Wi-Fi and live car readings; "boot" changes at every start.
//                        "unsaved" is true while a change isn't in config.json yet, and "saveFailed"
//                        once writing it hasn't worked (it's tried again every 30 s).
//                        "power" is the LED power limit: {"ma":1400,"wantMa":2600,"limitMa":2000,
//                        "carPct":100,"extraPct":45}, the estimated current as sent and without the
//                        limit (LEDs + board), and the car lamps' and underglow / spectator bar's
//                        brightness as % of the brightness cap. "parts" splits "ma" up:
//                        {"board":150,"carRgb":40,"underglow":310,"carRgbw":95,"spectator":12},
//                        each LED output as sent, its dark LEDs (~1 mA each) included.
//                        "ledDriver" is the LED driver in use, {"name":"PixelDrift","frames":91234,
//                        "cut":0,"stale":0,"errors":0,"resets":0,"slackUs":87} for PixelDrift's own:
//                        frames cut short by a late refill, glitched, and the closest refill in 5 s
//                        ("none" if the PixelDrift driver couldn't start: the LEDs are off; the
//                        board's RGB LED counts in "frames" too). "statusLed" is the status
//                        LED's state name, while one shows (a status lamp or the board's RGB LED).
//   GET  /api/live       the same as /api/status, streamed as server-sent events ("status")
//                        about ten times a second while a page is listening, for the Status and
//                        RC screens. One connection, so no new request for each reading.
//   GET  /api/board      what the page can choose from: this board's LED pins, the names used
//                        in config.json for each list, and the limits. "onboardLedPin" is the
//                        board's own RGB LED's GPIO (left out if it has none). "ledPower" is
//                        false on a board with no LED power switch. "wifiButtonPin" is the GPIO
//                        of the BOOT button that turns Wi-Fi back on (left out if there is none)
//   POST /api/reboot     save (if needed) and restart
//   POST /api/reset      factory reset: rebuild config.json from main.cpp's defaults, restart.
//                        Saved profiles are kept.
//   GET  /api/profiles   the saved profiles: {"profiles":["S15","AE86"],"current":"S15",
//                        "recent":["AE86","S15"]}, where current is the one last loaded or saved
//                        ("" if none) and recent is the two used last, most recent first
//   POST /api/profiles   {"save":"S15"} saves the current settings, except Wi-Fi (and the page and
//                        power limit settings, which stay with the board too), as a profile,
//                        replacing one with the same name. {"load":"S15"} replaces the settings
//                        with the profile's, keeping the Wi-Fi settings, and replies like POST
//                        /api/config. {"delete":"S15"} deletes one. Names ignore case. A failure
//                        replies 400 with {"ok":false,"error":"..."}, the reason in words.
//   POST /api/exit       the page's "Done": save (if needed) and turn Wi-Fi off
//   POST /api/preview    {"lights":true} lights the car as if the lights switch were on, so the
//                        LEDs can be checked without a receiver. Off again at Done.
//                        {"colour":"brake"} lights only what uses that colour, for the Colours
//                        screen, and {"colour":""} stops. It stops by itself if not repeated
//                        within a few seconds, so it can't be left on by a phone that went away.
//                        {"output":"carRgb","show":"red"} lights that LED output pure red (or
//                        "green" or "blue") through its colour order, with everything else dark,
//                        for the Setup screen's colour-order test. {"output":""} stops, and it
//                        stops by itself like the colour preview. {"output":"onboard"} does
//                        the same on the board's own RGB LED, leaving the strips as they are.
//                        {"underglow":"comet"} runs that underglow effect whatever the underglow
//                        switch says (lit even with the lights off), for the Lamps screen's "Show on
//                        the car". {"underglow":""} stops, and it stops by itself like the colour preview.
//   POST /api/identify   {"lamp":3} flashes lamp 3 (counting from 0, in strip order) for a few
//                        seconds; {"all":true} lights each lamp in turn; {} stops. The other car
//                        lamps go dark meanwhile.
//   POST /api/drive      {"profile":"S15"} loads that profile (like {"load":"S15"} above, or
//                        leave it out to keep the settings), saves, and goes to driving: Wi-Fi
//                        off. If the settings need a reboot, the board restarts with Wi-Fi off
//                        instead. Replies {"ok":true,"reboot":<bool>}, or 400 like /api/profiles.
//   GET  /api/update     firmware updates: {"version":"0.9.0","board":"esp32s3_supermini",
//                        "slot":"app0","maxBytes":1835008,"autoRollback":true,"busy":false,
//                        "canGoBack":true,"previous":"0.8.0","failed":"0.9.1","boot":123,
//                        "last":{"result":"updated","from":"0.9.0","to":"0.9.1"}}, where previous
//                        (if known) is the version "go back" boots, failed is an update that
//                        didn't start and was rolled back, boot changes at every start, and last
//                        (only after an update or "go back") says how it went: updated, wentBack,
//                        rolledBack or notStarted. See ota.h.
//   POST /api/update     the body is firmware.bin (Content-Type application/octet-stream). It's
//                        written to the other firmware slot and checked; if it passes, the board
//                        saves and reboots into it and replies {"ok":true,"version":"0.9.0"}
//                        first. Otherwise 400 {"ok":false,"error":"..."} and nothing changes.
//   POST /api/rollback   boot the firmware in the other slot ("go back"), and reboot
//   POST /api/restarts   clears the count of restarts the car didn't ask for (brownout, crash,
//                        watchdog) that GET /api/status shows as unexpectedRestarts. See boot_info.h.

#include "web.h"

#include <atomic>
#include <WiFi.h>
#include <AsyncUDP.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <AsyncJson.h>
#include <esp_mac.h>
#include <esp_attr.h>  // RTC_NOINIT_ATTR
#include <strings.h>   // strcasecmp

#include "config.h"
#include "ota.h"
#include "boot_info.h"
#include "dns_reply.h"
#include "ui_index_html.h"     // generated from ui/index.html by tools/embed_ui.py
#include "ui_welcome_html.h"   // and from ui/welcome.html
#include "ui_app_files.h"      // and the manifest and icons from ui/

namespace pixeldrift {

namespace {

// Shown instead of a saved Wi-Fi password, and ignored when it comes back in a POST, so the
// password never leaves the board and a round trip (or an import of an export) keeps it.
constexpr const char* PASSWORD_MASK = "********";

constexpr uint32_t SAVE_DELAY_MS     = 1000;   // save this long after the last change
constexpr uint32_t SAVE_RETRY_MS     = 30000;  // if it couldn't be written, try again this much later
constexpr uint32_t ACTION_DELAY_MS   = 500;    // let the reply reach the phone before Wi-Fi goes
constexpr uint32_t STATION_POLL_MS   = 250;    // how often to check for a phone during the window
constexpr uint32_t WIFI_BUTTON_MS    = 50;     // the BOOT button must stay up, or down, this long to count
constexpr size_t   MAX_POST_BYTES    = 16384;  // a full config.json is about 7 KB with 64 lamps
// The access point's transmit power. Many ESP32-S3 / C3 SuperMini boards can't transmit at full
// power (a poorly matched chip antenna and a small 3.3 V regulator), and the access point never
// shows up on a phone, so they stay at 8.5 dBm. The XIAO ESP32S3 has a proper external antenna and
// regulator, so it gets more: at 8.5 dBm a phone a few metres from the car can lose packets, and
// the page stalls while they're sent again.
#if defined(BOARD_SEEED_XIAO_ESP32S3)
constexpr wifi_power_t AP_TX_POWER    = WIFI_POWER_15dBm;
#else
constexpr wifi_power_t AP_TX_POWER    = WIFI_POWER_8_5dBm;
#endif
constexpr uint32_t IDENTIFY_MS       = 3000;   // how long "flash this lamp" lasts
constexpr uint32_t IDENTIFY_BLINK_MS = 150;    // its on / off time
constexpr uint32_t IDENTIFY_STEP_MS  = 800;    // each lamp's turn in "flash each lamp"
constexpr int16_t  IDENTIFY_NONE     = -1;
constexpr int16_t  IDENTIFY_ALL      = -2;
constexpr uint32_t COLOUR_PREVIEW_MS = 5000;   // the page repeats the colour preview more often than this
constexpr uint8_t  NO_COLOUR         = 0xFF;
constexpr uint8_t  NO_OUTPUT         = 0xFF;
constexpr uint32_t LIVE_MS           = 100;    // how often /api/live sends the readings
constexpr size_t   LIVE_MAX_WAITING  = 2;      // skip a reading while a phone is this far behind
constexpr uint32_t LIVE_RETRY_MS     = 1000;   // the page reconnects this soon if the stream drops
constexpr uint32_t LIVE_STUCK_MS     = 3000;   // drop a listener that hasn't answered for this long
constexpr uint32_t UPDATE_STALE_MS   = 15000;  // an upload that has sent nothing for this long is dropped

// The access point's address. Set up like the ESCape32 Wi-Fi link: the board is the gateway and
// the DNS server for whatever joins. A phone then treats the car's Wi-Fi as its connection (and
// may ask "no internet, stay connected?"), instead of keeping mobile data as its main connection
// and sending the page's requests there, which stalled the page. The DNS server answers only the
// car's own names and the internet-check hosts with this address, and ignores every other
// name, so a laptop that's also on its home Wi-Fi keeps using the home DNS (see dns_reply.h).
// A request for one of those names (an internet check) is redirected to the welcome page, so a
// phone or laptop may open it in a sign-in window.
// The web side copies the ExpressLRS receiver's Wi-Fi page (src/lib/WIFI/devWIFI.cpp): a request
// for any name that isn't its address is redirected to http://<address>/, and Windows' internet
// check (/connecttest.txt) is sent to http://logout.net, so Windows sees a sign-in network with
// no internet and opens its sign-in page (www.msftconnecttest.com/redirect), which lands here.
const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_SUBNET(255, 255, 255, 0);
const IPAddress NO_ADDRESS(0, 0, 0, 0);

constexpr uint8_t  RECENT_PROFILES = 2;             // how many GET /api/profiles lists as recent
constexpr uint32_t DRIVE_MAGIC     = 0x44524956;    // "DRIV": restart straight into driving

enum WifiState : uint8_t { WIFI_STATE_OFF, WIFI_STATE_WINDOW, WIFI_STATE_CONFIG };
enum Action : uint8_t { ACTION_NONE, ACTION_EXIT, ACTION_REBOOT, ACTION_RESET, ACTION_DRIVE, ACTION_ROLLBACK };

// Set just before POST /api/drive restarts the board, so it starts with Wi-Fi off. RTC memory
// that isn't cleared at boot keeps it through a restart; a power-up leaves it at random.
RTC_NOINIT_ATTR uint32_t driveAfterRestart;

Print*          logOut = nullptr;
WebStatusFiller statusFiller = nullptr;

AsyncWebServer   server(80);
AsyncEventSource live("/api/live");
AsyncUDP         dns;   // the DNS server, see dns_reply.h

std::atomic<uint8_t> wifiState{WIFI_STATE_OFF};
std::atomic<uint8_t> action{ACTION_NONE};
std::atomic<bool>    previewLights{false};
std::atomic<int16_t> identifyWhich{IDENTIFY_NONE};   // a lamp, IDENTIFY_ALL or IDENTIFY_NONE
std::atomic<uint32_t> identifyStartMs{0};
std::atomic<uint8_t>  previewColour{NO_COLOUR};    // a ColourSlot, or NO_COLOUR
std::atomic<uint32_t> previewColourMs{0};          // when the page last asked for it
std::atomic<uint8_t>  orderTestOutput{NO_OUTPUT};  // the colour-order test's LedOutputId, or NO_OUTPUT
std::atomic<uint8_t>  orderTestRgb{0};             // 0 red, 1 green, 2 blue
std::atomic<uint32_t> orderTestMs{0};              // when the page last asked for it
std::atomic<uint8_t>  previewUg{NUM_UG_FX};        // the underglow effect to show, or NUM_UG_FX for none
std::atomic<uint32_t> previewUgMs{0};              // when the page last asked for it
uint32_t actionAtMs = 0;
uint32_t apStartMs = 0;
uint32_t apWindowMs = 0;
uint32_t lastStationPollMs = 0;
uint8_t stations = 0;   // phones (or laptops) joined to the access point at the last check
uint32_t lastLiveMs = 0;
uint32_t liveBehindMs = 0;   // when the pages on /api/live fell behind, 0 while they keep up
// The BOOT button turns Wi-Fi back on, but only while it's off (see webBegin). The pin is left
// alone until Wi-Fi first turns off, and a press only counts once the button has been seen up,
// so a button held through power-up (or still held from before) does nothing.
uint8_t  wifiButtonPin = PIN_NONE;
bool     wifiButtonDown = true;      // as last read; starts down, so it has to be seen up first
bool     wifiButtonArmed = false;    // seen up for WIFI_BUTTON_MS since Wi-Fi went off
uint32_t wifiButtonChangedMs = 0;
char     apSsid[WIFI_SSID_LEN] = "";
char     chipSuffix[WIFI_SUFFIX_LEN] = "";   // the Wi-Fi name end used when none is set: 4 hex digits of the MAC

// `config` is only written by the main loop (in webLoop). The web task reads it, and builds
// changes in `pending`, while holding `lock`; webLoop holds it while copying pending in.
SemaphoreHandle_t lock = nullptr;
Config pending;
bool   havePending = false;
Config bootConfig;          // the settings the board started with (for "needs a reboot")
bool   saveDue = false;
bool   saveFailed = false;   // the last try didn't work, so the change isn't in config.json yet
uint32_t lastChangeMs = 0;   // the last change, or the last failed save
Config profileScratch;      // web task only: settings on their way to or from a profile file

struct Locked {
    Locked()  { xSemaphoreTake(lock, portMAX_DELAY); }
    ~Locked() { xSemaphoreGive(lock); }
};

// The settings the page should see: the queued ones if a change hasn't been applied yet.
// Call with the lock held.
const Config& latest() {
    return havePending ? pending : config;
}

void sendJson(AsyncWebServerRequest* request, int code, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    AsyncWebServerResponse* res = request->beginResponse(code, "application/json", body);
    res->addHeader("Cache-Control", "no-store");
    request->send(res);
}

void sendOk(AsyncWebServerRequest* request) {
    request->send(200, "application/json", "{\"ok\":true}");
}

void configJson(JsonDocument& doc) {
    {
        Locked l;
        configToJson(latest(), doc);
    }
    const char* pass = doc["wifi"]["password"];
    if (pass != nullptr && pass[0] != '\0') doc["wifi"]["password"] = PASSWORD_MASK;
}

void handleGetConfig(AsyncWebServerRequest* request) {
    JsonDocument doc;
    configJson(doc);
    sendJson(request, 200, doc);
}

// The export's file name: pixeldrift-<profile>.json while a profile is loaded, so exports for
// different bodies don't overwrite each other, otherwise pixeldrift-config.json. Only letters,
// digits and '_' are kept; any other run of characters becomes one '-', so the name is safe in
// the header and on any phone or PC ("S15 body" -> pixeldrift-S15-body.json).
void exportFileName(const char* profile, char* out, size_t len) {
    char name[PROFILE_NAME_LEN];
    size_t n = 0;
    for (const char* p = profile; p != nullptr && *p != '\0' && n < sizeof name - 1; p++) {
        const char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
            name[n++] = c;
        } else if (n > 0 && name[n - 1] != '-') {
            name[n++] = '-';
        }
    }
    while (n > 0 && name[n - 1] == '-') n--;
    name[n] = '\0';
    snprintf(out, len, "pixeldrift-%s.json", n > 0 ? name : "config");
}

void handleExport(AsyncWebServerRequest* request) {
    JsonDocument doc;
    configJson(doc);
    char file[20 + PROFILE_NAME_LEN];   // "pixeldrift-" + name + ".json"
    exportFileName(doc["profile"] | "", file, sizeof file);
    char disposition[40 + sizeof file];
    snprintf(disposition, sizeof disposition, "attachment; filename=\"%s\"", file);
    String body;
    serializeJsonPretty(doc, body);
    AsyncWebServerResponse* res = request->beginResponse(200, "application/json", body);
    res->addHeader("Content-Disposition", disposition);
    res->addHeader("Cache-Control", "no-store");
    request->send(res);
}

void handlePostConfig(AsyncWebServerRequest* request, JsonVariant& json) {
    if (!json.is<JsonObject>()) {
        request->send(400, "application/json", "{\"ok\":false,\"error\":\"expected a JSON object\"}");
        return;
    }
    const char* pass = json["wifi"]["password"];
    if (pass != nullptr && strcmp(pass, PASSWORD_MASK) == 0) json["wifi"].remove("password");   // unchanged

    bool reboot;
    {
        Locked l;
        if (!havePending) pending = config;
        configFromJson(pending, json.as<JsonVariantConst>());
        configValidate(pending);
        havePending = true;
        reboot = configNeedsReboot(bootConfig, pending);
    }
    JsonDocument doc;
    doc["ok"] = true;
    doc["reboot"] = reboot;
    sendJson(request, 200, doc);
}

void handleGetProfiles(AsyncWebServerRequest* request) {
    ProfileList list;
    profileList(list);
    char current[PROFILE_NAME_LEN];
    {
        Locked l;
        strlcpy(current, latest().profile, sizeof current);
    }
    JsonDocument doc;
    JsonArray names = doc["profiles"].to<JsonArray>();
    for (uint8_t i = 0; i < list.count; i++) names.add(list.names[i]);
    doc["current"] = current;
    profileRecent(list);
    JsonArray recent = doc["recent"].to<JsonArray>();
    for (uint8_t i = 0; i < list.count && i < RECENT_PROFILES; i++) recent.add(list.names[i]);
    sendJson(request, 200, doc);
}

// Profile files are written and read here, on the web task: they're separate from config.json,
// which only the main loop writes. Loading one goes through `pending` like any other change.
void handlePostProfiles(AsyncWebServerRequest* request, JsonVariant& json) {
    const char* save = json["save"];
    const char* load = json["load"];
    const char* del  = json["delete"];
    const char* error = nullptr;
    bool reboot = false;
    char name[PROFILE_NAME_LEN];
    if (save != nullptr) {
        {
            Locked l;
            profileScratch = latest();
        }
        error = profileSave(profileScratch, save);
        if (error == nullptr) {
            profileTidyName(save, name);
            Locked l;
            if (!havePending) pending = config;
            strlcpy(pending.profile, name, sizeof pending.profile);
            havePending = true;
            reboot = configNeedsReboot(bootConfig, pending);
        }
    } else if (load != nullptr) {
        {
            Locked l;
            profileScratch = latest();
        }
        error = profileLoad(load, profileScratch);
        if (error == nullptr) {
            Locked l;
            pending = profileScratch;
            havePending = true;
            reboot = configNeedsReboot(bootConfig, pending);
        }
    } else if (del != nullptr) {
        error = profileDelete(del);
        if (error == nullptr) {
            profileTidyName(del, name);
            Locked l;
            if (strcasecmp(latest().profile, name) == 0) {   // the settings no longer match a profile
                if (!havePending) pending = config;
                pending.profile[0] = '\0';
                havePending = true;
            }
            reboot = configNeedsReboot(bootConfig, latest());
        }
    } else {
        error = "expected save, load or delete";
    }

    JsonDocument doc;
    doc["ok"] = error == nullptr;
    if (error != nullptr) doc["error"] = error;
    else doc["reboot"] = reboot;
    sendJson(request, error == nullptr ? 200 : 400, doc);
}

// Which lamp to pick out at `now`, without changing anything (the web task and the main
// loop both ask). -1 when nothing is being identified, or it has finished.
int16_t identifyAt(uint32_t now, bool* lit) {
    const int16_t which = identifyWhich;
    if (which == IDENTIFY_NONE) return -1;
    const uint32_t elapsed = now - identifyStartMs;
    if (which == IDENTIFY_ALL) {
        const uint32_t step = elapsed / IDENTIFY_STEP_MS;
        if (step >= bootConfig.lampCount) return -1;
        if (lit) *lit = true;
        return int16_t(step);
    }
    if (elapsed >= IDENTIFY_MS || which >= bootConfig.lampCount) return -1;
    if (lit) *lit = (elapsed / IDENTIFY_BLINK_MS) % 2 == 0;
    return which;
}

void handleIdentify(AsyncWebServerRequest* request, JsonVariant& json) {
    int16_t which = IDENTIFY_NONE;
    if (json["all"].as<bool>()) {
        which = IDENTIFY_ALL;
    } else if (json["lamp"].is<int>()) {
        // Lamps added since power-up have no LED yet, so only the ones the strip was set up with
        const int lamp = json["lamp"].as<int>();
        if (lamp < 0 || lamp >= bootConfig.lampCount) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"no such lamp on the strip\"}");
            return;
        }
        which = int16_t(lamp);
    }
    identifyStartMs = millis();
    identifyWhich = which;
    sendOk(request);
}

void handleBoard(AsyncWebServerRequest* request) {
    JsonDocument doc;
    configDescribe(doc.to<JsonObject>());
    if (wifiButtonPin != PIN_NONE) doc["wifiButtonPin"] = wifiButtonPin;   // the BOOT button (see webBegin)
    sendJson(request, 200, doc);
}

// What GET /api/status and /api/live send. Takes the lock, so not with it held.
void statusJson(JsonDocument& doc) {
    doc["uptimeS"] = millis() / 1000;
    doc["freeHeap"] = ESP.getFreeHeap();

    JsonObject wifi = doc["wifi"].to<JsonObject>();
    wifi["ssid"] = apSsid;
    wifi["chipSuffix"] = chipSuffix;   // what an empty wifi.suffix gives, for the Setup page
    wifi["clients"] = WiFi.softAPgetStationNum();

    {
        Locked l;
        doc["rebootNeeded"] = configNeedsReboot(bootConfig, latest());
        doc["unsaved"] = havePending || saveDue;
        doc["saveFailed"] = saveFailed;
    }
    doc["previewLights"] = previewLights.load();
    doc["identify"] = identifyAt(millis(), nullptr);
    if (statusFiller != nullptr) statusFiller(doc.as<JsonObject>());
}

void handleStatus(AsyncWebServerRequest* request) {
    JsonDocument doc;
    statusJson(doc);
    sendJson(request, 200, doc);
}

// The live readings for pages listening on /api/live. Called from webLoop.
// A phone that walks out of range, sleeps or drops the connection without closing it stops
// taking readings, and its queue fills up. That's skipped readings for every page, until the TCP
// library drops that connection after LIVE_STUCK_MS without an answer (see live.onConnect).
// Never call live.close(): each connection it closes takes itself off the list that close() is
// walking through, so it reads freed memory and can restart the board (ESPAsyncWebServer 3.12.1).
void sendLive(uint32_t now) {
    if (live.count() == 0) {
        liveBehindMs = 0;
        return;
    }
    if (live.avgPacketsWaiting() > LIVE_MAX_WAITING) {
        if (liveBehindMs == 0) {
            liveBehindMs = now | 1;   // never 0, which means "keeping up"
        } else if (now - liveBehindMs >= LIVE_STUCK_MS) {
            logOut->printf("[web] /api/live: a page has stopped taking readings (%u listening)\n", unsigned(live.count()));
            liveBehindMs = 0;
        }
        return;
    }
    liveBehindMs = 0;
    JsonDocument doc;
    statusJson(doc);
    String body;
    serializeJson(doc, body);
    live.send(body.c_str(), "status");
}

void handlePreview(AsyncWebServerRequest* request, JsonVariant& json) {
    const bool lights = json["lights"].is<bool>();
    const char* colour = json["colour"];
    const char* output = json["output"];
    const char* underglow = json["underglow"];
    if (!lights && colour == nullptr && output == nullptr && underglow == nullptr) {
        request->send(400, "application/json", "{\"ok\":false,\"error\":\"expected lights: true or false, colour, output or underglow\"}");
        return;
    }
    uint8_t rgb = 0;
    if (output != nullptr && *output != '\0') {
        static const char* const RGB_NAMES[] = { "red", "green", "blue" };
        const char* show = json["show"] | "";
        while (rgb < 3 && strcmp(show, RGB_NAMES[rgb]) != 0) rgb++;
        if (rgb == 3) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"show must be red, green or blue\"}");
            return;
        }
    }
    if (lights) previewLights = json["lights"].as<bool>();
    if (colour != nullptr) {
        const uint8_t slot = colourSlotFromName(colour);   // "" (or an unknown name) stops it
        previewColourMs = millis();
        previewColour = slot < NUM_COLOUR_SLOTS ? slot : NO_COLOUR;
    }
    if (output != nullptr) {
        const uint8_t id = outputFromName(output);   // "" (or an unknown name) stops it
        orderTestRgb = rgb;
        orderTestMs = millis();
        orderTestOutput = id < NUM_LED_OUTPUTS ? id
                        : strcmp(output, "onboard") == 0 ? ORDER_TEST_ONBOARD : NO_OUTPUT;
    }
    if (underglow != nullptr) {
        previewUgMs = millis();
        previewUg = underglowFxFromName(underglow);   // "" (or an unknown name) stops it
    }
    sendOk(request);
}

void sendError(AsyncWebServerRequest* request, int code, const String& error) {
    JsonDocument doc;
    doc["ok"] = false;
    doc["error"] = error;
    sendJson(request, code, doc);
}

// True if a browser sent this for a page that isn't the car's. Any web page open on a phone that's on
// the car's Wi-Fi can send a plain POST here without the browser asking first, so the requests that
// don't need JSON (reset, reboot, Done, firmware) check. Browsers name the page's site in "Origin";
// tools (curl, tools/ota_upload.py) don't send it, and are let through.
bool fromAnotherSite(AsyncWebServerRequest* request) {
    if (!request->hasHeader("Origin")) return false;
    const String origin = request->header("Origin");
    if (!origin.startsWith("http://")) return true;
    const String site = origin.substring(7);
    return site != WiFi.softAPIP().toString() && !dnsNameIsOurs(site.c_str(), apSsid);
}

constexpr const char* OTHER_SITE_ERROR = "Only the car's own page can do that";

void queueAction(AsyncWebServerRequest* request, Action a) {
    if (fromAnotherSite(request)) return sendError(request, 403, OTHER_SITE_ERROR);
    actionAtMs = millis() + ACTION_DELAY_MS;
    action = a;
    sendOk(request);
}

// ---------- firmware updates (POST /api/update) ----------
// The upload arrives in pieces on the web server's task. Only one at a time: `updateOwner` is the
// request it belongs to, and `updateError` says why it failed (empty while all is well).
AsyncWebServerRequest* updateOwner = nullptr;
String   updateError;
uint32_t updateLastMs = 0;

void handleUpdateBody(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    const uint32_t now = millis();
    if (index == 0) {
        if (fromAnotherSite(request)) return;   // refused at the end
        if (updateOwner != nullptr && now - updateLastMs < UPDATE_STALE_MS) return;   // busy: refused at the end
        if (updateOwner != nullptr) otaAbort();   // an old upload that went quiet
        updateOwner = request;
        updateError = "";
        updateLastMs = now;
        logOut->printf("[web] firmware upload, %u bytes\n", unsigned(total));
        // A phone that walks away mid-upload: stop, and keep the running firmware
        request->onDisconnect([request]() {
            if (updateOwner == request) {
                otaAbort();
                updateOwner = nullptr;
            }
        });
        if (!otaStart(total, updateError)) return;
    }
    if (updateOwner != request || updateError.length()) return;
    updateLastMs = now;
    otaWrite(data, len, index, updateError);
}

void handleUpdateDone(AsyncWebServerRequest* request) {
    if (fromAnotherSite(request)) return sendError(request, 403, OTHER_SITE_ERROR);
    if (updateOwner != request) {
        sendError(request, otaBusy() ? 409 : 400, otaBusy() ? "Another update is being sent" : "No firmware arrived");
        return;
    }
    updateOwner = nullptr;
    if (updateError.length() == 0) otaFinish(updateError);
    if (updateError.length()) {
        otaAbort();
        logOut->printf("[web] firmware update failed: %s\n", updateError.c_str());
        sendError(request, 400, updateError);
        return;
    }
    JsonDocument doc;
    doc["ok"] = true;
    doc["version"] = otaNewVersion();
    sendJson(request, 200, doc);
    actionAtMs = millis() + ACTION_DELAY_MS;
    action = ACTION_REBOOT;   // saves first, then restarts into the new firmware
}

void handleGetUpdate(AsyncWebServerRequest* request) {
    JsonDocument doc;
    otaDescribe(doc.to<JsonObject>());
    sendJson(request, 200, doc);
}

void redirectTo(AsyncWebServerRequest* request, const String& where) {
    AsyncWebServerResponse* res = request->beginResponse(302, "text/html", "<a href=\"" + where + "\">PixelDrift</a>");
    res->addHeader("Location", where);
    res->addHeader("Cache-Control", "no-store");
    request->send(res);
}

// True for a Host header that is an address (192.168.4.1), not a name.
bool hostIsAddress(const String& host) {
    for (size_t i = 0; i < host.length(); i++) {
        const char c = host[i];
        if (c != '.' && c != ':' && (c < '0' || c > '9')) return false;
    }
    return true;
}

// As the ExpressLRS page does: a request for a name rather than the board's address (a phone's
// or laptop's internet check, or any web page, since every name leads here) goes to
// http://192.168.4.1/. Returns true if it redirected.
bool captiveRedirect(AsyncWebServerRequest* request) {
    if (hostIsAddress(request->host())) return false;
    redirectTo(request, "http://" + WiFi.softAPIP().toString() + "/");
    return true;
}

void handleNotFound(AsyncWebServerRequest* request) {
    if (captiveRedirect(request)) return;
    if (request->url().startsWith("/api/")) {
        request->send(404, "application/json", "{\"ok\":false,\"error\":\"not found\"}");
        return;
    }
    // An old bookmark (/welcome) or a typo: go to the welcome page
    redirectTo(request, "/");
}

// POST /api/drive: load a profile (if one is named), then save and go to driving. See the API notes.
void handleDrive(AsyncWebServerRequest* request, JsonVariant& json) {
    const char* name = json["profile"];
    if (name != nullptr && *name != '\0') {
        {
            Locked l;
            profileScratch = latest();
        }
        const char* error = profileLoad(name, profileScratch);
        if (error != nullptr) {
            JsonDocument doc;
            doc["ok"] = false;
            doc["error"] = error;
            sendJson(request, 400, doc);
            return;
        }
        Locked l;
        pending = profileScratch;
        havePending = true;
    }
    bool reboot;
    {
        Locked l;
        reboot = configNeedsReboot(bootConfig, latest());
    }
    actionAtMs = millis() + ACTION_DELAY_MS;
    action = ACTION_DRIVE;
    JsonDocument doc;
    doc["ok"] = true;
    doc["reboot"] = reboot;
    sendJson(request, 200, doc);
}

void sendPage(AsyncWebServerRequest* request, const uint8_t* gz, size_t len) {
    AsyncWebServerResponse* res = request->beginResponse(200, "text/html", gz, len);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-cache");
    request->send(res);
}

void handleIndex(AsyncWebServerRequest* request) { sendPage(request, UI_INDEX_HTML_GZ, UI_INDEX_HTML_GZ_LEN); }
void handleWelcome(AsyncWebServerRequest* request) {
    if (captiveRedirect(request)) return;   // e.g. http://captive.apple.com/
    sendPage(request, UI_WELCOME_HTML_GZ, UI_WELCOME_HTML_GZ_LEN);
}

// The manifest and icons. Unlike the pages, these don't redirect a request for a name: any phone
// asking for them has the page open already. The icons rarely change, so the phone may keep
// them for a day.
void sendAppFile(AsyncWebServerRequest* request, const char* type, const uint8_t* data, size_t len,
                 bool gzipped) {
    AsyncWebServerResponse* res = request->beginResponse(200, type, data, len);
    if (gzipped) res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", gzipped ? "no-cache" : "max-age=86400");
    request->send(res);
}

void handleManifest(AsyncWebServerRequest* request) {
    sendAppFile(request, "application/manifest+json", UI_MANIFEST_GZ, UI_MANIFEST_GZ_LEN, true);
}
void handleIcon192(AsyncWebServerRequest* request) {
    sendAppFile(request, "image/png", UI_ICON_192_PNG, UI_ICON_192_PNG_LEN, false);
}
void handleIcon512(AsyncWebServerRequest* request) {
    sendAppFile(request, "image/png", UI_ICON_512_PNG, UI_ICON_512_PNG_LEN, false);
}
void handleAppleIcon(AsyncWebServerRequest* request) {
    sendAppFile(request, "image/png", UI_APPLE_TOUCH_ICON_PNG, UI_APPLE_TOUCH_ICON_PNG_LEN, false);
}
void handleFavicon(AsyncWebServerRequest* request) {
    sendAppFile(request, "image/x-icon", UI_FAVICON_ICO, UI_FAVICON_ICO_LEN, false);   // 16, 32 and 48 px
}

// Refuses a request sent in chunks, whose length isn't known up front. Browsers, curl and
// tools/ota_upload.py all give a length. ESPAsyncWebServer 3.12.1 can write past the end of its
// buffer when a chunked request's X-Expected-Entity-Length is smaller than its body. Added before
// the API's handlers, so it's asked first.
class ChunkedRefuser : public AsyncWebHandler {
public:
    bool canHandle(AsyncWebServerRequest* request) const override { return request->hasHeader("Transfer-Encoding"); }
    void handleRequest(AsyncWebServerRequest* request) override { sendError(request, 411, "Send the request with its length"); }
};

// The DNS server: answers the car's own names and the phones' internet checks, and nothing else
// (see dns_reply.h). Replies are built on AsyncUDP's task; apSsid doesn't change while it runs.
void startDns() {
    dns.onPacket([](AsyncUDPPacket& packet) {
        uint8_t reply[DNS_REPLY_MAX];
        const uint8_t ip[4] = {AP_IP[0], AP_IP[1], AP_IP[2], AP_IP[3]};
        const size_t len = dnsBuildReply(packet.data(), packet.length(), reply, sizeof reply, ip, apSsid);
        if (len > 0) packet.write(reply, len);
    });
    if (!dns.listen(DNS_PORT_NUMBER)) logOut->println("[wifi] couldn't start the DNS server");
}

// Start watching the BOOT button: called when Wi-Fi turns off, never at power-up. The chip
// reads its boot mode from this pin at reset only, so using it as an input afterwards is safe.
void watchWifiButton() {
    if (wifiButtonPin == PIN_NONE) return;
    pinMode(wifiButtonPin, INPUT_PULLUP);
    wifiButtonDown = true;
    wifiButtonArmed = false;
    wifiButtonChangedMs = millis();
}

// True once for each press of the BOOT button, after it has been seen up. Only called while
// Wi-Fi is off.
bool wifiButtonPressed(uint32_t now) {
    if (wifiButtonPin == PIN_NONE) return false;
    const bool down = digitalRead(wifiButtonPin) == LOW;
    if (down != wifiButtonDown) {
        wifiButtonDown = down;
        wifiButtonChangedMs = now;
        return false;
    }
    if (now - wifiButtonChangedMs < WIFI_BUTTON_MS) return false;
    if (!down) {
        wifiButtonArmed = true;
        return false;
    }
    if (!wifiButtonArmed) return false;
    wifiButtonArmed = false;
    return true;
}

void wifiOff(const char* why) {
    server.end();   // pages still on /api/live are dropped by the TCP library (see sendLive)
    dns.close();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    otaAbort();   // an upload can't finish without Wi-Fi
    updateOwner = nullptr;
    wifiState = WIFI_STATE_OFF;
    stations = 0;
    previewLights = false;
    identifyWhich = IDENTIFY_NONE;
    previewColour = NO_COLOUR;
    orderTestOutput = NO_OUTPUT;
    previewUg = NUM_UG_FX;
    watchWifiButton();
    logOut->printf("[wifi] %s, Wi-Fi off%s\n", why, wifiButtonPin != PIN_NONE ? " (press BOOT to turn it back on)" : "");
}

// Copy a change from the page into `config`. Returns true if there was one.
bool applyPending() {
    Locked l;
    if (!havePending) return false;
    config = pending;
    havePending = false;
    saveDue = true;
    saveFailed = false;   // a new change gets a normal try
    lastChangeMs = millis();
    return true;
}

void saveNow() {
    bool ok;
    {
        Locked l;   // configSave() tidies `config` in place before writing it
        ok = configSave();
        saveDue = saveFailed = !ok;   // keep trying, and the page says "Not saved" meanwhile
        lastChangeMs = millis();
    }
    logOut->println(ok ? "[web] saved config.json" : "[web] couldn't save config.json");
}

void runAction(uint8_t a) {
    if (saveDue && a != ACTION_RESET) saveNow();
    switch (a) {
    case ACTION_EXIT:
        wifiOff("Done pressed on the page");
        break;
    case ACTION_DRIVE:
        // The page has applied and saved by now. Settings that only work after a reboot (LED
        // pins and counts, lamps, the receiver) get one, and it starts with Wi-Fi off.
        if (configNeedsReboot(bootConfig, config)) {
            logOut->println("[web] driving: restarting to use the new settings");
            driveAfterRestart = DRIVE_MAGIC;
            delay(100);
            ESP.restart();
        }
        wifiOff("driving");
        break;
    case ACTION_ROLLBACK:
        if (!otaRollBack()) {
            logOut->println("[web] couldn't go back to the other firmware");
            break;
        }
        logOut->println("[web] rebooting into the other firmware");
        delay(100);
        ESP.restart();
        break;
    case ACTION_REBOOT:
        logOut->println("[web] rebooting");
        delay(100);
        ESP.restart();
        break;
    case ACTION_RESET:
        logOut->println("[web] factory reset, rebooting");
        {
            Locked l;
            configFactoryReset();
            saveDue = false;
        }
        delay(100);
        ESP.restart();
        break;
    default:
        break;
    }
}

// Opens the access point and starts the web and DNS servers, with the join window from
// config.json. At power-up, and when the BOOT button is pressed while Wi-Fi is off.
bool startWifi(const char* why) {
    // Always "PixelDrift-" + the end set on the Setup page, or the chip's own 4 hex digits
    snprintf(apSsid, sizeof apSsid, WIFI_SSID_PREFIX "%s", config.wifi.suffix[0] != '\0' ? config.wifi.suffix : chipSuffix);
    const bool open = config.wifi.password[0] == '\0';

    WiFi.mode(WIFI_AP);
    // The board is the gateway and the DNS server in the DHCP reply (see AP_IP)
    if (!WiFi.softAPConfig(AP_IP, AP_IP, AP_SUBNET, NO_ADDRESS, AP_IP)) {
        logOut->println("[wifi] couldn't set the access point's address, using the default");
    }
    if (!WiFi.softAP(apSsid, open ? nullptr : config.wifi.password)) {
        logOut->println("[wifi] couldn't start the access point");
        WiFi.mode(WIFI_OFF);
        watchWifiButton();   // so the button can try again
        return false;
    }
    WiFi.setTxPower(AP_TX_POWER);   // see AP_TX_POWER
    startDns();
    server.begin();   // the routes stay registered while the server is stopped (webBegin)

    action = ACTION_NONE;   // one that arrived as Wi-Fi went off last time (e.g. a restart) is long out of date
    const uint32_t now = millis();
    apStartMs = now;
    apWindowMs = uint32_t(config.wifi.apWindowS) * 1000;
    lastStationPollMs = now;
    stations = 0;
    liveBehindMs = 0;
    wifiState = WIFI_STATE_WINDOW;
    logOut->printf("[wifi] %s: access point \"%s\" (%s) at %s, channel %u, %.1f dBm, %u s to join\n", why, apSsid,
                   open ? "open" : "password", WiFi.softAPIP().toString().c_str(), unsigned(WiFi.channel()),
                   int(WiFi.getTxPower()) / 4.0f, config.wifi.apWindowS);
    return true;
}

}  // namespace

void webBegin(Print& log, WebStatusFiller status, uint8_t bootButtonPin) {
    logOut = &log;
    statusFiller = status;
    wifiButtonPin = bootButtonPin;
    lock = xSemaphoreCreateMutex();
    bootConfig = config;
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(chipSuffix, sizeof chipSuffix, "%02X%02X", mac[4], mac[5]);

    // The routes are registered once. server.begin() / end() start and stop the server as Wi-Fi
    // turns on and off (startWifi / wifiOff).
    server.on("/", HTTP_GET | HTTP_HEAD, handleWelcome);
    server.on("/settings", HTTP_GET | HTTP_HEAD, handleIndex);
    server.on("/manifest.webmanifest", HTTP_GET | HTTP_HEAD, handleManifest);
    server.on("/icon-192.png", HTTP_GET | HTTP_HEAD, handleIcon192);
    server.on("/favicon.ico", HTTP_GET | HTTP_HEAD, handleFavicon);
    server.on("/icon-512.png", HTTP_GET | HTTP_HEAD, handleIcon512);
    server.on("/apple-touch-icon.png", HTTP_GET | HTTP_HEAD, handleAppleIcon);
    server.on("/apple-touch-icon-precomposed.png", HTTP_GET | HTTP_HEAD, handleAppleIcon);
    server.addHandler(new ChunkedRefuser());
    server.on("/api/config", HTTP_GET, handleGetConfig);
    AsyncCallbackJsonWebHandler& post = server.on("/api/config", HTTP_POST, handlePostConfig);
    post.setMaxContentLength(MAX_POST_BYTES);
    server.on("/config.json", HTTP_GET, handleExport);
    server.on("/api/status", HTTP_GET, handleStatus);
    server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* r) { queueAction(r, ACTION_REBOOT); });
    server.on("/api/reset", HTTP_POST, [](AsyncWebServerRequest* r) { queueAction(r, ACTION_RESET); });
    server.on("/api/exit", HTTP_POST, [](AsyncWebServerRequest* r) { queueAction(r, ACTION_EXIT); });
    server.on("/api/preview", HTTP_POST, handlePreview);
    server.on("/api/identify", HTTP_POST, handleIdentify);
    server.on("/api/board", HTTP_GET, handleBoard);
    server.on("/api/profiles", HTTP_GET, handleGetProfiles);
    server.on("/api/profiles", HTTP_POST, handlePostProfiles);
    server.on("/api/drive", HTTP_POST, handleDrive);
    server.on("/api/update", HTTP_GET, handleGetUpdate);
    server.on("/api/update", HTTP_POST, handleUpdateDone, nullptr, handleUpdateBody);
    server.on("/api/restarts", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (fromAnotherSite(r)) return sendError(r, 403, OTHER_SITE_ERROR);
        clearUnexpectedRestarts();
        r->send(200, "application/json", "{\"ok\":true}");
    });
    server.on("/api/rollback", HTTP_POST, [](AsyncWebServerRequest* r) {
        if (!otaCanGoBack()) return sendError(r, 400, "There's no other firmware to go back to");
        queueAction(r, ACTION_ROLLBACK);
    });
    live.onConnect([](AsyncEventSourceClient* client) {
        client->client()->setAckTimeout(LIVE_STUCK_MS);   // drop just this page if it stops answering
        client->send("hello", nullptr, 0, LIVE_RETRY_MS);
    });
    server.addHandler(&live);
    // Internet checks, as the ExpressLRS page answers them (see AP_IP). Windows: its check goes to
    // logout.net, so Windows sees a sign-in network with no internet. Android's /generate_204,
    // Apple's /hotspot-detect.html and the rest reach handleNotFound and are redirected to
    // http://192.168.4.1/. The car's DNS no longer answers wpad or Firefox's check host (see
    // dns_reply.h), but if one arrives by address, wpad.dat gets a 404 and Firefox a plain 200.
    server.on("/connecttest.txt", HTTP_GET, [](AsyncWebServerRequest* r) { redirectTo(r, "http://logout.net"); });
    server.on("/wpad.dat", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(404); });
    server.on("/success.txt", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(200); });
    server.onNotFound(handleNotFound);

    if (driveAfterRestart == DRIVE_MAGIC) {
        driveAfterRestart = 0;
        watchWifiButton();
        logOut->printf("[wifi] restarted to drive with new settings, so Wi-Fi stays off until a power cycle%s\n",
                       wifiButtonPin != PIN_NONE ? " or the BOOT button" : "");
        return;
    }
    startWifi("power-up");
}

bool webLoop() {
    const uint32_t now = millis();
    if (wifiState == WIFI_STATE_OFF) {
        // The BOOT button turns Wi-Fi back on, as at power-up (join window, then config mode)
        if (wifiButtonPressed(now)) startWifi("BOOT button pressed");
        return false;
    }

    // Checked in config mode too, for the status LED (phone joined, or Wi-Fi on with nobody there)
    const bool polled = now - lastStationPollMs >= STATION_POLL_MS;
    if (polled) {
        lastStationPollMs = now;
        stations = WiFi.softAPgetStationNum();
    }
    if (wifiState == WIFI_STATE_WINDOW && polled) {
        if (stations > 0) {
            wifiState = WIFI_STATE_CONFIG;
            logOut->println("[wifi] phone joined, config mode (Wi-Fi stays on until Done or a power cycle)");
        } else if (now - apStartMs >= apWindowMs) {
            if (saveDue) saveNow();   // a brightness just set with the Steering dimmer: nothing saves it later
            wifiOff("nobody joined");
            return false;
        }
    }

    const bool changed = applyPending();
    if (changed) logOut->println("[web] settings changed");
    // millis() again, not `now`: applyPending() can set lastChangeMs a millisecond after `now`, and
    // then the difference wraps round to a huge number and every step of a slider would be saved
    if (saveDue && millis() - lastChangeMs >= (saveFailed ? SAVE_RETRY_MS : SAVE_DELAY_MS)) saveNow();

    const uint8_t a = action;
    if (a != ACTION_NONE && int32_t(now - actionAtMs) >= 0) {
        action = ACTION_NONE;
        runAction(a);
    }
    if (wifiState != WIFI_STATE_OFF && now - lastLiveMs >= LIVE_MS) {
        lastLiveMs = now;
        sendLive(now);
    }
    return changed;
}

bool webWifiOn() {
    return wifiState != WIFI_STATE_OFF;
}

bool webPreviewLights() {
    return previewLights;
}

bool webConfigMode() {
    return wifiState == WIFI_STATE_CONFIG;
}

uint8_t webStations() {
    return wifiState == WIFI_STATE_OFF ? 0 : stations;
}

bool webIdentify(uint16_t& lamp, bool& lit) {
    int16_t which = identifyWhich;
    if (which == IDENTIFY_NONE) return false;
    const int16_t current = identifyAt(millis(), &lit);
    if (current < 0) {
        identifyWhich.compare_exchange_strong(which, IDENTIFY_NONE);   // finished, unless the page just asked again
        return false;
    }
    lamp = uint16_t(current);
    return true;
}

bool webColourPreview(uint8_t& slot) {
    uint8_t current = previewColour;
    if (current == NO_COLOUR) return false;
    if (millis() - previewColourMs >= COLOUR_PREVIEW_MS) {
        previewColour.compare_exchange_strong(current, NO_COLOUR);   // the page stopped asking
        return false;
    }
    slot = current;
    return true;
}

bool webUnderglowPreview(uint8_t& fx) {
    uint8_t current = previewUg;
    if (current >= NUM_UG_FX) return false;
    if (millis() - previewUgMs >= COLOUR_PREVIEW_MS) {
        previewUg.compare_exchange_strong(current, NUM_UG_FX);   // the page stopped asking
        return false;
    }
    fx = current;
    return true;
}

void webSetUnderglowBrightness(uint8_t level) {
    {
        Locked l;
        if (config.underglow.brightness == level) return;
        config.underglow.brightness = level;
        if (havePending) pending.underglow.brightness = level;
        saveDue = true;
        lastChangeMs = millis();
    }
    if (wifiState == WIFI_STATE_OFF) saveNow();   // webLoop() doesn't run with Wi-Fi off
}

bool webOrderTest(uint8_t& output, uint8_t& rgb) {
    uint8_t current = orderTestOutput;
    if (current == NO_OUTPUT) return false;
    if (millis() - orderTestMs >= COLOUR_PREVIEW_MS) {
        orderTestOutput.compare_exchange_strong(current, NO_OUTPUT);   // the page stopped asking
        return false;
    }
    output = current;
    rgb = orderTestRgb;
    return true;
}

}  // namespace pixeldrift
