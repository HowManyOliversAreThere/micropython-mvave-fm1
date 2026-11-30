// Cut: the workbench transfer protocol (app/transfer.c): project/sample/DX7
// library backup and restore from the M-VAVE web workbench, and DX7 voice
// SysEx import. Firmware updates (including returning to stock V15) are
// handled inside the SDK before this hook and keep working.
#include <stddef.h>
#include <stdint.h>

void groove_transfer_init(void) {
}

void groove_transfer_poll(void) {
}

void fm1_stock_sysex(const uint8_t *m, size_t n) {
    (void)m;
    (void)n;
}
