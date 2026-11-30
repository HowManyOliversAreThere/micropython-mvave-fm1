# MicroPython port for the M-VAVE FM-1 (JieLi AC791N / pi32v2).
#
# Builds inside the linux/amd64 container that carries JieLi's Linux
# toolchain (see ../../tools/dock and README.md):
#   ../../tools/dock make            # build-FM1/firmware.elf + size report
#   ../../tools/dock make V=1        # verbose
BOARD ?= FM1
BOARD_DIR ?= boards/$(BOARD)
BUILD ?= build-$(BOARD)
TOP ?= $(abspath ../../micropython)

include $(BOARD_DIR)/mpconfigboard.mk
FM1 := $(FM1_OPEN)

# The user partition (projects, samples, DX7 library) is 536576 bytes in
# M-VAVE's layout. FM1_SAMPLE_GIVE shrinks its sample bank and grows the app
# slot by the same amount; the tools read FM1_USER_BYTES. The app units are
# then compiled from a shadow copy of app/ with the smaller GROOVE_SAMPLE_BYTES
# (quoted includes resolve next to the source file, so an include-path
# overlay would not take effect).
export FM1_USER_BYTES := $(shell expr 536576 - $(FM1_SAMPLE_GIVE))
# FM1_FS_BYTES comes out of the sample bank too, but stays in the partition:
# it is the filesystem at the partition's end (fm1_flash.c).
ifneq ($(FM1_SAMPLE_GIVE)$(FM1_FS_BYTES),00)
FM1_SHADOW := $(abspath $(BUILD))/fm1
SAMPLE_BYTES := $(shell expr 466944 - $(FM1_SAMPLE_GIVE) - $(FM1_FS_BYTES))
$(shell mkdir -p $(FM1_SHADOW)/app && cp -R $(FM1_OPEN)/app/. $(FM1_SHADOW)/app/ && ln -sfn $(FM1_OPEN)/sdk $(FM1_SHADOW)/sdk)
$(shell sed -i -e 's/GROOVE_SAMPLE_BYTES = 466944,/GROOVE_SAMPLE_BYTES = $(SAMPLE_BYTES),/' $(FM1_SHADOW)/app/instrument.h)
FM1 := $(FM1_SHADOW)
endif

include $(TOP)/py/mkenv.mk

# JieLi pi32v2 toolchain (clang 4.0.1, GNU ld 2.26 + LLVMgold plugin).
BIN ?= /jieli/pi32v2/bin
CC = $(BIN)/clang
CPP = $(CC) -E
LD = $(BIN)/ld
NM = $(BIN)/nm
OBJCOPY = $(BIN)/objcopy
SIZE = true
include sdk.mk

QSTR_DEFS = qstrdefsport.h
# Error messages exist (and are compressed) only in the REPL build.
MICROPY_ROM_TEXT_COMPRESSION ?= $(FM1_REPL)
FROZEN_MANIFEST ?=

ifneq ($(FM1_FS_BYTES),0)
ifneq ($(FM1_REPL),1)
$(error FM1_FS_BYTES needs FM1_REPL=1)
endif
MICROPY_VFS_LFS2 = 1
endif

include $(TOP)/py/py.mk
include $(TOP)/extmod/extmod.mk

INC += -I. -Iinclude -I$(BOARD_DIR) -I$(TOP) -I$(BUILD)

# MicroPython and port sources: SDK target/ABI flags, but size-optimised.
CFLAGS += $(filter-out -O2,$(SDK_CFLAGS)) $(INC) -std=gnu99 -Oz -DNDEBUG \
	-fwrapv -fno-fast-math -ffp-contract=off -Wall -Wno-unused-function \
	-Wno-unknown-pragmas -Wno-missing-braces -Wno-unused-variable
CFLAGS += $(CFLAGS_EXTRA)

CFLAGS += -DMICROPY_ENABLE_COMPILER=$(FM1_REPL) -DFM1_FS_BYTES=$(FM1_FS_BYTES)

SRC_C = \
	main.c \
	fm1_bridge.c \
	fm1_flash.c \
	panel.c \
	text.c \
	modules/modfm1.c \
	shared/runtime/gchelper_generic.c \
	shared/runtime/interrupt_char.c \
	shared/runtime/stdout_helpers.c \

SRC_QSTR += main.c modules/modfm1.c fm1_flash.c

ifeq ($(FM1_REPL),1)
CFLAGS += -DMICROPY_USE_INTERNAL_PRINTF=1
# (extmod.mk adds shared/libc/printf.c)
SRC_C += shared/readline/readline.c shared/runtime/pyexec.c
SRC_QSTR += shared/readline/readline.c shared/runtime/pyexec.c
endif

OBJ += $(PY_O)
OBJ += $(addprefix $(BUILD)/, $(SRC_C:.c=.o))
OBJ += $(BUILD)/ctx.o

# The SDK's LTO plugin can discard application definitions that override weak
# SDK defaults (Build.ps1 keeps such units native). main.c overrides the weak
# fm1_app_sysex, so it is compiled without LTO.
$(BUILD)/main.o: CFLAGS += -fno-lto


# Optional cuts of stock units to make room (see cuts/*.c and README.md):
#   factory_voices  app/fm_factory.c  ROM DX7 factory bank (library in Flash has it)
#   factory_songs   app/presets.c     16 factory demo songs
#   transfer        app/transfer.c    workbench backup/restore protocol
#   status_screen   C status screen and fm1.text() (Python can draw instead)
#   no_autocomplete Tab completion in the REPL
FM1_CUT ?=
CUT_UNITS_factory_voices = app/fm_factory.c
CUT_UNITS_factory_songs = app/presets.c
CUT_UNITS_transfer = app/transfer.c
FM1_STOCK_UNITS := $(filter-out $(foreach c,$(FM1_CUT),$(CUT_UNITS_$(c))),$(FM1_STOCK_UNITS))
SRC_C += $(addprefix cuts/,$(addsuffix .c,$(filter-out status_screen,$(FM1_CUT))))
ifneq ($(filter no_autocomplete,$(FM1_CUT)),)
$(BUILD)/shared/readline/readline.o: CFLAGS += -Dmp_repl_autocomplete=fm1_no_autocomplete
endif
ifneq ($(filter status_screen,$(FM1_CUT)),)
CFLAGS += -DFM1_STATUS_SCREEN=0
SRC_C := $(filter-out text.c,$(SRC_C))
endif

# Build the MicroPython core natively with short (4-byte) calls instead of the
# SDK's LTO + 6-byte long calls: ~3.3 KB smaller. The core never calls the
# SDK's SRAM-resident code, and the linker rejects any call that does not
# reach ("relocation truncated"), so this cannot fail silently. Port files and
# app units call SRAM code and keep the SDK's settings. It only pays off with
# the compiler included; the bytecode-only build is ~0.9 KB smaller with LTO.
FM1_CORE_SHORT_CALLS ?= $(FM1_REPL)
ifeq ($(FM1_CORE_SHORT_CALLS),1)
CORE_O = $(PY_O) $(filter $(BUILD)/shared/%,$(OBJ))
$(CORE_O): private CFLAGS := $(subst -pi32v2-large-program=true,-pi32v2-large-program=false,$(CFLAGS)) -fno-lto $(FM1_CORE_CFLAGS)
endif

# Official FM1 Open app units, compiled exactly as Build.ps1 does. transfer.c's
# SysEx hook is renamed so the REPL can see SysEx first (main.c).
STOCK_OBJ = $(addprefix $(BUILD)/stock/,$(FM1_STOCK_UNITS:.c=.o)) $(BUILD)/stock/build_identity.o
STOCK_DEFS_app/transfer = -Dfm1_app_sysex=fm1_stock_sysex

$(BUILD)/stock/%.o: $(FM1)/%.c
	$(ECHO) "CC $<"
	$(Q)mkdir -p $(dir $@)
	$(Q)$(CC) $(SDK_CFLAGS) $(SDK_APP_CFLAGS) $(call sdk_app_flags,$*) $(STOCK_DEFS_$*) -c $< -o $@

PORT_SOURCES = $(filter-out shared/%,$(SRC_C)) fm1_port.h mpconfigport.h $(BOARD_DIR)/mpconfigboard.h
$(BUILD)/stock/build_identity.c: $(PORT_SOURCES)
	$(Q)mkdir -p $(dir $@)
	$(Q)python3 tools/gen_identity.py $(FM1) $(PORT_SOURCES) > $@

$(BUILD)/stock/build_identity.o: $(BUILD)/stock/build_identity.c
	$(Q)$(CC) $(SDK_CFLAGS) -c $< -o $@

$(BUILD)/linker.ld: $(FM1)/sdk/config/linker.ld.in
	$(call sdk_linker,$<,$@)

all: $(BUILD)/firmware.elf size

$(BUILD)/firmware.elf: $(OBJ) $(STOCK_OBJ) $(BUILD)/linker.ld
	$(ECHO) "LINK $@"
	$(Q)$(LD) $(SDK_LDFLAGS) $(LDFLAGS_EXTRA) -o $@ $(OBJ) $(STOCK_OBJ) $(SDK_LIBS) -T$(BUILD)/linker.ld -M=$(BUILD)/firmware.map > /dev/null

size: $(BUILD)/firmware.elf
	$(Q)python3 tools/fm1_size.py $(OBJCOPY) $<
	$(Q)python3 tools/fm1_check.py $(NM) $< $(BUILD)/firmware.map $(FM1)

# Installable update package (same format and bytes as M-VAVE's Package.cs).
package: $(BUILD)/firmware.fwsc
$(BUILD)/firmware.fwsc: $(BUILD)/firmware.elf
	$(Q)python3 tools/fm1_check.py $(NM) $< $(BUILD)/firmware.map $(FM1)
	$(Q)python3 tools/fm1_package.py $(OBJCOPY) $< $(FM1) $@
	$(ECHO) "Package: $@"

.PHONY: all size package

include $(TOP)/py/mkrules.mk
