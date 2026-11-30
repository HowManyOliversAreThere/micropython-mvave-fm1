// Python modules for the FM-1:
//
//   fm1    hardware: screen, controls, LEDs, MIDI out, panel ownership, stats
//   synth  the stock instrument (libfm1_engine.a + official app units):
//          notes, transport, tempo, tracks, sources, sequencer, arp, projects
//
// SDK and instrument calls are "control task only", so every function packs
// its arguments into an op and runs it in the control task (fm1_ctl_call).
// One dispatcher keeps flash use down: each Python function is a thin wrapper.
#include <string.h>

#include "py/runtime.h"
#include "py/objstr.h"

#include "fm1.h"
#include "fm1_engine_control.h"
#include "instrument.h"
#include "fm1_port.h"

#ifndef FM1_STATUS_SCREEN
#define FM1_STATUS_SCREEN (1)
#endif

enum {
    // fm1
    OP_FILL, OP_TEXT, OP_BLIT, OP_CONTROLS, OP_LED, OP_MIDI_SEND, OP_STATS, OP_BLE,
    // synth
    OP_LOCAL, OP_VIEW, OP_TEMPO_SET, OP_SOURCE, OP_STEP, OP_LENGTH, OP_ARP,
    OP_MIX, OP_LOAD, OP_SAVE, OP_FACTORY, OP_CONTROL_EDIT, OP_KEY_NOTE, OP_CHANNEL,
};

typedef struct {
    uint8_t op;
    int32_t a[5];
    const void *p;
    size_t n;
    int32_t ret;
    union {
        struct fm1_controls controls;
        struct groove_view view;
        struct fm1_engine_stats stats;
        struct fm1_ble_status ble;
        struct fm1_ble_device device;
        struct fm1_bluetooth_status bt;
    } out;
} op_t;

static void dispatch(void *arg) {
    op_t *o = arg;
    int32_t *a = o->a;
    int r = 0;
    switch (o->op) {
        case OP_FILL:
            fm1_screen_fill(a[0], a[1], a[2], a[3], (uint16_t)a[4]);
            break;
        #if FM1_STATUS_SCREEN
        case OP_TEXT:
            fm1_text(a[0], a[1], o->p, o->n, (uint16_t)a[2], (uint16_t)a[3], a[4]);
            break;
        #endif
        case OP_BLIT:
            r = fm1_screen_blit(a[0], a[1], a[2], a[3], o->p, o->n);
            break;
        case OP_CONTROLS:
            fm1_panel_controls(&o->out.controls);
            break;
        case OP_LED:
            fm1_led_set(a[0], a[1]);
            break;
        case OP_MIDI_SEND:
            r = a[0] < 0 ? fm1_midi_send(o->p, o->n) : fm1_midi_send_port(a[0], o->p, o->n);
            break;
        case OP_STATS:
            fm1_engine_stats_read(&o->out.stats);
            break;
        case OP_BLE:
            switch (a[0]) {
                case 0: fm1_ble_get_status(&o->out.ble); break;
                case 1: r = fm1_ble_scan(); break;
                case 2: r = fm1_ble_connect(a[1]); break;
                case 3: r = fm1_ble_disconnect(); break;
                case 4: r = fm1_ble_get_device(a[1], &o->out.device); break;
                case 5: fm1_bluetooth_get_status(&o->out.bt); break;
                case 6: r = fm1_ble_set_role(a[1]); break;
            }
            break;
        case OP_LOCAL:
            r = groove_midi_local(o->p, o->n);
            break;
        case OP_VIEW:
            groove_get_view(a[0], a[1], &o->out.view);
            break;
        case OP_TEMPO_SET: {
            struct groove_view v = {0};
            groove_get_view(0, 0, &v);
            groove_tempo_edit(a[0] - (int)v.tempo);
            groove_get_view(0, 0, &v);
            r = v.tempo;
            break;
        }
        case OP_SOURCE:
            r = a[1] < 0 ? (int)groove_source_type(a[0]) : groove_source_set(a[0], a[1]);
            break;
        case OP_STEP:
            groove_sequence_edit(a[0], a[1], a[2], a[3]);
            break;
        case OP_LENGTH:
            if (a[1] > 0) {
                groove_sequence_length_set(a[0], a[1]);
            }
            r = groove_sequence_length(a[0]);
            break;
        case OP_ARP:
            if (a[1] >= 0) {
                groove_arp_set(a[0], a[1]);
            }
            r = groove_arp_enabled(a[0]);
            break;
        case OP_MIX:
            groove_mix_toggle(a[0], a[1]);
            break;
        case OP_LOAD:
            r = groove_project_load_slot(a[0]);
            break;
        case OP_SAVE:
            r = groove_project_save_slot(a[0]);
            break;
        case OP_FACTORY:
            r = groove_factory_load(a[0]);
            break;
        case OP_CONTROL_EDIT:
            groove_control_edit(a[0], a[1], a[2], a[3]);
            break;
        case OP_KEY_NOTE:
            r = groove_key_note(a[0], a[1], a[2]);
            break;
        case OP_CHANNEL:
            r = groove_midi_input_channel(a[0]);
            break;
    }
    o->ret = r;
}

static int run(op_t *o) {
    fm1_ctl_call(dispatch, o);
    return o->ret;
}

static int run_ints(unsigned op, size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = (uint8_t)op};
    for (size_t i = 0; i < n_args && i < 5; ++i) {
        o.a[i] = mp_obj_get_int(args[i]);
    }
    return run(&o);
}

static mp_int_t track_arg(mp_obj_t obj) {
    mp_int_t t = obj == mp_const_none ? fm1_panel_track : mp_obj_get_int(obj);
    if (t < 0 || t >= GROOVE_TRACKS) {
        mp_raise_ValueError(MP_ERROR_TEXT("track"));
    }
    return t;
}

static mp_obj_t check(int r) {
    if (r < 0) {
        mp_raise_OSError(-r);
    }
    return MP_OBJ_NEW_SMALL_INT(r);
}

// ================================ fm1 ======================================

// fill(x, y, w, h, color)
static mp_obj_t fm1_fill(size_t n_args, const mp_obj_t *args) {
    run_ints(OP_FILL, n_args, args);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_fill_obj, 5, 5, fm1_fill);

#if FM1_STATUS_SCREEN
// text(x, y, str, fg=0xffff, bg=0, scale=1)
static mp_obj_t fm1_text_(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_TEXT, .a = {mp_obj_get_int(args[0]), mp_obj_get_int(args[1]), 0xffff, 0, 1}};
    o.p = mp_obj_str_get_data(args[2], &o.n);
    for (size_t i = 3; i < n_args; ++i) {
        o.a[i - 1] = mp_obj_get_int(args[i]);
    }
    run(&o);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_text_obj, 3, 6, fm1_text_);
#endif

// blit(x, y, w, h, buf): buf holds w*h native-endian RGB565 pixels.
static mp_obj_t fm1_blit(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(args[4], &buf, MP_BUFFER_READ);
    op_t o = {.op = OP_BLIT, .p = buf.buf, .n = buf.len / 2};
    for (size_t i = 0; i < 4; ++i) {
        o.a[i] = mp_obj_get_int(args[i]);
    }
    return check(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_blit_obj, 5, 5, fm1_blit);

// controls() -> (keys, buttons, (enc0..enc6), knob, battery)
// Encoder values are detents since the last call (only while panel(False)).
static mp_obj_t fm1_controls(void) {
    op_t o = {.op = OP_CONTROLS};
    run(&o);
    struct fm1_controls *c = &o.out.controls;
    mp_obj_t enc[7];
    for (size_t i = 0; i < 7; ++i) {
        enc[i] = MP_OBJ_NEW_SMALL_INT(c->encoders[i]);
    }
    mp_obj_t t[5] = {
        mp_obj_new_int_from_uint(c->keys), MP_OBJ_NEW_SMALL_INT(c->buttons),
        mp_obj_new_tuple(7, enc), MP_OBJ_NEW_SMALL_INT(c->knob), MP_OBJ_NEW_SMALL_INT(c->battery),
    };
    return mp_obj_new_tuple(5, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(fm1_controls_obj, fm1_controls);

// led(n, on): 0..13 buttons, 14..40 note keys.
static mp_obj_t fm1_led(mp_obj_t n, mp_obj_t on) {
    mp_obj_t args[2] = {n, mp_obj_new_bool(mp_obj_is_true(on))};
    run_ints(OP_LED, 2, args);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(fm1_led_obj, fm1_led);

static mp_obj_t flag(volatile uint8_t *f, size_t n_args, const mp_obj_t *args) {
    if (n_args) {
        *f = mp_obj_is_true(args[0]);
    }
    return mp_obj_new_bool(*f);
}

// panel([on]): C panel plays keys/buttons/encoders. False hands them to Python.
static mp_obj_t fm1_panel(size_t n_args, const mp_obj_t *args) {
    return flag(&fm1_panel_enabled, n_args, args);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_panel_obj, 0, 1, fm1_panel);

// panel_draw([on]): C status screen. False hands the LCD to Python.
static mp_obj_t fm1_panel_draw(size_t n_args, const mp_obj_t *args) {
    return flag(&fm1_panel_draws, n_args, args);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_panel_draw_obj, 0, 1, fm1_panel_draw);

// midi_send(buf[, port]): raw MIDI out. port: DIN=0, USB=1, BLE=2, default all.
static mp_obj_t fm1_midi_send_(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(args[0], &buf, MP_BUFFER_READ);
    op_t o = {.op = OP_MIDI_SEND, .p = buf.buf, .n = buf.len, .a = {n_args > 1 ? mp_obj_get_int(args[1]) : -1}};
    return check(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_midi_send_obj, 1, 2, fm1_midi_send_);

// stats() -> (blocks submitted, completed, underruns, midi dropped)
static mp_obj_t fm1_stats(void) {
    op_t o = {.op = OP_STATS};
    run(&o);
    struct fm1_engine_stats *s = &o.out.stats;
    mp_obj_t t[4] = {
        mp_obj_new_int_from_uint(s->submitted), mp_obj_new_int_from_uint(s->completed),
        mp_obj_new_int_from_uint(s->underruns), mp_obj_new_int_from_uint(s->midi_dropped),
    };
    return mp_obj_new_tuple(4, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(fm1_stats_obj, fm1_stats);

static mp_obj_t bytes_tuple(const uint8_t *b, size_t n) {
    mp_obj_t t[6];
    for (size_t i = 0; i < n; ++i) {
        t[i] = MP_OBJ_NEW_SMALL_INT(b[i]);
    }
    return mp_obj_new_tuple(n, t);
}

// ble(cmd=0, arg=0): Bluetooth, as the stock BLUETOOTH page.
//   0 status -> (role, state, devices, error, pending)
//   1 scan   2 connect(index)   3 disconnect   6 set_role(0 peripheral, 1 central)
//   4 device(index) -> (name, rssi, advertises_midi)
//   5 classic audio/MIDI status -> (features, ready, audio_connected, playing)
// Commands return 0 queued, -1 invalid, -2 busy, -3 not ready.
static mp_obj_t fm1_ble(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_BLE};
    for (size_t i = 0; i < n_args; ++i) {
        o.a[i] = mp_obj_get_int(args[i]);
    }
    int r = run(&o);
    if (o.a[0] == 0) {
        return bytes_tuple(&o.out.ble.role, 5);
    }
    if (o.a[0] == 5) {
        return bytes_tuple(&o.out.bt.features, 4);
    }
    if (o.a[0] == 4 && r == 0) {
        mp_obj_t t[3] = {mp_obj_new_str(o.out.device.name, strlen(o.out.device.name)),
            MP_OBJ_NEW_SMALL_INT(o.out.device.rssi), MP_OBJ_NEW_SMALL_INT(o.out.device.midi)};
        return mp_obj_new_tuple(3, t);
    }
    return MP_OBJ_NEW_SMALL_INT(r);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_ble_obj, 0, 2, fm1_ble);

static mp_obj_t fm1_millis_(void) {
    return mp_obj_new_int_from_uint(fm1_millis());
}
static MP_DEFINE_CONST_FUN_OBJ_0(fm1_millis_obj, fm1_millis_);

static const mp_rom_map_elem_t fm1_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_fm1) },
    { MP_ROM_QSTR(MP_QSTR_fill), MP_ROM_PTR(&fm1_fill_obj) },
    #if FM1_STATUS_SCREEN
    { MP_ROM_QSTR(MP_QSTR_text), MP_ROM_PTR(&fm1_text_obj) },
    #endif
    { MP_ROM_QSTR(MP_QSTR_blit), MP_ROM_PTR(&fm1_blit_obj) },
    { MP_ROM_QSTR(MP_QSTR_controls), MP_ROM_PTR(&fm1_controls_obj) },
    { MP_ROM_QSTR(MP_QSTR_led), MP_ROM_PTR(&fm1_led_obj) },
    { MP_ROM_QSTR(MP_QSTR_panel), MP_ROM_PTR(&fm1_panel_obj) },
    { MP_ROM_QSTR(MP_QSTR_panel_draw), MP_ROM_PTR(&fm1_panel_draw_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi_send), MP_ROM_PTR(&fm1_midi_send_obj) },
    { MP_ROM_QSTR(MP_QSTR_stats), MP_ROM_PTR(&fm1_stats_obj) },
    { MP_ROM_QSTR(MP_QSTR_millis), MP_ROM_PTR(&fm1_millis_obj) },
    { MP_ROM_QSTR(MP_QSTR_ble), MP_ROM_PTR(&fm1_ble_obj) },
    #if FM1_FS_BYTES
    { MP_ROM_QSTR(MP_QSTR_Flash), MP_ROM_PTR(&fm1_flash_type) },
    #endif
    { MP_ROM_QSTR(MP_QSTR_WIDTH), MP_ROM_INT(FM1_SCREEN_WIDTH) },
    { MP_ROM_QSTR(MP_QSTR_HEIGHT), MP_ROM_INT(FM1_SCREEN_HEIGHT) },
    { MP_ROM_QSTR(MP_QSTR_DIN), MP_ROM_INT(FM1_MIDI_DIN) },
    { MP_ROM_QSTR(MP_QSTR_USB), MP_ROM_INT(FM1_MIDI_USB) },
    { MP_ROM_QSTR(MP_QSTR_BLE), MP_ROM_INT(FM1_MIDI_BLE) },
};
static MP_DEFINE_CONST_DICT(fm1_globals, fm1_globals_table);

const mp_obj_module_t fm1_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&fm1_globals,
};
MP_REGISTER_MODULE(MP_QSTR_fm1, fm1_module);

// =============================== synth =====================================

static mp_obj_t local(uint8_t status, uint8_t a, uint8_t b, size_t n) {
    const uint8_t m[3] = {status, a, b};
    op_t o = {.op = OP_LOCAL, .p = m, .n = n};
    return check(run(&o));
}

static uint8_t channel(mp_int_t track) {
    op_t o = {.op = OP_CHANNEL, .a = {track}};
    return (uint8_t)run(&o);
}

// note(note, velocity=100, track=None): note on (velocity 0 = off) through the
// MIDI router on the track's input channel, like a key press.
static mp_obj_t synth_note(size_t n_args, const mp_obj_t *args) {
    mp_int_t vel = n_args > 1 ? mp_obj_get_int(args[1]) : 100;
    mp_int_t track = track_arg(n_args > 2 ? args[2] : mp_const_none);
    return local((uint8_t)((vel ? 0x90 : 0x80) | channel(track)), mp_obj_get_int(args[0]) & 0x7f, vel & 0x7f, 3);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_note_obj, 1, 3, synth_note);

// midi(buf): one complete short message into the instrument (router input).
static mp_obj_t synth_midi(mp_obj_t buf_in) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(buf_in, &buf, MP_BUFFER_READ);
    op_t o = {.op = OP_LOCAL, .p = buf.buf, .n = buf.len};
    return check(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_midi_obj, synth_midi);

static mp_obj_t synth_play(void) {
    return local(0xfa, 0, 0, 1);
}
static MP_DEFINE_CONST_FUN_OBJ_0(synth_play_obj, synth_play);

static mp_obj_t synth_stop(void) {
    return local(0xfc, 0, 0, 1);
}
static MP_DEFINE_CONST_FUN_OBJ_0(synth_stop_obj, synth_stop);

// view(track=None, step=0) -> (type, program, volume, playing, play_step,
//   muted, solo, length, tempo, step_note, step_velocity)
static mp_obj_t synth_view(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_VIEW, .a = {track_arg(n_args ? args[0] : mp_const_none), n_args > 1 ? mp_obj_get_int(args[1]) : 0}};
    run(&o);
    struct groove_view *v = &o.out.view;
    const uint32_t f[11] = {v->type, v->program, v->volume, v->playing, v->play_step, v->muted,
                            v->solo, v->sequence_length, v->tempo, v->step.note, v->step.velocity};
    mp_obj_t t[11];
    for (size_t i = 0; i < 11; ++i) {
        t[i] = MP_OBJ_NEW_SMALL_INT(f[i]);
    }
    return mp_obj_new_tuple(11, t);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_view_obj, 0, 2, synth_view);

// tempo([bpm]) -> bpm
static mp_obj_t synth_tempo(size_t n_args, const mp_obj_t *args) {
    if (!n_args) {
        op_t o = {.op = OP_VIEW};
        run(&o);
        return MP_OBJ_NEW_SMALL_INT(o.out.view.tempo);
    }
    return MP_OBJ_NEW_SMALL_INT(run_ints(OP_TEMPO_SET, 1, args));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_tempo_obj, 0, 1, synth_tempo);

// track([n]) -> n: the track the C panel's keys play.
static mp_obj_t synth_track(size_t n_args, const mp_obj_t *args) {
    if (n_args) {
        fm1_panel_track = (uint8_t)track_arg(args[0]);
    }
    return MP_OBJ_NEW_SMALL_INT(fm1_panel_track);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_track_obj, 0, 1, synth_track);

// octave([n]) -> n: keyboard octave shift, -3..3.
static mp_obj_t synth_octave(size_t n_args, const mp_obj_t *args) {
    if (n_args) {
        mp_int_t o = mp_obj_get_int(args[0]);
        fm1_panel_octave = (int8_t)(o < -3 ? -3 : o > 3 ? 3 : o);
    }
    return MP_OBJ_NEW_SMALL_INT(fm1_panel_octave);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_octave_obj, 0, 1, synth_octave);

// source(track[, type]) -> type: DX7, B303, D808, PSG, PLUCK, SAMPLE.
static mp_obj_t synth_source(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_SOURCE, .a = {track_arg(args[0]), n_args > 1 ? mp_obj_get_int(args[1]) : -1}};
    return check(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_source_obj, 1, 2, synth_source);

// step(track, step, note, velocity): write a sequencer cell (velocity 0 clears).
static mp_obj_t synth_step(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_STEP, .a = {track_arg(args[0]), mp_obj_get_int(args[1]), mp_obj_get_int(args[2]), mp_obj_get_int(args[3])}};
    if (o.a[1] < 0 || o.a[1] >= GROOVE_STEPS) {
        mp_raise_ValueError(MP_ERROR_TEXT("step"));
    }
    run(&o);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_step_obj, 4, 4, synth_step);

// length(track[, steps]) -> steps (16, 32, 48 or 64)
static mp_obj_t synth_length(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_LENGTH, .a = {track_arg(args[0]), n_args > 1 ? mp_obj_get_int(args[1]) : 0}};
    return check(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_length_obj, 1, 2, synth_length);

// arp(track[, on]) -> on
static mp_obj_t synth_arp(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_ARP, .a = {track_arg(args[0]), n_args > 1 ? mp_obj_is_true(args[1]) : -1}};
    return mp_obj_new_bool(run(&o));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_arp_obj, 1, 2, synth_arp);

// mute(track) / solo(track): toggle, as the stock mixer buttons do.
static mp_obj_t synth_mute(mp_obj_t track) {
    op_t o = {.op = OP_MIX, .a = {track_arg(track), 0}};
    run(&o);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_mute_obj, synth_mute);

static mp_obj_t synth_solo(mp_obj_t track) {
    op_t o = {.op = OP_MIX, .a = {track_arg(track), 1}};
    run(&o);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_solo_obj, synth_solo);

// edit(track, program=0, volume=0, cutoff=0): relative steps, like the knobs.
static mp_obj_t synth_edit(size_t n_args, const mp_obj_t *args) {
    op_t o = {.op = OP_CONTROL_EDIT, .a = {track_arg(args[0])}};
    for (size_t i = 1; i < n_args; ++i) {
        o.a[i] = mp_obj_get_int(args[i]);
    }
    run(&o);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(synth_edit_obj, 1, 4, synth_edit);

// load(slot) / save(slot): the 16 user project slots in Flash.
// factory(n): load one of the 16 read-only factory projects (RAM only).
static mp_obj_t synth_load(mp_obj_t slot) {
    return check(run_ints(OP_LOAD, 1, &slot));
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_load_obj, synth_load);

static mp_obj_t synth_save(mp_obj_t slot) {
    return check(run_ints(OP_SAVE, 1, &slot));
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_save_obj, synth_save);

static mp_obj_t synth_factory(mp_obj_t n) {
    return check(run_ints(OP_FACTORY, 1, &n));
}
static MP_DEFINE_CONST_FUN_OBJ_1(synth_factory_obj, synth_factory);

// key_note(track, key, octave) -> MIDI note the panel key plays (128 = none).
static mp_obj_t synth_key_note(mp_obj_t track, mp_obj_t key, mp_obj_t octave) {
    mp_obj_t args[3] = {MP_OBJ_NEW_SMALL_INT(track_arg(track)), key, octave};
    return MP_OBJ_NEW_SMALL_INT(run_ints(OP_KEY_NOTE, 3, args));
}
static MP_DEFINE_CONST_FUN_OBJ_3(synth_key_note_obj, synth_key_note);

static const mp_rom_map_elem_t synth_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_synth) },
    { MP_ROM_QSTR(MP_QSTR_note), MP_ROM_PTR(&synth_note_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi), MP_ROM_PTR(&synth_midi_obj) },
    { MP_ROM_QSTR(MP_QSTR_play), MP_ROM_PTR(&synth_play_obj) },
    { MP_ROM_QSTR(MP_QSTR_stop), MP_ROM_PTR(&synth_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_view), MP_ROM_PTR(&synth_view_obj) },
    { MP_ROM_QSTR(MP_QSTR_tempo), MP_ROM_PTR(&synth_tempo_obj) },
    { MP_ROM_QSTR(MP_QSTR_track), MP_ROM_PTR(&synth_track_obj) },
    { MP_ROM_QSTR(MP_QSTR_octave), MP_ROM_PTR(&synth_octave_obj) },
    { MP_ROM_QSTR(MP_QSTR_source), MP_ROM_PTR(&synth_source_obj) },
    { MP_ROM_QSTR(MP_QSTR_step), MP_ROM_PTR(&synth_step_obj) },
    { MP_ROM_QSTR(MP_QSTR_length), MP_ROM_PTR(&synth_length_obj) },
    { MP_ROM_QSTR(MP_QSTR_arp), MP_ROM_PTR(&synth_arp_obj) },
    { MP_ROM_QSTR(MP_QSTR_mute), MP_ROM_PTR(&synth_mute_obj) },
    { MP_ROM_QSTR(MP_QSTR_solo), MP_ROM_PTR(&synth_solo_obj) },
    { MP_ROM_QSTR(MP_QSTR_edit), MP_ROM_PTR(&synth_edit_obj) },
    { MP_ROM_QSTR(MP_QSTR_load), MP_ROM_PTR(&synth_load_obj) },
    { MP_ROM_QSTR(MP_QSTR_save), MP_ROM_PTR(&synth_save_obj) },
    { MP_ROM_QSTR(MP_QSTR_factory), MP_ROM_PTR(&synth_factory_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_note), MP_ROM_PTR(&synth_key_note_obj) },
    { MP_ROM_QSTR(MP_QSTR_DX7), MP_ROM_INT(GROOVE_DX7) },
    { MP_ROM_QSTR(MP_QSTR_B303), MP_ROM_INT(GROOVE_303) },
    { MP_ROM_QSTR(MP_QSTR_D808), MP_ROM_INT(GROOVE_808) },
    { MP_ROM_QSTR(MP_QSTR_PSG), MP_ROM_INT(GROOVE_PSG) },
    { MP_ROM_QSTR(MP_QSTR_PLUCK), MP_ROM_INT(GROOVE_PLUCK) },
    { MP_ROM_QSTR(MP_QSTR_SAMPLE), MP_ROM_INT(GROOVE_SAMPLE) },
    { MP_ROM_QSTR(MP_QSTR_TRACKS), MP_ROM_INT(GROOVE_TRACKS) },
};
static MP_DEFINE_CONST_DICT(synth_globals, synth_globals_table);

const mp_obj_module_t synth_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&synth_globals,
};
MP_REGISTER_MODULE(MP_QSTR_synth, synth_module);
