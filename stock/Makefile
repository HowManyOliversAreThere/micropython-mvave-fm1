# Reference build of M-VAVE's official FM1 Open firmware (ref/fm1_open) with
# the JieLi *Linux* toolchain, mirroring sdk/Build.ps1. Used to check that the
# Linux toolchain links the SDK and to get a baseline image size.
#   ../tools/dock make -C stock
.DEFAULT_GOAL := all
FM1 ?= $(abspath ../ref/fm1_open)
BUILD ?= build
BIN ?= /jieli/pi32v2/bin
CC = $(BIN)/clang
LD = $(BIN)/ld
NM = $(BIN)/nm
OBJCOPY = $(BIN)/objcopy

include ../ports/fm1/sdk.mk

SRCS := $(sort $(shell cd $(FM1) && find app -name '*.c' -not -path 'app/synth/*'))
ifdef NOSCREEN
SRCS := $(filter-out app/screen.c,$(SRCS))
BUILD := build-noscreen
endif
OBJS := $(addprefix $(BUILD)/,$(SRCS:.c=.o)) $(BUILD)/build_identity.o
ifdef NOSCREEN
OBJS += $(BUILD)/noscreen.o
$(BUILD)/noscreen.o: stub/noscreen.c
	@mkdir -p $(dir $@)
	$(CC) $(SDK_CFLAGS) -fno-lto -c $< -o $@
endif

all: $(BUILD)/stock.elf size

$(BUILD)/%.o: $(FM1)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(SDK_CFLAGS) $(SDK_APP_CFLAGS) $(call sdk_app_flags,$*) -c $< -o $@

$(BUILD)/build_identity.c:
	@mkdir -p $(BUILD)
	python3 ../ports/fm1/tools/gen_identity.py $(FM1) > $@

$(BUILD)/build_identity.o: $(BUILD)/build_identity.c
	$(CC) $(SDK_CFLAGS) -c $< -o $@

$(BUILD)/stock.elf: $(OBJS) $(BUILD)/linker.ld
	$(LD) $(SDK_LDFLAGS) -o $@ $(OBJS) $(SDK_LIBS) -T$(BUILD)/linker.ld -M=$(BUILD)/stock.map > /dev/null

$(BUILD)/linker.ld: $(FM1)/sdk/config/linker.ld.in
	$(call sdk_linker,$<,$@)

size: $(BUILD)/stock.elf
	python3 ../ports/fm1/tools/fm1_size.py $(OBJCOPY) $<

.PHONY: all size
