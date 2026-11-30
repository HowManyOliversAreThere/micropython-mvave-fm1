// The filesystem's block device: the last FM1_FS_BYTES of the user partition.
//
// The user partition ends where the flash's settings area begins, at the same
// physical address in every layout (FM1_SAMPLE_GIVE moves only its start), so
// the filesystem stays put when the app slot changes size. The app units'
// projects, samples, DX7 library and tuning end before it (the Makefile
// shrinks GROOVE_SAMPLE_BYTES by FM1_FS_BYTES).
//
// fm1.Flash() is a MicroPython block device with the extended interface that
// littlefs uses (offsets within a block, erase through ioctl). The SDK's
// flash calls are control-task only; MicroPython runs in the control task.
#include "py/runtime.h"
#include "py/mperrno.h"
#include "extmod/vfs.h"
#include "extmod/vfs_lfs.h"

#include "fm1.h"
#include "fm1_port.h"

#if FM1_FS_BYTES

#define BLOCK FM1_FLASH_SECTOR_BYTES
#define BLOCKS (FM1_FS_BYTES / BLOCK)

typedef struct {
    mp_obj_base_t base;
} fm1_flash_obj_t;

static uint32_t fs_base(void) {
    uint32_t size = fm1_flash_size();
    if (size < FM1_FS_BYTES) {
        mp_raise_OSError(MP_EIO);
    }
    return size - FM1_FS_BYTES;
}

static void check(int r) {
    if (r != FM1_FLASH_OK) {
        mp_raise_OSError(r == FM1_FLASH_INVALID ? MP_EINVAL : MP_EIO);
    }
}

// Offset of `len` bytes at block + off, refusing anything outside the region.
static uint32_t region(mp_obj_t block_in, mp_obj_t off_in, size_t len) {
    mp_int_t block = mp_obj_get_int(block_in);
    mp_int_t off = off_in == MP_OBJ_NULL ? 0 : mp_obj_get_int(off_in);
    uint64_t at = (uint64_t)block * BLOCK + off;
    if (block < 0 || off < 0 || at + len > FM1_FS_BYTES) {
        mp_raise_OSError(MP_EINVAL);
    }
    return fs_base() + (uint32_t)at;
}

static mp_obj_t fm1_flash_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    mp_arg_check_num(n_args, n_kw, 0, 0, false);
    fm1_flash_obj_t *self = mp_obj_malloc(fm1_flash_obj_t, type);
    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t fm1_flash_readblocks(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(args[2], &buf, MP_BUFFER_WRITE);
    uint32_t at = region(args[1], n_args > 3 ? args[3] : MP_OBJ_NULL, buf.len);
    check(fm1_flash_read(at, buf.buf, buf.len));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_flash_readblocks_obj, 3, 4, fm1_flash_readblocks);

static mp_obj_t fm1_flash_writeblocks(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(args[2], &buf, MP_BUFFER_READ);
    uint32_t at = region(args[1], n_args > 3 ? args[3] : MP_OBJ_NULL, buf.len);
    if (n_args == 3) {
        // Simple interface: whole blocks, erased first.
        for (uint32_t e = at; e < at + buf.len; e += BLOCK) {
            check(fm1_flash_erase(e));
        }
    }
    check(fm1_flash_write(at, buf.buf, buf.len));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(fm1_flash_writeblocks_obj, 3, 4, fm1_flash_writeblocks);

static mp_obj_t fm1_flash_ioctl(mp_obj_t self_in, mp_obj_t cmd_in, mp_obj_t arg_in) {
    switch (mp_obj_get_int(cmd_in)) {
        case MP_BLOCKDEV_IOCTL_INIT:
        case MP_BLOCKDEV_IOCTL_DEINIT:
        case MP_BLOCKDEV_IOCTL_SYNC:
            return MP_OBJ_NEW_SMALL_INT(0);
        case MP_BLOCKDEV_IOCTL_BLOCK_COUNT:
            return MP_OBJ_NEW_SMALL_INT(BLOCKS);
        case MP_BLOCKDEV_IOCTL_BLOCK_SIZE:
            return MP_OBJ_NEW_SMALL_INT(BLOCK);
        case MP_BLOCKDEV_IOCTL_BLOCK_ERASE:
            check(fm1_flash_erase(region(arg_in, MP_OBJ_NULL, BLOCK)));
            return MP_OBJ_NEW_SMALL_INT(0);
        default:
            return mp_const_none;
    }
}
static MP_DEFINE_CONST_FUN_OBJ_3(fm1_flash_ioctl_obj, fm1_flash_ioctl);

static const mp_rom_map_elem_t fm1_flash_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_readblocks), MP_ROM_PTR(&fm1_flash_readblocks_obj) },
    { MP_ROM_QSTR(MP_QSTR_writeblocks), MP_ROM_PTR(&fm1_flash_writeblocks_obj) },
    { MP_ROM_QSTR(MP_QSTR_ioctl), MP_ROM_PTR(&fm1_flash_ioctl_obj) },
};
static MP_DEFINE_CONST_DICT(fm1_flash_locals, fm1_flash_locals_table);

MP_DEFINE_CONST_OBJ_TYPE(
    fm1_flash_type,
    MP_QSTR_Flash,
    MP_TYPE_FLAG_NONE,
    make_new, fm1_flash_make_new,
    locals_dict, &fm1_flash_locals
    );

// Mount the filesystem at / (making it first if it does not mount), then
// change to it. Called at every (soft) start, before boot.py and main.py.
void fm1_fs_mount(void) {
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_obj_t bdev = fm1_flash_make_new(&fm1_flash_type, 0, 0, NULL);
        mp_obj_t lfs_args[3] = { bdev, MP_OBJ_NEW_QSTR(MP_QSTR_mtime), mp_const_false };
        mp_obj_t vfs;
        nlr_buf_t nlr2;
        if (nlr_push(&nlr2) == 0) {
            vfs = MP_OBJ_TYPE_GET_SLOT(&mp_type_vfs_lfs2, make_new)(&mp_type_vfs_lfs2, 1, 1, lfs_args);
            nlr_pop();
        } else {
            // Not a filesystem yet (a fresh install): make one.
            mp_printf(&mp_plat_print, "MPY: making the filesystem (%u KiB)\r\n", FM1_FS_BYTES / 1024);
            mp_obj_t mkfs = mp_load_attr(MP_OBJ_FROM_PTR(&mp_type_vfs_lfs2), MP_QSTR_mkfs);
            mp_call_function_1(mkfs, bdev);
            vfs = MP_OBJ_TYPE_GET_SLOT(&mp_type_vfs_lfs2, make_new)(&mp_type_vfs_lfs2, 1, 1, lfs_args);
        }
        mp_obj_t mount_args[2] = { vfs, MP_OBJ_NEW_QSTR(MP_QSTR__slash_) };
        mp_vfs_mount(2, mount_args, (mp_map_t *)&mp_const_empty_map);
        MP_STATE_VM(vfs_cur) = MP_STATE_VM(vfs_mount_table);
        nlr_pop();
    } else {
        mp_printf(&mp_plat_print, "MPY: no filesystem: ");
        mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
    }
}

#endif
