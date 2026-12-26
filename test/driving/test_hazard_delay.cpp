// The hazard delay: any throttle stops the hazards, whatever the delay. The Setup page's shortest is 1 s,
// but config.json (an edited backup, or the API) takes 0.
#include "driving.h"

int main() {
    drivingDefaults();
    boot();
    char what[80];
    for (int ms : {0, 1, 1000, 30000}) {
        char json[60];
        snprintf(json, sizeof json, "{\"timings\":{\"hazardIdleMs\":%d}}", ms);
        pageChange(json);
        config.features.hazards = true;
        drive(3, MID, GO, SWITCH_ON);
        snprintf(what, sizeof what, "%d ms: none while driving", ms);
        CHECK(what, !hazardsActive && shows(LF_SIDE, pixeldrift::COL_SIDELIGHT));
        drive(ms / 1000.0f + 0.1f, MID, MID, SWITCH_ON);
        snprintf(what, sizeof what, "%d ms: on once stopped that long", ms);
        CHECK(what, hazardsActive);
        drive(0.1f, MID, MID, SWITCH_OFF);
        snprintf(what, sizeof what, "%d ms: off with the lights", ms);
        CHECK(what, !hazardsActive);
        config.features.hazards = false;
        drive(ms / 1000.0f + 0.1f, MID, MID, SWITCH_ON);
        snprintf(what, sizeof what, "%d ms: none with the feature off", ms);
        CHECK(what, !hazardsActive);
    }
    return done();
}
