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

# Build options. The defaults are the build to test on a device: the REPL,
# with 64 KiB of sample storage given to the app slot and a 64 KiB
# filesystem (128 KiB of the 456 KiB sample bank in all). FM1_REPL=0 alone
# gives the bytecode-loader build in M-VAVE's own flash layout.

# 1: MicroPython's compiler and the interactive REPL (mpremote works), with
# error messages and the gc/sys/micropython/time modules. 0: bytecode loader
# only (tools/fm1.py run), which fits M-VAVE's layout unchanged.
FM1_REPL ?= 1

ifeq ($(FM1_REPL),1)
# Bytes of sample storage (multiple of 4096) given to the app slot. Anything
# but 0 moves the projects, samples, DX7 library and tuning in flash: back
# them up before installing and restore them after.
FM1_SAMPLE_GIVE ?= 65536
# Bytes (multiple of 4096) for a littlefs filesystem at the end of the user
# partition, mounted at /, also taken from the sample bank. Its place in
# flash doesn't depend on FM1_SAMPLE_GIVE.
FM1_FS_BYTES ?= 65536
else
FM1_SAMPLE_GIVE ?= 0
FM1_FS_BYTES ?= 0
endif
