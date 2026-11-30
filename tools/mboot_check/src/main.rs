// Runs m-bootloader's own start-up checks (ref/m-bootloader/rust/src/formats.rs,
// unmodified) on a flash.bin extracted from a .fwsc package: the checks its
// "checked start" makes before it will start a firmware.
#![allow(dead_code, unexpected_cfgs, unused_imports)]
#[path = "../../../ref/m-bootloader/rust/src/formats.rs"]
mod formats;
use formats::*;

struct Image(Vec<u8>);
impl Flash for Image {
    fn capacity(&self) -> u32 {
        self.0.len() as u32
    }
    fn read_inside(&self, address: u32, dst: &mut [u8]) -> bool {
        let a = address as usize;
        dst.copy_from_slice(&self.0[a..a + dst.len()]);
        true
    }
}

fn main() {
    let path = std::env::args().nth(1).expect("usage: mboot_check flash.bin");
    let mut bytes = std::fs::read(&path).expect("read flash.bin");
    // The package image starts at flash 0; the rest of the 1 MiB chip is erased.
    let image_len = bytes.len();
    bytes.resize(0x100000, 0xff);
    let f = Image(bytes);
    let mut fail = false;
    let mut check = |ok: bool, what: &str| {
        println!("{} {}", if ok { "ok  " } else { "FAIL" }, what);
        fail |= !ok;
    };

    check(image_len % 4096 == 0 && image_len > 0x4000 && image_len <= 0xff000,
        &format!("flash.bin is whole sectors in (0x4000, 0xFF000]: {:#x}", image_len));
    let mut header = Header::EMPTY;
    check(header_read(&f, &mut header), "flash header");
    let (mut config, mut raw) = (Record::EMPTY, [0u8; 32]);
    let found = top_find(&f, b"isd_config.ini", &mut config, &mut raw);
    check(found, "isd_config.ini record");
    let mut work = [0u8; WORK_SIZE];
    let len = config.length as usize;
    let key = if found && len <= WORK_SIZE && f.read(config.address, &mut work[..len]) {
        check(crc16(0, &work[..len]) == config.data_crc, "isd_config.ini CRC");
        chipkey(work.first_chunk().unwrap())
    } else {
        None
    };
    check(key.is_some(), &format!("chip key: {:04x?}", key));
    let mut app = App::EMPTY;
    let mounted = app_mount(&f, key.unwrap_or(0), &mut app, &mut header);
    check(mounted, &format!("app mounts: base {:#x}, entry {:#x}, {} files", app.base, app.entry, app.file_count));
    for r in &app.files[..app.file_count as usize] {
        println!("     file at +{:#x}, {} bytes, crc {:04x}", r.address, r.length, r.data_crc);
    }
    let state = app_check(&f, &mut app, &mut work);
    check(state == AppState::Ok, &format!("file CRCs: {}", ["app not found", "ok", "bad CRC", "incomplete"][state as usize]));
    // MIDI mode refuses a package unless 0x4000 decrypts under the chip key.
    let mut first = [0u8; 32];
    check(app_read(&f, 0x4000, key.unwrap_or(0), 0, &mut first) && first[..2] != [0xff, 0xff],
        "record at 0x4000 reads under the chip key");
    std::process::exit(fail as i32);
}
