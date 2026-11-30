#!/usr/bin/env python3
"""Post-link checks for an FM1 firmware ELF, ported from Test-Firmware in
M-VAVE's sdk/Build.ps1 (FM1 Open V14). Run before packaging anything for a
device: these are the SDK vendor's own guards for a bootable image.

usage: fm1_check.py NM ELF MAP FM1_OPEN_DIR
Exit status 1 with a message on the first failed check.
"""
import json, os, re, struct, subprocess, sys

def fail(msg):
    print('FM1 check FAILED: ' + msg)
    sys.exit(1)

def main():
    nm, elf, map_path, fm1 = sys.argv[1:5]
    out = subprocess.run([nm, '--print-size', elf], check=True, capture_output=True, text=True).stdout
    info, heap, usb_midi = {}, {}, False
    for line in out.splitlines():
        m = re.match(r'^([0-9a-fA-F]+)[ \t]+(([0-9a-fA-F]+)[ \t]+)?([A-Za-z])[ \t]+(.+)$', line)
        if not m:
            continue
        name, addr, kind = m.group(5), int(m.group(1), 16), m.group(4)
        size = int(m.group(3), 16) if m.group(3) else None
        info[name] = (addr, size, kind)
        if re.match(r'^(__fat_|fat_sdfile_fat_ops$|jl_fat_vfs_ops$|nor_sdfile_vfs_ops$|sdfile_ext_vfs_ops$)', name):
            fail('unused filesystem entered the fixed Flash runtime: ' + name)
        if name.startswith('lv_'):
            fail('unexpected LVGL runtime: ' + name)
        if re.search(r'usb.*midi|midi.*usb', name):
            usb_midi = True

    regs = [('initcall', 4, 4), ('early_initcall', 16, 4), ('late_initcall', 4, 4),
            ('platform_initcall', 4, 4), ('module_initcall', 4, 4), ('sys_event_handler', 12, 12),
            ('syscfg_ops', 84, 28), ('lp_target', 72, 8), ('sys_cpu_timer', 16, 16),
            ('clock_critical_handler', 16, 8), ('vfs_ops', 120, 120),
            ('audio_decoder', 56, 56), ('audio_hwaccel', 32, 32)]
    for name, minimum, unit in regs:
        b, e = '_%s_begin' % name, '_%s_end' % name
        if b not in info or e not in info:
            b, e = name + '_begin', name + '_end'
        if b not in info or e not in info:
            fail('runtime registration range missing: ' + name)
        size = info[e][0] - info[b][0]
        if size < minimum or size % unit or (name == 'vfs_ops' and size != 120):
            fail('runtime registration table invalid: ' + name)

    required = ['fm1_r_7919135c9963', 'fm1_r_1f449c2c7b8f', 'vSoftwareInterruptISR', 'fm1_r_e7d3da61dac2',
        'fm1_r_1993f9b103e3', 'fm1_r_05431712fb7b', 'fm1_update_init', 'fm1_update_message', 'fm1_update_busy',
        'fm1_build_id', 'fm1_flash_init', 'sdfile_vfs_ops', 'sdfile_init', 'syscfg_vm_init', 'syscfg_btif_init',
        'wifi_get_xosc', 'wifi_get_mcs_dgain', 'wifi_get_pa_trim_data', 'connectivity_wl82_bluetooth_start',
        'ble_profile_init', 'att_server_init', 'fm1_ble_set_role', 'fm1_ble_scan', 'fm1_ble_connect',
        'fm1_ble_disconnect', 'fm1_ble_get_status', 'fm1_ble_get_device', 'audio_app_usb_microphone_enable',
        'audio_app_usb_speaker_enable', 'connectivity_audio_usb_microphone_enable',
        'connectivity_audio_usb_speaker_enable', 'audio_app_bluetooth_open', 'sbc_decoder', 'sbc_hwaccel',
        'avdtp_packet_handler', 'bt_get_local_name', 'bt_get_mac_addr', 'fm1_bluetooth_configure',
        'fm1_bluetooth_get_status', 'groove_tuning_capture', 'groove_tuning_apply', 'groove_project_apply_edit']
    for name in required:
        if name not in info:
            fail('required runtime symbol absent: ' + name)
    for name in ('sdp_send_cmd_iotl', 'sdp_master_packet_handler', 'gatt_client_discover_primary_services_by_uuid128'):
        if name not in info or info[name][2] not in 'TtNn' or not info[name][1] or info[name][1] <= 16:
            fail('Bluetooth discovery implementation missing or stubbed: ' + name)
    # Application callbacks must be real definitions, not the SDK's weak defaults.
    for name in ('fm1_r_dee1ea411566', 'fm1_r_d16405f329ed', 'fm1_r_f03cc16d330d', 'fm1_r_1993f9b103e3',
                 'fm1_io_trs_midi_enabled', 'fm1_r_05431712fb7b', 'fm1_r_0aa010fe1de1', 'fm1_r_33d5e5b63b6b',
                 'fm1_app_sysex'):
        if name not in info or info[name][2] not in 'TNtn' or not info[name][1]:
            fail('application callback was lost or replaced by a weak default: ' + name)
    if info['fm1_build_id'][1] != 32:
        fail('build identity must be exactly 32 bytes')
    if info.get('fm1_update_identity', (0, 0))[1] != 27:
        fail('update identity must be exactly 27 bytes')
    if not usb_midi:
        fail('USB MIDI runtime is missing')
    for name in ('CurrentTCB', 'highCurrentTCB', 'xIdleTaskHandle'):
        if name not in info or info[name][1] != 4:
            fail('platform RTOS ABI is invalid: ' + name)
    for name in ('__rt_local_irq_disable', '__rt_local_irq_enable', 'bt_lock_cnt', 'fm1_r_83b2de623a96',
                 'fm1_r_c327ea18da09', 'cpuSuspend', 'audio_app_worker', 'edr_name', 'ble_name',
                 'a2dp_source_event_handler', 'a2dp_source_sbc_codec', 'hfp_profile_init', 'hfp_ag_profile_init',
                 'spp_user_send_data', 'avrcp_player_event', 'hid_diy_regiest_callback', 'obex_connection_req',
                 'pan_cmd_io_ctrl', 'gatt_client_discover_primary_services', 'ancs_client_init', 'ams_client_init',
                 'sdio_host_init', 'wl30_sdio_claim_irq', 'wl30_sdio_release_irq', 'wifi_on', 'wifi_off',
                 'wifi_rx_task', 'wifi_tx_task', 'ui_yuv420_to_rgb565_pairs', 'ui_tiny_ttf_pack_scanline'):
        if name in info:
            fail('unsupported platform runtime entered FM1: ' + name)

    text = open(map_path, errors='replace').read()
    if 'libfm1_engine.a(' not in text:
        fail('fixed native SDK archive missing')
    for name in ('libfm1_runtime.a(', '/system.a(', 'audio_server.a(', 'media_app.a(', 'btstack.a(',
                 'lib_ui.a(', 'libjpeg_decode_only.a('):
        if name in text:
            fail('unsupported FM1 link input: ' + name)
    acl = {}
    for d in ('tx', 'rx'):
        b, e = 'acl_%s_pool' % d, 'acl_%s_pool_end' % d
        if b not in info or e not in info:
            fail('required controller pool missing: ' + b)
        acl[d] = info[e][0] - info[b][0]
    if acl['tx'] < 1024 or acl['rx'] < 4096:
        fail('classic ACL pools too small')
    m = re.search(r'0x([0-9a-fA-F]+)[^\r\n]*_MALLOC_SIZE[ ]*=', text)
    if not m:
        fail('cannot find runtime heap in link map')
    heap_bytes = int(m.group(1), 16)
    if heap_bytes < 49152:
        fail('runtime heap is %d bytes; need at least 49152' % heap_bytes)

    synth = json.load(open(os.path.join(fm1, 'sdk/synth.json'), encoding='utf-8'))
    extra = ['groove_sequence_render', 'groove_sequence_clock', 'groove_sequence_position',
        'groove_sequence_transport', 'fm1_sea_decode_groups', 'fm1_codec_sea_mono_s16_run'] + \
        list(synth['sram_required']) + ['synth_dx7_render', 'synth_dx7_midi', 'synth_dx7_key', 'fm1_dx7_panic',
        'fm_exp2_fixed', 'bass303_bank_render', 'bass303_bank_key', 'bass303_bank_set', 'drum808_kit_render',
        'drum808_kit_trigger', 'psg_render', 'psg_key', 'psg_midi', 'psg_panic', 'psg_set', 'psg_get',
        'pluck_render', 'pluck_key', 'pluck_midi', 'pluck_panic', 'pluck_set', 'pluck_get', 'fm1_mix128',
        'fm1_mix_mono_stereo128', 'fm1_bus_output128', 'fm1_master_mix128', 'fm1_master_gain', 'fm1_declick128',
        'fm1_render_begin', 'fm1_render_end', 'synth_dx7_active', 'bass303_bank_active', 'drum808_kit_active',
        'psg_active', 'pluck_active', 'sampledrum_active', 'synth_dx7_limit', 'psg_limit', 'pluck_limit',
        'sampledrum_limit', 'bass303_advance_idle', 'fm1_send128', 'fm1_fx_render', 'fm1_fx_clear',
        'fm1_fx_active', 'sampledrum_render', 'sampledrum_trigger', 'sampledrum_panic', 'psg_active_chips']
    callbacks = ['fm1_r_e7d3da61dac2', 'fm1_r_1993f9b103e3', 'fm1_r_05431712fb7b', 'fm1_r_ffe3f82683f6',
        'fm1_audio_irq', 'fm1_flash_worker_prepare', 'fm1_r_7e12ed19990d', 'fm1_r_74310ca1fed9',
        'fm1_engine_render', 'fm1_engine_output_level', 'fm1_audio_copy', 'fm1_output_mix', 'fm1_usb_audio_read',
        'fm1_bluetooth_audio_read', 'fm1_usb_audio_write', 'connectivity_audio_get_speaker_volume',
        'connectivity_audio_get_mic_volume'] + extra
    callbacks += [n for n in list(synth.get('sram_optional', [])) + list(synth.get('native_sram_optional', [])) if n in info]
    callbacks += ['cpu_enter_sfc_critical', 'cpu_exit_sfc_critical', 'enter_spi_code', 'exit_spi_code',
                  'fm1_r_da3931a5b7a8', 'sfc_drop_cache']
    callbacks += [n for n in ('audio_app_usb_mix', 'audio_app_usb_record', 'audio_app_usb_replace_input',
        'render_stereo', 'effects_render', 'effects_sample', 'sequence_event', 'clock_publish',
        'groove_arp_event', 'groove_arp_running', 'engine_note') if n in info]
    if info.get('fm1_r_0aa010fe1de1', (0,))[0] > 0:
        callbacks.append('fm1_r_0aa010fe1de1')
        if info.get('fm1_r_33d5e5b63b6b', (0,))[0] > 0:
            callbacks.append('fm1_r_33d5e5b63b6b')
    for name in callbacks:
        if name not in info:
            fail('audio callback absent: ' + name)
        if not 0x01c00000 <= info[name][0] < 0x01c80000:
            fail('audio callback is outside internal SRAM: ' + name)
    for name in ('fm1_input_tick', 'fm1_panel_irq', 'fm1_scan_decode', 'fm1_key_pin', 'fm1_encoder_pin',
                 'fm1_quadrature'):
        if name not in info or not 0x01c00000 <= info[name][0] < 0x01c80000:
            fail('panel scan code or wiring table is outside internal SRAM: ' + name)

    data = open(elf, 'rb').read()
    if data[:6] != b'\x7fELF\x01\x01':
        fail('expected ELF32 little endian')
    entry = struct.unpack_from('<I', data, 24)[0]
    if entry != 0x02000120 or info.get('_start', (0,))[0] != entry or info.get('_text_rodata_begin', (0,))[0] != entry:
        fail('startup must match the fixed ROM entry and the first packaged instruction')
    shoff, = struct.unpack_from('<I', data, 32)
    stride, count, stridx = struct.unpack_from('<HHH', data, 46)
    str_off, = struct.unpack_from('<I', data, shoff + stridx * stride + 16)
    app = 0
    for i in range(count):
        h = shoff + i * stride
        name_off, typ, flags, addr, off, size = struct.unpack_from('<IIIIII', data, h)
        if not (flags & 2) or not size:
            continue
        name = data[str_off + name_off:data.index(b'\0', str_off + name_off)].decode()
        if not re.match(r'^\.(text|data|bss|ram0_data|ram0_bss|boot_info|cache_ram_data|cache_ram_bss)$', name):
            fail('unsupported allocated section: ' + name)
        if typ != 8:
            if name in ('.text', '.data', '.ram0_data', '.cache_ram_data'):
                app += size
            elif name != '.boot_info':
                fail('allocated section is not covered by FM1 packaging: ' + name)
    print('FM1 checks passed: %d-byte app image, %d-byte runtime heap, audio/panel code in SRAM' % (app, heap_bytes))

main()
