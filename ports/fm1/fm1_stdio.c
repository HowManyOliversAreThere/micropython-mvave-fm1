// Control-task calls and MicroPython stdin/stdout over MIDI SysEx.
#include <string.h>

#include "py/mphal.h"
#include "py/runtime.h"
#include "shared/runtime/interrupt_char.h"

#include "fm1.h"
#include "fm1_device.h"
#include "fm1_port.h"

volatile uint8_t fm1_mp_ready;

// ---- Control calls ---------------------------------------------------------------
// MicroPython runs on the control task (as a coroutine, see main.c), so SDK
// calls that are "control task only" can be made directly. Keep this single
// entry point so the threading model can change in one place.

static inline void barrier(void) {
    __asm__ volatile ("csync" ::: "memory");
}

void fm1_ctl_call(fm1_ctl_fn_t fn, void *arg) {
    fn(arg);
}

void fm1_ctl_service(void) {
    fm1_stdout_flush();
}

// ---- Byte rings (single producer, single consumer) ------------------------------

#define RX_SIZE (512)
#define TX_SIZE (1024)
static uint8_t rx_buf[RX_SIZE], tx_buf[TX_SIZE];
static volatile uint16_t rx_head, rx_tail, tx_head, tx_tail;
static uint8_t repl_port = FM1_MIDI_USB;

static void rx_put(uint8_t c) {
    uint16_t next = (rx_head + 1) % RX_SIZE;
    if (next != rx_tail) {
        rx_buf[rx_head] = c;
        barrier();
        rx_head = next;
    }
}

int fm1_stdin_get(void) {
    if (rx_tail == rx_head) {
        return -1;
    }
    int c = rx_buf[rx_tail];
    barrier();
    rx_tail = (rx_tail + 1) % RX_SIZE;
    return c;
}

// Routing-task context: decode a REPL frame into the input ring.
int fm1_repl_sysex(const uint8_t *m, size_t n) {
    if (n < 5 || m[0] != 0xf0 || m[1] != 0x7d || m[2] != 'M' || m[3] != 'P' || m[n - 1] != 0xf7) {
        return 0;
    }
    unsigned source = fm1_midi_input_source();
    if (source <= FM1_MIDI_BLE) {
        repl_port = (uint8_t)source;
    }
    for (size_t i = 4; i < n - 1; ++i) {
        uint8_t c = m[i];
        if ((c == 0x7e || c == 0x7f) && i + 1 < n - 1) {
            c = (uint8_t)(m[++i] | (c == 0x7e ? 0x80 : 0));
        }
        if (c == mp_interrupt_char) {
            mp_sched_keyboard_interrupt();
        } else {
            rx_put(c);
        }
    }
    return 1;
}

void fm1_stdout_put(const uint8_t *s, size_t n) {
    while (n--) {
        uint16_t next;
        while ((next = (tx_head + 1) % TX_SIZE) == tx_tail) {
            fm1_mp_yield(1); // the control task flushes, then resumes us
        }
        tx_buf[tx_head] = *s++;
        barrier();
        tx_head = next;
    }
}

// Control task: send buffered output as SysEx frames on the REPL's port.
void fm1_stdout_flush(void) {
    while (tx_tail != tx_head) {
        uint8_t frame[FM1_REPL_SYSEX_MAX];
        size_t len = 4;
        uint16_t tail = tx_tail;
        frame[0] = 0xf0;
        frame[1] = 0x7d;
        frame[2] = 'M';
        frame[3] = 'P';
        while (tail != tx_head && len + 3 <= sizeof(frame)) {
            uint8_t c = tx_buf[tail];
            if (c >= 0x7e) {
                frame[len++] = c >= 0x80 ? 0x7e : 0x7f;
                c &= 0x7f;
            }
            frame[len++] = c;
            tail = (tail + 1) % TX_SIZE;
        }
        frame[len++] = 0xf7;
        if (fm1_midi_send_port(repl_port, frame, len) != 0) {
            return; // Port busy or offline: keep the bytes and retry next pass.
        }
        barrier();
        tx_tail = tail;
    }
}

// ---- MicroPython HAL ---------------------------------------------------------------

int mp_hal_stdin_rx_chr(void) {
    for (;;) {
        int c = fm1_stdin_get();
        if (c >= 0) {
            return c;
        }
        MICROPY_EVENT_POLL_HOOK
    }
}

mp_uint_t mp_hal_stdout_tx_strn(const char *str, size_t len) {
    fm1_stdout_put((const uint8_t *)str, len);
    return len;
}

mp_uint_t mp_hal_ticks_ms(void) {
    return fm1_millis();
}

mp_uint_t mp_hal_ticks_us(void) {
    return fm1_millis() * 1000;
}

mp_uint_t mp_hal_ticks_cpu(void) {
    return fm1_device_ticks();
}

void mp_hal_delay_ms(mp_uint_t ms) {
    uint32_t start = fm1_millis();
    while (fm1_millis() - start < ms) {
        MICROPY_EVENT_POLL_HOOK
    }
}

void mp_hal_delay_us(mp_uint_t us) {
    mp_hal_delay_ms((us + 999) / 1000);
}

uint64_t mp_hal_time_ns(void) {
    return (uint64_t)fm1_millis() * 1000000ULL;
}
