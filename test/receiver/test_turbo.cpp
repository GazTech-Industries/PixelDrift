// Setup > "Turbo above" goes from 1 to 100 %. Whatever it's set to, a car at rest isn't in turbo.
#include "receiver.h"

int main() {
    pixeldrift::configBegin(Terminal);
    boot();
    sbus(60, {992, 992});
    char what[60];
    for (int trigger : {1, 2, 3, 10, 50, 100}) {
        config.timings.turboTrigger = trigger;
        sbus(10, {992, 1792});
        snprintf(what, sizeof what, "turbo above %d %%: full throttle", trigger);
        CHECK(what, carState[THROTTLE] == TURBO);
        sbus(10, {992, 992});
        snprintf(what, sizeof what, "turbo above %d %%: back at rest", trigger);
        CHECK(what, carState[THROTTLE] == IDLING);
    }
    return done();
}
