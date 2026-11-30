// Cut: the ROM copy of the 128-voice DX7 factory bank (app/fm_factory.c).
//
// groove_fm_program() reads the four DX7 library banks in user Flash first
// and falls back to this bank only for a bank that was never saved. Write the
// factory voices into the library once (`tools/fm1.py voices --factory`, or
// the M-VAVE workbench's DX7 library page) and every program plays exactly as
// stock. Until then, unsaved banks play the standard DX7 INIT VOICE.
#include <string.h>
#include "fm_patch.h"

static FM1_DSP_DATA const uint8_t init_voice[128] = {
#define OP(level) 99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 7 << 3, 0, level, 1 << 1, 0
    OP(0), OP(0), OP(0), OP(0), OP(0), OP(99),   // operators 6..1; only op 1 sounds
#undef OP
    99, 99, 99, 99, 50, 50, 50, 50,              // pitch EG rates, levels
    0, 1 << 3,                                   // algorithm 1, feedback 0, key sync on
    35, 0, 0, 0, 1 | (3 << 4),                   // LFO speed/delay/PMD/AMD, sync + PMS 3
    24,                                          // transpose: middle C
    'I', 'N', 'I', 'T', ' ', 'V', 'O', 'I', 'C', 'E',
};

FM1_DSP_CODE const uint8_t *groove_fm_factory_raw(unsigned program) {
    (void)program;
    return init_voice;
}

FM1_DSP_CODE void groove_fm_factory(uint8_t p[156], unsigned program) {
    groove_fm_unpack(p, groove_fm_factory_raw(program));
}
