// The date this firmware was built, for "Build Ver x.x.x DD.MM.YYYY" on the pages and in
// GET /api/status ("buildDate"). tools/build_date.py writes include/build_date.h before every
// build and only changes it when the date changes, so only this small file recompiles.
#if __has_include("build_date.h")
    #include "build_date.h"
#else
    #define BUILD_DATE_TEXT __DATE__  // built without the PlatformIO script ("Nov 25 2026")
#endif

extern const char BUILD_DATE[] = BUILD_DATE_TEXT;
