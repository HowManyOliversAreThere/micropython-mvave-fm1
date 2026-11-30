# M-VAVE FM-1 board definition.
# Path to M-VAVE's FM1 Open release (app + binary SDK), relative to the port.
FM1_OPEN ?= $(abspath ../../ref/fm1_open)
# Official app units linked unchanged. app/screen.c (the stock UI) is
# replaced by MicroPython plus the C panel in panel.c: the full stock image
# leaves only 345 bytes of the app slot free.
FM1_STOCK_UNITS = \
	app/audio_output.c \
	app/board/audio.c \
	app/board/device.c \
	app/board/panel.c \
	app/fm_factory.c \
	app/fm_library.c \
	app/midi_router.c \
	app/presets.c \
	app/project.c \
	app/samples.c \
	app/transfer.c

# 1: include MicroPython's compiler and the interactive REPL (~20 KB more than
# the bytecode loader), with error messages and the gc/sys/micropython
# modules. 0: bytecode loader only.
FM1_REPL ?= 0

# Bytes of sample storage (multiple of 4096) given back to the app slot.
# 0 keeps M-VAVE's layout. Anything else moves the user partition, so
# projects and samples must be backed up before installing and restored after.
FM1_SAMPLE_GIVE ?= 0

# Bytes (multiple of 4096) at the end of the user partition for a littlefs
# filesystem mounted at /, taken from the sample bank. Needs FM1_REPL=1. The
# filesystem keeps its physical address when FM1_SAMPLE_GIVE changes.
FM1_FS_BYTES ?= 0
