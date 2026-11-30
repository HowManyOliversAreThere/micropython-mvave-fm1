// C panel: the base firmware's performance controls without the stock UI.
//
// Runs in the control task on every pass. While enabled it does what the
// stock screen.c does for live playing: the 27 keys play the selected track
// through the MIDI router (so Local Control, KEY OUT and track roles behave
// as stock), OCT-/OCT+ shift the octave, PLAY starts/stops the sequencer,
// encoder 0 (or SEQ/ARP) selects the track, and the master pot sets level.
// The master pot is always serviced, even when Python owns the panel.
//
// fm1.panel(False) hands keys, buttons and encoders to Python;
// fm1.panel_draw(False) hands the screen to Python.
#include <string.h>

#include "fm1.h"
#include "instrument.h"
#include "fm1_port.h"

enum { OCT_DOWN, OCT_UP, FX, SCL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC };
#define BUTTON(b) (1U << (b))
#define KEYS 27U
#define LED_KEY0 14U

enum { BLACK = 0x0000, WHITE = 0xffff, GREY = 0x7bef, AMBER = 0xfd20, CYAN = 0x07ff };

volatile uint8_t fm1_panel_enabled = 1;
volatile uint8_t fm1_panel_draws = 1;
volatile uint8_t fm1_panel_track;
volatile int8_t fm1_panel_octave;

static struct fm1_controls last;      // most recent hardware snapshot
static int16_t py_encoders[7];        // detents accumulated for Python
static uint8_t key_note[KEYS], key_track[KEYS];
static uint32_t prev_buttons;
static uint8_t dirty = 1;

static void post(uint8_t status, uint8_t a, uint8_t b, unsigned n) {
    const uint8_t m[3] = {status, a, b};
    (void)groove_midi_local(m, n);
}

static void release_all(void) {
    for (unsigned k = 0; k < KEYS; ++k) {
        if (key_note[k] != 0xff) {
            post((uint8_t)(0x80 + groove_midi_input_channel(key_track[k])), key_note[k], 0, 3);
            key_note[k] = 0xff;
            fm1_led_set(LED_KEY0 + k, 0);
        }
    }
}

static void select_track(int delta) {
    int t = (int)fm1_panel_track + delta;
    t = t < 0 ? 0 : t > GROOVE_TRACKS - 1 ? GROOVE_TRACKS - 1 : t;
    if (t != fm1_panel_track) {
        fm1_panel_track = (uint8_t)t;
        dirty = 1;
    }
}

#ifndef FM1_STATUS_SCREEN
#define FM1_STATUS_SCREEN (1)
#endif

static void draw_status(void) {
    #if FM1_STATUS_SCREEN
    static const char *const sources[GROOVE_SOURCES] = {"DX7", "303", "808", "PSG", "PLUCK", "SAMPLE"};
    struct groove_view view = {0};
    groove_get_view(fm1_panel_track, 0, &view);
    fm1_screen_fill(0, 0, FM1_SCREEN_WIDTH, FM1_SCREEN_HEIGHT, BLACK);
    fm1_text(12, 12, "MICROPYTHON", 11, AMBER, BLACK, 3);
    char line[16] = "TRACK 1";
    line[6] = (char)('1' + fm1_panel_track);
    fm1_text(12, 60, line, 7, WHITE, BLACK, 3);
    unsigned type = groove_source_type(fm1_panel_track);
    const char *name = type < GROOVE_SOURCES ? sources[type] : "?";
    fm1_text(12, 96, name, strlen(name), CYAN, BLACK, 3);
    memcpy(line, "OCT +0", 7);
    line[4] = fm1_panel_octave < 0 ? '-' : '+';
    line[5] = (char)('0' + (fm1_panel_octave < 0 ? -fm1_panel_octave : fm1_panel_octave));
    fm1_text(12, 132, line, 6, WHITE, BLACK, 2);
    unsigned bpm = view.tempo;
    memcpy(line, "BPM 000", 8);
    line[4] = (char)('0' + bpm / 100 % 10);
    line[5] = (char)('0' + bpm / 10 % 10);
    line[6] = (char)('0' + bpm % 10);
    fm1_text(12, 156, line, 7, WHITE, BLACK, 2);
    fm1_text(12, 180, view.playing ? "PLAYING" : "STOPPED", 7, view.playing ? AMBER : GREY, BLACK, 2);
    fm1_text(12, 216, "REPL: SYSEX 7D MP", 17, GREY, BLACK, 1);
    #else
    fm1_screen_fill(0, 0, FM1_SCREEN_WIDTH, FM1_SCREEN_HEIGHT, BLACK);
    #endif
}

void fm1_panel_init(void) {
    memset(key_note, 0xff, sizeof key_note);
    fm1_controls_init();
    for (unsigned key = 0; key < 41; ++key) {
        fm1_led_set(key, 0);
    }
    fm1_screen_init();
    dirty = 1;
}

void fm1_panel_controls(struct fm1_controls *out) {
    *out = last;
    memcpy(out->encoders, py_encoders, sizeof py_encoders);
    memset(py_encoders, 0, sizeof py_encoders);
}

void fm1_panel_poll(void) {
    struct fm1_controls c;
    fm1_controls_read(&c);
    last = c;
    (void)groove_master_update(c.knob);

    if (!fm1_panel_enabled) {
        release_all();
        for (unsigned i = 0; i < 7; ++i) {
            py_encoders[i] += c.encoders[i];
        }
        prev_buttons = c.buttons;
        return;
    }

    uint32_t down = c.buttons & ~prev_buttons;
    prev_buttons = c.buttons;
    if (down & BUTTON(OCT_DOWN) && fm1_panel_octave > -3) {
        --fm1_panel_octave;
        dirty = 1;
    }
    if (down & BUTTON(OCT_UP) && fm1_panel_octave < 3) {
        ++fm1_panel_octave;
        dirty = 1;
    }
    if (down & BUTTON(SEQ)) {
        select_track(-1);
    }
    if (down & BUTTON(ARP)) {
        select_track(1);
    }
    if (c.encoders[0]) {
        select_track(c.encoders[0]);
    }
    if (down & BUTTON(PLAY)) {
        struct groove_view view = {0};
        groove_get_view(fm1_panel_track, 0, &view);
        post(view.playing ? 0xfc : 0xfa, 0, 0, 1);
        dirty = 1;
    }

    unsigned track = fm1_panel_track;
    for (unsigned k = 0; k < KEYS; ++k) {
        unsigned held = (c.keys >> k) & 1U;
        unsigned note = groove_key_note(track, k, fm1_panel_octave);
        if (key_note[k] != 0xff && (!held || key_track[k] != track || key_note[k] != note)) {
            post((uint8_t)(0x80 + groove_midi_input_channel(key_track[k])), key_note[k], 0, 3);
            key_note[k] = 0xff;
            fm1_led_set(LED_KEY0 + k, 0);
        }
        if (held && note < 128 && key_note[k] == 0xff) {
            post((uint8_t)(0x90 + groove_midi_input_channel(track)), (uint8_t)note, 100, 3);
            key_note[k] = (uint8_t)note;
            key_track[k] = (uint8_t)track;
            fm1_led_set(LED_KEY0 + k, 1);
        }
    }

    if (fm1_panel_draws && dirty) {
        dirty = 0;
        draw_status();
    }
}
