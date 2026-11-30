// M-VAVE FM-1: JieLi AC791N (WL82), pi32v2 @ 240 MHz, 1 MiB flash, 512 KiB SRAM,
// 240x240 RGB565 LCD, 27 keys, 14 buttons, 7 encoders, master pot,
// USB/BLE/DIN MIDI, USB audio, Bluetooth audio.
#define MICROPY_HW_BOARD_NAME "M-VAVE FM-1"
#define MICROPY_HW_MCU_NAME   "AC791N"

// MicroPython GC heap, carved out of SRAM .bss. Everything not used here
// stays in the SDK's system heap (BT stack, tasks, sample transfer), which
// the SDK requires to be at least 48 KiB.
#define MICROPY_GC_HEAP_SIZE  (64 * 1024)

// MicroPython runs as a coroutine inside the SDK control task (the SDK keeps
// its RTOS API private). Its stack, in 32-bit words, also lives in .bss.
#define FM1_MP_STACK_WORDS      (2048)
// Longest stretch of bytecode before handing the control task back to the
// instrument (MIDI routing, storage, transfers), in milliseconds.
#define FM1_MP_SLICE_MS         (4)
