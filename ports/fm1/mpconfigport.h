// MicroPython configuration for the M-VAVE FM-1 (JieLi AC791N, pi32v2).
//
// Flash is the binding constraint: the SDK engine library and the official
// app units (minus the stock UI) leave ~58 KB of the 453,921-byte app slot,
// so this starts from the MINIMUM ROM level and enables only what the fm1 and
// synth modules need. Raise features here once real size numbers allow it.
#include <stdint.h>
#include <alloca.h>

#include "mpconfigboard.h"

// Filesystem (FM1_FS_BYTES > 0, REPL build only): littlefs on the end of the
// user partition, mounted at / (fm1_flash.c), with open(), os and imports
// from it.
#ifndef FM1_FS_BYTES
#define FM1_FS_BYTES (0)
#endif
#if FM1_FS_BYTES
#define MICROPY_VFS                         (1)
#define MICROPY_READER_VFS                  (1)
#define MICROPY_ENABLE_EXTERNAL_IMPORT      (1)
#define MICROPY_PY_OS                       (1)
#define MICROPY_PY_IO                       (1)
#define MICROPY_ENABLE_FINALISER            (1)
#define MICROPY_PY_BUILTINS_BYTEARRAY       (1)
#endif

#ifndef MICROPY_CONFIG_ROM_LEVEL
#define MICROPY_CONFIG_ROM_LEVEL            (MICROPY_CONFIG_ROM_LEVEL_MINIMUM)
#endif

// Core (each option can be overridden with CFLAGS_EXTRA=-D...)
// The on-device compiler (and with it the interactive REPL) costs ~49 KB and
// does not fit beside the full stock app; FM1_REPL=1 builds it anyway.
// Without it, the host compiles with mpy-cross and the device loads .mpy.
#ifndef MICROPY_ENABLE_COMPILER
#define MICROPY_ENABLE_COMPILER             (0)
#endif
#define MICROPY_PERSISTENT_CODE_LOAD        (!MICROPY_ENABLE_COMPILER)
#ifndef MICROPY_ENABLE_GC
#define MICROPY_ENABLE_GC                   (1)
#endif
#ifndef MICROPY_HELPER_REPL
#define MICROPY_HELPER_REPL                 (MICROPY_ENABLE_COMPILER)
#endif
#ifndef MICROPY_REPL_AUTO_INDENT
#define MICROPY_REPL_AUTO_INDENT            (0)
#endif
#ifndef MICROPY_KBD_EXCEPTION
#define MICROPY_KBD_EXCEPTION               (1)
#endif
#ifndef MICROPY_ENABLE_EXTERNAL_IMPORT
#define MICROPY_ENABLE_EXTERNAL_IMPORT      (0)
#endif
#ifndef MICROPY_ERROR_REPORTING
// Without the REPL build, exception messages are dropped to fit (~2.8 KB).
#define MICROPY_ERROR_REPORTING             (MICROPY_ENABLE_COMPILER ? MICROPY_ERROR_REPORTING_TERSE : MICROPY_ERROR_REPORTING_NONE)
#endif
#ifndef MICROPY_ALLOC_PATH_MAX
#define MICROPY_ALLOC_PATH_MAX              (64)
#endif
#ifndef MICROPY_ALLOC_PARSE_CHUNK_INIT
#define MICROPY_ALLOC_PARSE_CHUNK_INIT      (16)
#endif
#ifndef MICROPY_LONGINT_IMPL
#define MICROPY_LONGINT_IMPL                (MICROPY_LONGINT_IMPL_NONE)
#endif
#ifndef MICROPY_FLOAT_IMPL
#define MICROPY_FLOAT_IMPL                  (MICROPY_FLOAT_IMPL_NONE)
#endif
#ifndef MICROPY_ENABLE_SOURCE_LINE
#define MICROPY_ENABLE_SOURCE_LINE          (0)
#endif
#ifndef MICROPY_ENABLE_DOC_STRING
#define MICROPY_ENABLE_DOC_STRING           (0)
#endif
#ifndef MICROPY_STACK_CHECK
#define MICROPY_STACK_CHECK                 (1)
#endif

// pi32v2: no CPU-specific NLR or GC register code; use setjmp for both.
#ifndef MICROPY_NLR_SETJMP
#define MICROPY_NLR_SETJMP                  (1)
#endif
#ifndef MICROPY_GCREGS_SETJMP
#define MICROPY_GCREGS_SETJMP               (1)
#endif

// Python modules
// gc, sys, micropython and time come with the REPL build; the bytecode-only
// build leaves them out to fit flash.
#ifndef MICROPY_PY_BUILTINS_HELP
#define MICROPY_PY_BUILTINS_HELP            (0)
#endif
#ifndef MICROPY_PY_MICROPYTHON
#define MICROPY_PY_MICROPYTHON              (MICROPY_ENABLE_COMPILER)
#endif
#ifndef MICROPY_PY_GC
#define MICROPY_PY_GC                       (MICROPY_ENABLE_COMPILER)
#endif
#ifndef MICROPY_PY_TIME
#define MICROPY_PY_TIME                     (MICROPY_ENABLE_COMPILER)
#endif
#ifndef MICROPY_PY_TIME_TIME_TIME_NS
#define MICROPY_PY_TIME_TIME_TIME_NS        (0)
#endif
#ifndef MICROPY_PY_SYS
#define MICROPY_PY_SYS                      (MICROPY_ENABLE_COMPILER)
#endif
#ifndef MICROPY_PY_SYS_MODULES
#define MICROPY_PY_SYS_MODULES              (0)
#endif
#ifndef MICROPY_PY_SYS_EXIT
#define MICROPY_PY_SYS_EXIT                 (0)
#endif
#ifndef MICROPY_PY_SYS_PATH
#define MICROPY_PY_SYS_PATH                 (0)
#endif
#ifndef MICROPY_PY_SYS_ARGV
#define MICROPY_PY_SYS_ARGV                 (0)
#endif

// MicroPython is a coroutine in the SDK control task (see main.c): yield while
// waiting, and after each time slice of bytecode.
#define MICROPY_EVENT_POLL_HOOK \
    do { \
        extern void fm1_mp_poll(void); \
        fm1_mp_poll(); \
    } while (0);
#define MICROPY_VM_HOOK_COUNT               (64)
#define MICROPY_VM_HOOK_INIT                static unsigned vm_hook_divisor = MICROPY_VM_HOOK_COUNT;
#define MICROPY_VM_HOOK_POLL \
    if (--vm_hook_divisor == 0) { \
        extern void fm1_mp_vm_hook(void); \
        vm_hook_divisor = MICROPY_VM_HOOK_COUNT; \
        fm1_mp_vm_hook(); \
    }
#define MICROPY_VM_HOOK_LOOP                MICROPY_VM_HOOK_POLL
#define MICROPY_VM_HOOK_RETURN              MICROPY_VM_HOOK_POLL

void __fatal_error(const char *msg) __attribute__((noreturn));

// MicroPython's own printf is only needed for debug output.
#ifndef MICROPY_USE_INTERNAL_PRINTF
#define MICROPY_USE_INTERNAL_PRINTF         (0)
#endif

// Types
typedef long mp_off_t;
#define MP_STATE_PORT MP_STATE_VM
#define MP_SSIZE_MAX (0x7fffffff)
