# Shared compiler/linker settings for linking against M-VAVE's FM1 SDK
# (ref/fm1_open). Mirrors sdk/Build.ps1 from FM1 Open V14.
# Expects FM1 (path to fm1_open) and BIN (toolchain bin dir).

SDK_INC := sdk/include sdk/include/libc app/synth sdk/config app app/board

SDK_CFLAGS := -target pi32v2 -integrated-as -mcpu=r3 -mfprev1 -Wuninitialized \
	-Wno-invalid-noreturn -fno-common -flto -fallow-pointer-null -fprefer-gnu-section \
	-femulated-tls -Wno-shift-negative-value -Wframe-larger-than=2560 -fms-extensions \
	-fno-unwind-tables -ffunction-sections -fdata-sections -fmessage-length=0 \
	-cl-single-precision-constant -mllvm -pi32v2-large-program=true -D__GCC_PI32V2__ -O2 \
	$(addprefix -I$(FM1)/,$(SDK_INC))

# Extra flags every official app unit gets.
SDK_APP_CFLAGS := -fwrapv -fno-fast-math -ffp-contract=off

# Per-unit flags from Build.ps1. $(1) is the path stem, e.g. app/screen.
SDK_NOLTO := app/screen app/transfer app/midi_router
SDK_OZ := app/project app/transfer app/samples app/screen app/presets app/midi_router app/fm_factory app/fm_library
sdk_app_flags = $(if $(filter $(1),$(SDK_NOLTO)),-fno-lto) \
	$(if $(filter $(1),app/board/panel),-fno-lto -fno-pic) \
	$(if $(filter $(1),$(SDK_OZ)),-Oz) \
	$(if $(filter $(1),app/screen),-fno-inline-functions)

SDK_LDFLAGS := --plugin $(BIN)/LLVMgold.so -flto \
	--plugin-opt=-pi32v2-always-use-itblock=false --plugin-opt=-enable-ipra=true \
	--plugin-opt=-pi32v2-merge-max-offset=4096 --plugin-opt=-pi32v2-enable-simd=true --plugin-opt=mcpu=r3 \
	--plugin-opt=-global-merge-on-const --plugin-opt=-inline-threshold=5 --plugin-opt=-inline-max-allocated-size=32 \
	--plugin-opt=-inline-normal-into-special-section=true \
	--plugin-opt=-dont-used-symbol-list=malloc,free,sprintf,printf,puts,putchar \
	--plugin-opt=-pi32v2-enable-rep-memop --plugin-opt=-emulated-tls --sort-common \
	--plugin-opt=-pi32v2-large-program=$(or $(FM1_LARGE_PROGRAM),true) --plugin-opt=-pi32v2-csync-before-rti=true \
	--gc-sections --undefined=connectivity_wl82_bluetooth_start \
	--undefined=bt_get_local_name --undefined=bt_get_mac_addr \
	$(if $(filter 0,$(FM1_BT_AUDIO)),,--undefined=audio_app_bluetooth_open)

# The engine archive must be linked whole; libc/compiler-rt come from the SDK.
SDK_LIBS = --start-group --whole-archive $(FM1)/sdk/lib/libfm1_engine.a --no-whole-archive \
	$(EXTRA_LIBS) $(FM1)/sdk/lib/libc.a $(FM1)/sdk/lib/libcompiler_rt.a --end-group

# Instantiate linker.ld.in the way Build.ps1 does.
define sdk_linker
	@mkdir -p $(dir $(2))
	sed -e 's/@SBC_DECODER@/$(if $(filter 0,$(FM1_BT_AUDIO)),,sbc_decoder)/' -e 's/@ACL_TX_EXTRA@/ + 1024/' -e 's/@ACL_RX_EXTRA@/ + 4096/' $(1) > $(2)
endef
