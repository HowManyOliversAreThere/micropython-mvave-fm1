// Cut: the 16 read-only factory songs (app/presets.c). User project slots,
// saving and loading are unaffected; loading a factory song reports
// "invalid" instead.
#include "instrument.h"

const char *groove_factory_name(unsigned index) {
    (void)index;
    return "";
}

int groove_factory_build(unsigned index, struct groove_project *p) {
    (void)index;
    (void)p;
    return GROOVE_PROJECT_INVALID;
}
