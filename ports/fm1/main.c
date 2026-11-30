// MicroPython on the M-VAVE FM-1.
//
// The SDK engine library (sdk/lib/libfm1_engine.a) owns boot, the RTOS, audio,
// USB, Bluetooth and MIDI, and calls back into the application through the
// groove_* hooks. Its RTOS API is private, so MicroPython cannot have a task
// of its own. It runs as a coroutine on the control task's guarded stack
// (ctx.S). When it yields, its live frames are saved to SRAM.
//
//   groove_screen_init()     control task, once: C panel setup.
//   groove_screen_control()  control task, every pass: C panel, then resume
//                            MicroPython until it yields, then flush REPL
//                            output.
//
// MicroPython yields when it waits (REPL input, sleep), when its output ring
// is full, and after FM1_MP_SLICE_MS of running bytecode, so the instrument's
// own control work keeps running. Because Python executes on the control
// task, SDK "control task only" calls are made directly.
//
// This port links the official app units unchanged except the stock UI
// (app/screen.c), whose hooks are implemented here and in panel.c.
// transfer.c's SysEx hook is renamed at compile time
// (-Dfm1_app_sysex=fm1_stock_sysex) so REPL frames are taken first and
// everything else (workbench transfers, DX7 voice dumps) reaches the stock
// handler unchanged.
#include <stdint.h>
#include <string.h>

#include "py/builtin.h"
#include "py/compile.h"
#include "py/gc.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "py/persistentcode.h"
#include "py/runtime.h"
#include "py/stackctrl.h"
#include "shared/runtime/gchelper.h"
#include "shared/readline/readline.h"
#include "shared/runtime/pyexec.h"
#include "genhdr/mpversion.h"

#include "fm1.h"
#include "instrument.h"
#include "fm1_port.h"

void fm1_ctx_start(uint32_t *save_sp, uint32_t new_sp, void (*entry)(void));
void fm1_ctx_switch(uint32_t *save_sp, uint32_t resume_sp);

static uint8_t gc_heap[MICROPY_GC_HEAP_SIZE] __attribute__((aligned(8)));
static uint32_t python_stack_snapshot[FM1_MP_STACK_SNAPSHOT_WORDS] __attribute__((aligned(8)));
static uint32_t control_sp, python_sp;
static uint32_t python_stack_top, python_stack_limit;
static uint32_t slice_start;
static uint8_t started, busy;

void fm1_stock_sysex(const uint8_t *m, size_t n);

// WL82 per-core user stack guard (felucca-bsp chip/fm1_guard.h). The SDK
// sets the bounds for the running task; the port only reads them.
enum { EMU_USP_HIGH = 0x01eef0e0u, EMU_CORE_STRIDE = 0x200u };
static const volatile uint32_t *user_stack_bounds(void) {
    uint32_t core;
    __asm__ volatile ("%0 = cnum" : "=r"(core));
    return (const volatile uint32_t *)(EMU_USP_HIGH + EMU_CORE_STRIDE * core);
}

// Leave room below the control SP for memcpy and scheduler context saves.
// Reserve extra space at startup in case a later callback enters deeper.
enum {
    STACK_SWITCH_GAP = 256,
    STACK_START_GAP = 512,
    PYTHON_C_HEADROOM = 1536,
    PYTHON_MIN_STACK = 4096,
};

// ---- Coroutine plumbing ---------------------------------------------------------

// MicroPython side: return to the control task. busy=1 asks for another pass
// as soon as possible (bytecode still running); busy=0 means waiting.
void fm1_mp_yield(int still_busy) {
    busy = (uint8_t)still_busy;
    fm1_ctx_switch(&python_sp, control_sp);
    slice_start = fm1_millis();
}

// VM hook: called between bytecodes; keep each slice short.
void fm1_mp_vm_hook(void) {
    if (fm1_millis() - slice_start >= FM1_MP_SLICE_MS) {
        fm1_mp_yield(1);
    }
}

// Waiting (REPL input, sleep): handle Ctrl-C and let the instrument run.
void fm1_mp_poll(void) {
    mp_handle_pending(true);
    fm1_mp_yield(0);
}

#if !MICROPY_ENABLE_COMPILER
// Bytecode loader, used when the on-device compiler does not fit in flash.
// The host compiles with mpy-cross and sends, over the SysEx REPL stream:
//   'L' <u32 little-endian length> <.mpy bytes>   run in __main__'s globals
//   Ctrl-D                                        soft reset
// Flow control: the host sends 256 bytes at a time and waits for a 0x01
// grant before each further 256 (the input ring holds 512). Ctrl-C is not an
// interrupt while bytecode streams in. The device then prints the script's
// output, any exception, and EOT (0x04). `tools/fm1.py run` does this.
static uint32_t read_u32(void) {
    uint32_t v = 0;
    for (unsigned i = 0; i < 32; i += 8) {
        v |= (uint32_t)mp_hal_stdin_rx_chr() << i;
    }
    return v;
}

static int bytecode_repl(void) {
    mp_hal_set_interrupt_char(CHAR_CTRL_C);
    mp_hal_stdout_tx_str("MicroPython " MICROPY_VERSION_STRING " on " MICROPY_HW_BOARD_NAME
        " (bytecode loader; use tools/fm1.py run)\r\n");
    for (;;) {
        int c = mp_hal_stdin_rx_chr();
        if (c == CHAR_CTRL_D) {
            return 1;
        }
        if (c != 'L') {
            continue;
        }
        mp_hal_set_interrupt_char(-1);
        size_t len = read_u32();
        nlr_buf_t nlr;
        if (nlr_push(&nlr) == 0) {
            byte *buf = m_new(byte, len);
            for (size_t i = 0; i < len; ++i) {
                if (i && i % 256 == 0) {
                    mp_hal_stdout_tx_strn("\x01", 1);
                }
                buf[i] = (byte)mp_hal_stdin_rx_chr();
            }
            mp_hal_set_interrupt_char(CHAR_CTRL_C);
            mp_module_context_t *ctx = m_new_obj(mp_module_context_t);
            ctx->module.globals = mp_globals_get();
            mp_compiled_module_t cm = {.context = ctx};
            mp_raw_code_load_mem(buf, len, &cm);
            m_del(byte, buf, len);
            mp_call_function_0(mp_make_function_from_proto_fun(cm.rc, ctx, NULL));
            nlr_pop();
        } else {
            mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
        }
        mp_hal_set_interrupt_char(CHAR_CTRL_C);
        mp_hal_stdout_tx_strn("\x04", 1);
    }
}
#endif

static void python_main(void) {
    mp_stack_set_top((void *)python_stack_top);
    mp_stack_set_limit(python_stack_limit);

    for (;;) {
        gc_init(gc_heap, gc_heap + sizeof(gc_heap));
        mp_init();
        #if MICROPY_ENABLE_COMPILER
        #if FM1_FS_BYTES
        fm1_fs_mount();
        pyexec_file_if_exists("boot.py");
        if (pyexec_mode_kind == PYEXEC_MODE_FRIENDLY_REPL) {
            pyexec_file_if_exists("main.py");
        }
        #endif
        for (;;) {
            if (pyexec_mode_kind == PYEXEC_MODE_RAW_REPL) {
                if (pyexec_raw_repl() != 0) {
                    break;
                }
            } else {
                if (pyexec_friendly_repl() != 0) {
                    break;
                }
            }
        }
        #else
        bytecode_repl();
        #endif
        mp_hal_stdout_tx_str("MPY: soft reboot\r\n");
        gc_sweep_all();
        mp_deinit();
        // Hand the panel and screen back to C on soft reset.
        fm1_panel_enabled = 1;
        fm1_panel_draws = 1;
    }
}

// ---- SDK hooks -----------------------------------------------------------------

void groove_screen_init(void) {
    fm1_panel_init();
}

void groove_screen_control(void) {
    fm1_panel_poll();
    uint32_t sp;
    __asm__ volatile ("%0 = sp" : "=r"(sp));
    slice_start = fm1_millis();
    if (!started) {
        started = 1;
        const volatile uint32_t *bounds = user_stack_bounds();
        uint32_t hi = bounds[0], lo = bounds[1];
        if (sp > hi || sp < lo || sp - lo < STACK_START_GAP + PYTHON_MIN_STACK) {
            #if FM1_STATUS_SCREEN
            static const char msg[] = "MPY STACK UNAVAILABLE";
            fm1_text(12, 216, msg, sizeof(msg) - 1, 0xffff, 0, 1);
            #endif
            return;
        }
        uint32_t top = (sp - STACK_START_GAP) & ~7u;
        uint32_t max_top = (lo + sizeof(python_stack_snapshot)) & ~7u;
        python_stack_top = top < max_top ? top : max_top;
        python_stack_limit = python_stack_top - lo - PYTHON_C_HEADROOM;
        fm1_ctx_start(&control_sp, python_stack_top, python_main);
    } else {
        if (!python_stack_top || sp < python_stack_top + STACK_SWITCH_GAP) {
            return;
        }
        memcpy((void *)python_sp, python_stack_snapshot, python_stack_top - python_sp);
        fm1_ctx_switch(&control_sp, python_sp);
    }
    // The SDK can reuse these addresses after this callback. Restore the
    // snapshot in place; suspended frames can hold pointers to their locals.
    memcpy(python_stack_snapshot, (const void *)python_sp, python_stack_top - python_sp);
    fm1_stdout_flush();
    if (busy) {
        fm1_control_request();
    }
}

// MIDI Machine Control from the router (stop/play/record). Without the stock
// UI there is no record cursor; transport is forwarded as local realtime.
void groove_screen_mmc(unsigned command) {
    unsigned transport = command == 1 || command == 9 ? 0xfc :
        command == 2 || command == 3 || command == 6 ? 0xfb : 0;
    if (transport) {
        const uint8_t m[1] = {(uint8_t)transport};
        (void)groove_midi_local(m, 1);
    }
}

void groove_screen_tap(uint32_t now) {
    (void)groove_tempo_tap(now);
}

void fm1_app_sysex(const uint8_t *m, size_t n) {
    if (fm1_repl_sysex(m, n)) {
        fm1_control_request();
    } else {
        fm1_stock_sysex(m, n);
    }
}

// ---- MicroPython runtime glue --------------------------------------------------

void gc_collect(void) {
    gc_collect_start();
    gc_helper_collect_regs_and_stack();
    gc_collect_end();
}

#if !MICROPY_VFS
mp_lexer_t *mp_lexer_new_from_file(qstr filename) {
    mp_raise_OSError(MP_ENOENT);
}

mp_import_stat_t mp_import_stat(const char *path) {
    return MP_IMPORT_STAT_NO_EXIST;
}
#endif

void nlr_jump_fail(void *val) {
    (void)val;
    __fatal_error("MPY: fatal: uncaught NLR\r\n");
}

void NORETURN __fatal_error(const char *msg) {
    mp_hal_stdout_tx_str(msg);
    // Never return into the control task's frame from here; park forever and
    // keep yielding so the instrument stays playable.
    for (;;) {
        fm1_mp_yield(0);
    }
}
