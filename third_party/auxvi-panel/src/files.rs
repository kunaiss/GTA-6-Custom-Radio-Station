//! A file of the PC mapped into memory: its pages are read when they are looked at, and cost nothing before.

use std::ffi::c_void;

pub struct Mapped {
    at: *const u8,
    size: usize,
}

// Only read, and never unmapped while it is held.
unsafe impl Send for Mapped {}
unsafe impl Sync for Mapped {}

impl Mapped {
    pub fn open(path: &str) -> Option<Mapped> {
        const GENERIC_READ: u32 = 0x8000_0000;
        const SHARE_ALL: u32 = 7;
        const OPEN_EXISTING: u32 = 3;
        const PAGE_READONLY: u32 = 2;
        const FILE_MAP_READ: u32 = 4;
        const NONE: isize = -1;
        let name: Vec<u16> = path.encode_utf16().chain([0]).collect();
        unsafe {
            let file = CreateFileW(name.as_ptr(), GENERIC_READ, SHARE_ALL, std::ptr::null(), OPEN_EXISTING, 0, 0);
            if file == NONE {
                return None;
            }
            let mut size = 0i64;
            let mapping = if GetFileSizeEx(file, &mut size) != 0 && size > 0 { CreateFileMappingW(file, std::ptr::null(), PAGE_READONLY, 0, 0, std::ptr::null()) } else { 0 };
            let at = if mapping != 0 { MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) } else { std::ptr::null() };
            // The view keeps the file open by itself.
            if mapping != 0 {
                CloseHandle(mapping);
            }
            CloseHandle(file);
            (!at.is_null()).then_some(Mapped { at: at.cast(), size: size as usize })
        }
    }

    pub fn bytes(&self) -> &[u8] {
        unsafe { std::slice::from_raw_parts(self.at, self.size) }
    }
}

impl Drop for Mapped {
    fn drop(&mut self) {
        unsafe { UnmapViewOfFile(self.at.cast()) };
    }
}

#[link(name = "kernel32")]
unsafe extern "system" {
    fn CreateFileW(name: *const u16, access: u32, share: u32, security: *const c_void, how: u32, flags: u32, template: isize) -> isize;
    fn GetFileSizeEx(file: isize, size: *mut i64) -> i32;
    fn CreateFileMappingW(file: isize, security: *const c_void, protect: u32, high: u32, low: u32, name: *const u16) -> isize;
    fn MapViewOfFile(mapping: isize, access: u32, high: u32, low: u32, size: usize) -> *const c_void;
    fn UnmapViewOfFile(at: *const c_void) -> i32;
    fn CloseHandle(handle: isize) -> i32;
}
