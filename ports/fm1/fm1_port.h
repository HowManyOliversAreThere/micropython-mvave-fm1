// Shared declarations for the FM-1 MicroPython port.
#ifndef FM1_PORT_H
#define FM1_PORT_H

#include <stddef.h>
#include <stdint.h>

// ---- Control-task calls (fm1_stdio.c) -------------------------------------
// Almost every SDK/instrument call is "control task only". MicroPython runs as
// a coroutine inside the control task (main.c), so fm1_ctl_call just calls fn.
typedef void (*fm1_ctl_fn_t)(void *arg);
void fm1_ctl_call(fm1_ctl_fn_t fn, void *arg);
void fm1_ctl_service(void);
extern volatile uint8_t fm1_mp_ready;

// ---- MicroPython coroutine (main.c) -------------------------------------------
void fm1_mp_yield(int still_busy);  // MicroPython side: back to the control task
void fm1_mp_vm_hook(void);          // between bytecodes: yield after a time slice
void fm1_mp_poll(void);             // while waiting: Ctrl-C, then yield

// ---- REPL transport over MIDI SysEx ------------------------------------------
// Host -> device and device -> host: F0 7D 'M' 'P' <payload> F7, at most 128
// bytes per message. Payload bytes < 0x7E are literal; 0x7E x encodes 0x80|x
// and 0x7F x encodes x (used for 0x7E and 0x7F themselves).
#define FM1_REPL_SYSEX_MAX   (128)
int fm1_repl_sysex(const uint8_t *m, size_t n);   // routing task; 1 if consumed
int fm1_stdin_get(void);                          // -1 when empty
void fm1_stdout_put(const uint8_t *s, size_t n);  // blocks while full
void fm1_stdout_flush(void);                      // control task only

// ---- C panel: the base firmware's keyboard behaviour without the stock UI ----
// Keys play the current track, OCT-/OCT+ shift octave, PLAY starts/stops,
// SEQ/ARP/encoder 0 select the track, the master pot sets output level.
// Python can take over keys/buttons/encoders with fm1.panel(False).
#ifndef FM1_STATUS_SCREEN
#define FM1_STATUS_SCREEN (1)
#endif

void fm1_panel_init(void);
void fm1_panel_poll(void);
extern volatile uint8_t fm1_panel_enabled;   // C panel handles input
extern volatile uint8_t fm1_panel_draws;     // C panel owns the screen
extern volatile uint8_t fm1_panel_track;
extern volatile int8_t fm1_panel_octave;
// Controls snapshot taken by the panel each poll; Python reads via fm1.controls().
struct fm1_controls;
void fm1_panel_controls(struct fm1_controls *out);

// ---- Tiny text renderer (5x7) used by the C panel and fm1.text() ------------
void fm1_text(unsigned x, unsigned y, const char *s, size_t n, uint16_t fg, uint16_t bg, unsigned scale);

// fm1_flash.c: the filesystem's block device (FM1_FS_BYTES > 0)
extern const struct _mp_obj_type_t fm1_flash_type;
void fm1_fs_mount(void);

#endif
