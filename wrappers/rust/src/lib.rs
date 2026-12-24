//! Safe, zero-dependency Rust wrapper for the **Dogging God 89 Library (`libdglib`)**.
//!
//! Provides idiomatic RAII wrappers over `libdglib`'s C ABI including native
//! `wchar_t` Unicode regex (`RegexW`), narrow regex (`Regex`), cryptographic
//! hashes & GUIDs (`Hash`), strong & phonetic password generation (`Password`),
//! aeronautical E6B calculations (`E6b`), string buffers (`Sbuf`), and sorting (`Sort`).

pub mod ffi;

use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::ptr;

/// Converts a Rust `&str` into a NUL-terminated native C `wchar_t` vector
/// (UTF-16 on Windows NT, UTF-32 on POSIX).
pub fn to_wide(s: &str) -> Vec<ffi::WChar> {
    #[cfg(windows)]
    {
        s.encode_utf16().chain(std::iter::once(0)).collect()
    }
    #[cfg(not(windows))]
    {
        s.chars()
            .map(|c| c as ffi::WChar)
            .chain(std::iter::once(0))
            .collect()
    }
}

/// Converts a native C `wchar_t` slice (stopping at NUL if present) into a Rust `String`.
pub fn from_wide_slice(w: &[ffi::WChar]) -> String {
    let end = w.iter().position(|&c| c == 0).unwrap_or(w.len());
    #[cfg(windows)]
    {
        String::from_utf16_lossy(&w[..end])
    }
    #[cfg(not(windows))]
    {
        w[..end]
            .iter()
            .map(|&c| char::from_u32(c as u32).unwrap_or('\u{FFFD}'))
            .collect()
    }
}

/// RAII teardown guard calling `dglib_shutdown()` when dropped.
pub struct LibraryGuard;

impl LibraryGuard {
    pub fn new() -> Self {
        LibraryGuard
    }
}

impl Default for LibraryGuard {
    fn default() -> Self {
        Self::new()
    }
}

impl Drop for LibraryGuard {
    fn drop(&mut self) {
        unsafe { ffi::dglib_shutdown() };
    }
}

/// Library metadata helpers.
pub fn library_name() -> String {
    unsafe { CStr::from_ptr(ffi::libdglib_getname(ptr::null_mut())) }
        .to_string_lossy()
        .into_owned()
}

pub fn library_version() -> String {
    unsafe { CStr::from_ptr(ffi::libdglib_getversion(ptr::null_mut())) }
        .to_string_lossy()
        .into_owned()
}

pub fn library_description() -> String {
    unsafe { CStr::from_ptr(ffi::libdglib_getdescription(ptr::null_mut())) }
        .to_string_lossy()
        .into_owned()
}

// =========================================================================
// Pluggable Global Allocator (dgalloc.h)
// =========================================================================

pub struct Alloc;

impl Alloc {
    pub fn init() {
        unsafe { ffi::dg_alloc_init() };
    }

    pub fn set(alloc: Option<&ffi::dg_allocator>) {
        let p = match alloc {
            Some(a) => a as *const ffi::dg_allocator,
            None => ptr::null(),
        };
        unsafe { ffi::dg_alloc_set(p) };
    }

    pub fn set_hooks(
        malloc_fn: ffi::dg_malloc_fn,
        calloc_fn: ffi::dg_calloc_fn,
        realloc_fn: ffi::dg_realloc_fn,
        free_fn: ffi::dg_free_fn,
    ) {
        unsafe { ffi::dg_alloc_set_hooks(malloc_fn, calloc_fn, realloc_fn, free_fn) };
    }

    pub fn get() -> ffi::dg_allocator {
        let mut out = ffi::dg_allocator::default();
        unsafe { ffi::dg_alloc_get(&mut out) };
        out
    }

    pub fn reset() {
        unsafe { ffi::dg_alloc_reset() };
    }

    pub fn is_custom() -> bool {
        unsafe { ffi::dg_alloc_is_custom() != 0 }
    }
}

// =========================================================================
// Slab-pooled string buffer (sbuf.h)
// =========================================================================

pub struct Sbuf {
    raw: *mut ffi::sbuf,
}

impl Sbuf {
    pub fn new(initial_capacity: usize) -> Option<Self> {
        let raw = unsafe { ffi::sbuf_init(initial_capacity) };
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn from_str(s: &str) -> Option<Self> {
        let cs = CString::new(s).ok()?;
        let raw = unsafe { ffi::sbuf_from_cstr(cs.as_ptr()) };
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn append(&mut self, s: &str) -> Result<(), ()> {
        let cs = CString::new(s).map_err(|_| ())?;
        if unsafe { ffi::sbuf_append_cstr(self.raw, cs.as_ptr()) } == 0 {
            Ok(())
        } else {
            Err(())
        }
    }

    pub fn len(&self) -> usize {
        unsafe { ffi::sbuf_len(self.raw) }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn as_str(&self) -> String {
        unsafe { CStr::from_ptr(ffi::sbuf_cstr(self.raw)) }
            .to_string_lossy()
            .into_owned()
    }

    pub fn trim(&mut self) { unsafe { ffi::sbuf_trim(self.raw) }; }
    pub fn left_trim(&mut self) { unsafe { ffi::sbuf_left_trim(self.raw) }; }
    pub fn right_trim(&mut self) { unsafe { ffi::sbuf_right_trim(self.raw) }; }
    pub fn left(&mut self, count: usize) { unsafe { ffi::sbuf_left(self.raw, count) }; }
    pub fn right(&mut self, count: usize) { unsafe { ffi::sbuf_right(self.raw, count) }; }
    pub fn mid(&mut self, start: usize, count: usize) { unsafe { ffi::sbuf_mid(self.raw, start, count) }; }

    pub fn left_justify(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_left_justify(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn center(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_center(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn right_justify(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_right_justify(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }
}

impl Drop for Sbuf {
    fn drop(&mut self) {
        unsafe { ffi::sbuf_kill(self.raw) };
    }
}

// =========================================================================
// Slab-pooled native wchar_t string buffer (sbuf_w.h)
// =========================================================================

pub struct SbufW {
    raw: *mut ffi::sbuf_w,
}

impl SbufW {
    pub fn new(initial_capacity: usize) -> Option<Self> {
        let raw = unsafe { ffi::sbuf_init_w(initial_capacity) };
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn from_str(s: &str) -> Option<Self> {
        let ws = to_wide(s);
        let raw = unsafe { ffi::sbuf_from_mem_w(ws.as_ptr(), ws.len() - 1) };
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn from_utf8(s: &str) -> Option<Self> {
        let cs = CString::new(s).ok()?;
        let raw = unsafe { ffi::sbuf_from_utf8_w(cs.as_ptr()) };
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn to_utf8(&self) -> Option<Sbuf> {
        let raw = unsafe { ffi::sbuf_to_utf8_w(self.raw) };
        if raw.is_null() { None } else { Some(Sbuf { raw }) }
    }

    pub fn append(&mut self, s: &str) -> Result<(), ()> {
        let ws = to_wide(s);
        if unsafe { ffi::sbuf_append_cstr_w(self.raw, ws.as_ptr()) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn len(&self) -> usize { unsafe { ffi::sbuf_len_w(self.raw) } }
    pub fn is_empty(&self) -> bool { self.len() == 0 }
    pub fn trim(&mut self) { unsafe { ffi::sbuf_trim_w(self.raw) }; }
    pub fn left_trim(&mut self) { unsafe { ffi::sbuf_left_trim_w(self.raw) }; }
    pub fn right_trim(&mut self) { unsafe { ffi::sbuf_right_trim_w(self.raw) }; }
    pub fn left(&mut self, count: usize) { unsafe { ffi::sbuf_left_w(self.raw, count) }; }
    pub fn right(&mut self, count: usize) { unsafe { ffi::sbuf_right_w(self.raw, count) }; }
    pub fn mid(&mut self, start: usize, count: usize) { unsafe { ffi::sbuf_mid_w(self.raw, start, count) }; }
    pub fn to_lower(&mut self) { unsafe { ffi::sbuf_to_lower_w(self.raw) }; }
    pub fn to_upper(&mut self) { unsafe { ffi::sbuf_to_upper_w(self.raw) }; }

    pub fn left_justify(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_left_justify_w(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn center(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_center_w(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn right_justify(&mut self, spaces: usize) -> Result<(), ()> {
        if unsafe { ffi::sbuf_right_justify_w(self.raw, spaces) } == 0 { Ok(()) } else { Err(()) }
    }

    pub fn replace(&mut self, old_sub: &str, new_sub: &str) -> i32 {
        let wo = to_wide(old_sub);
        let wn = to_wide(new_sub);
        unsafe { ffi::sbuf_replace_w(self.raw, wo.as_ptr(), wn.as_ptr()) }
    }

    pub fn as_string(&self) -> String {
        let ptr = unsafe { ffi::sbuf_cstr_w(self.raw) };
        let len = self.len();
        if ptr.is_null() || len == 0 {
            return String::new();
        }
        let slice = unsafe { std::slice::from_raw_parts(ptr, len) };
        from_wide_slice(slice)
    }
}

impl Drop for SbufW {
    fn drop(&mut self) {
        unsafe { ffi::sbuf_kill_w(self.raw) };
    }
}

// =========================================================================
// Extended String Justification Helpers (dgstr.h)
// =========================================================================

pub struct Str;

impl Str {
    pub fn left_justify(s: &str, spaces: usize) -> Option<String> {
        let cs = CString::new(s).ok()?;
        let p = unsafe { ffi::dg_strleft_justify(cs.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let out = unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned();
        unsafe { ffi::dg_strfree(p as *mut c_void) };
        Some(out)
    }

    pub fn center(s: &str, spaces: usize) -> Option<String> {
        let cs = CString::new(s).ok()?;
        let p = unsafe { ffi::dg_strcenter(cs.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let out = unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned();
        unsafe { ffi::dg_strfree(p as *mut c_void) };
        Some(out)
    }

    pub fn right_justify(s: &str, spaces: usize) -> Option<String> {
        let cs = CString::new(s).ok()?;
        let p = unsafe { ffi::dg_strright_justify(cs.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let out = unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned();
        unsafe { ffi::dg_strfree(p as *mut c_void) };
        Some(out)
    }

    pub fn left_justify_w(s: &str, spaces: usize) -> Option<String> {
        let ws = to_wide(s);
        let p = unsafe { ffi::dg_strleft_justify_w(ws.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let len = unsafe { ffi::dg_wcslen(p) };
        let out = from_wide_slice(unsafe { std::slice::from_raw_parts(p, len) });
        unsafe { ffi::dg_strfree_w(p) };
        Some(out)
    }

    pub fn center_w(s: &str, spaces: usize) -> Option<String> {
        let ws = to_wide(s);
        let p = unsafe { ffi::dg_strcenter_w(ws.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let len = unsafe { ffi::dg_wcslen(p) };
        let out = from_wide_slice(unsafe { std::slice::from_raw_parts(p, len) });
        unsafe { ffi::dg_strfree_w(p) };
        Some(out)
    }

    pub fn right_justify_w(s: &str, spaces: usize) -> Option<String> {
        let ws = to_wide(s);
        let p = unsafe { ffi::dg_strright_justify_w(ws.as_ptr(), spaces) };
        if p.is_null() { return None; }
        let len = unsafe { ffi::dg_wcslen(p) };
        let out = from_wide_slice(unsafe { std::slice::from_raw_parts(p, len) });
        unsafe { ffi::dg_strfree_w(p) };
        Some(out)
    }
}

// =========================================================================
// Hashes, Checksums & Salted RFC-4122 GUIDs (dghash.h)
// =========================================================================

pub struct Hash;

impl Hash {
    pub fn crc32(data: &[u8]) -> u32 {
        unsafe { ffi::dg_crc32(data.as_ptr() as *const c_void, data.len()) }
    }

    pub fn adler32(data: &[u8]) -> u32 {
        unsafe { ffi::dg_adler32(data.as_ptr() as *const c_void, data.len()) }
    }

    pub fn fnv1a_64(data: &[u8]) -> u64 {
        unsafe { ffi::dg_fnv1a_64(data.as_ptr() as *const c_void, data.len()) }
    }

    pub fn md5_hex(data: &[u8]) -> String {
        let mut out = [0 as c_char; 33];
        unsafe { ffi::dg_md5_hex(data.as_ptr() as *const c_void, data.len(), out.as_mut_ptr()) };
        unsafe { CStr::from_ptr(out.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn sha1_hex(data: &[u8]) -> String {
        let mut out = [0 as c_char; 41];
        unsafe { ffi::dg_sha1_hex(data.as_ptr() as *const c_void, data.len(), out.as_mut_ptr()) };
        unsafe { CStr::from_ptr(out.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn sha256_hex(data: &[u8]) -> String {
        let mut out = [0 as c_char; 65];
        unsafe { ffi::dg_sha256_hex(data.as_ptr() as *const c_void, data.len(), out.as_mut_ptr()) };
        unsafe { CStr::from_ptr(out.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn hmac_sha256_hex(key: &[u8], data: &[u8]) -> String {
        let mut out = [0 as c_char; 65];
        unsafe {
            ffi::dg_hmac_sha256_hex(
                key.as_ptr() as *const c_void,
                key.len(),
                data.as_ptr() as *const c_void,
                data.len(),
                out.as_mut_ptr(),
            );
        }
        unsafe { CStr::from_ptr(out.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn guid_v4(salt: Option<&str>, flags: c_int) -> String {
        let mut g = ffi::dg_guid { bytes: [0; 16] };
        let cs = salt.and_then(|s| CString::new(s).ok());
        let salt_ptr = cs.as_ref().map(|c| c.as_ptr()).unwrap_or(ptr::null());
        unsafe { ffi::dg_guid_generate(&mut g, salt_ptr) };
        let mut buf = [0 as c_char; 40];
        unsafe { ffi::dg_guid_format(&g, buf.as_mut_ptr(), buf.len(), flags) };
        unsafe { CStr::from_ptr(buf.as_ptr()) }.to_string_lossy().into_owned()
    }
}

// =========================================================================
// Strong & Phonetic Password Generator (dgpasswd.h)
// =========================================================================

pub struct Password;

impl Password {
    pub fn strong(len: usize) -> String {
        let mut buf = vec![0 as c_char; len + 1];
        unsafe {
            ffi::dg_password_generate(
                buf.as_mut_ptr(),
                buf.len(),
                ptr::null_mut(),
                0,
                ffi::DG_PASSWD_SALT_NONE,
            );
        }
        unsafe { CStr::from_ptr(buf.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn easy(len: usize, salt: c_int) -> String {
        let mut buf = vec![0 as c_char; len + 1];
        unsafe {
            ffi::dg_password_generate(ptr::null_mut(), 0, buf.as_mut_ptr(), buf.len(), salt);
        }
        unsafe { CStr::from_ptr(buf.as_ptr()) }.to_string_lossy().into_owned()
    }

    pub fn generate_wide(strong_len: usize, easy_len: usize, salt: c_int) -> (String, String) {
        let mut sbuf = vec![0 as ffi::WChar; strong_len + 1];
        let mut ebuf = vec![0 as ffi::WChar; easy_len + 1];
        unsafe {
            ffi::dg_password_generate_w(
                sbuf.as_mut_ptr(),
                sbuf.len(),
                ebuf.as_mut_ptr(),
                ebuf.len(),
                salt,
            );
        }
        (from_wide_slice(&sbuf), from_wide_slice(&ebuf))
    }

    pub fn entropy(pwd: &str) -> f64 {
        let Ok(cs) = CString::new(pwd) else { return 0.0 };
        unsafe { ffi::dg_password_entropy(cs.as_ptr()) }
    }
}

// =========================================================================
// Narrow 8-bit Regex (regexp.h)
// =========================================================================

pub struct Regex {
    raw: *mut ffi::dg_pcre2_code,
}

impl Regex {
    pub fn compile(pattern: &str, options: u32) -> Result<Self, String> {
        let cs = CString::new(pattern).map_err(|_| "pattern contains NUL".to_string())?;
        let mut err = ffi::dg_regexp_error::default();
        let raw = unsafe { ffi::dg_regcompile(cs.as_ptr(), options, &mut err) };
        if raw.is_null() {
            let msg = unsafe { CStr::from_ptr(err.msg.as_ptr()) }.to_string_lossy();
            return Err(format!("regex error {} at {}: {}", err.code, err.offset, msg));
        }
        Ok(Self { raw })
    }

    pub fn is_match(&self, subject: &str) -> bool {
        let rc = unsafe {
            ffi::dg_regmatch_dfa(
                self.raw,
                subject.as_ptr() as *const c_char,
                subject.len(),
                0,
                0,
                ptr::null_mut(),
                ptr::null_mut(),
            )
        };
        rc == 1
    }

    pub fn replace_all(&self, subject: &str, replacement: &str) -> Option<String> {
        let rep = CString::new(replacement).ok()?;
        let mut out_len = 0usize;
        let ptr = unsafe {
            ffi::dg_regreplace(
                self.raw,
                subject.as_ptr() as *const c_char,
                subject.len(),
                rep.as_ptr(),
                1,
                0,
                &mut out_len,
            )
        };
        if ptr.is_null() {
            return None;
        }
        let s = unsafe { CStr::from_ptr(ptr) }.to_string_lossy().into_owned();
        unsafe { ffi::dg_regstrfree(ptr) };
        Some(s)
    }
}

impl Drop for Regex {
    fn drop(&mut self) {
        unsafe { ffi::dg_regfree(self.raw) };
    }
}

// =========================================================================
// Native Wide-Character Unicode Regex (regexp_w.h)
// =========================================================================

#[derive(Debug, Clone)]
pub struct WideMatch {
    pub groups: Vec<Option<String>>,
    pub start: usize,
    pub end: usize,
}

pub struct RegexW {
    raw: *mut ffi::dg_regexp_w,
}

impl RegexW {
    pub fn compile(pattern: &str, options: u32) -> Result<Self, String> {
        let wpat = to_wide(pattern);
        let mut err = ffi::dg_regexp_error_w::default();
        let raw = unsafe {
            ffi::dg_regcompile_len_w(wpat.as_ptr(), wpat.len() - 1, options, &mut err)
        };
        if raw.is_null() {
            let msg = from_wide_slice(&err.msg);
            return Err(format!("regex_w error {} at {}: {}", err.code, err.offset, msg));
        }
        Ok(Self { raw })
    }

    pub fn capture_count(&self) -> usize {
        unsafe { ffi::dg_regcapture_count_w(self.raw) as usize }
    }

    pub fn named_group(&self, name: &str) -> Option<usize> {
        let wn = to_wide(name);
        let idx = unsafe { ffi::dg_regnamed_group_w(self.raw, wn.as_ptr()) };
        if idx > 0 { Some(idx as usize) } else { None }
    }

    pub fn is_dfa_eligible(&self) -> bool {
        unsafe { ffi::dg_regis_dfa_eligible_w(self.raw) != 0 }
    }

    pub fn is_match_dfa(&self, subject: &str) -> bool {
        let ws = to_wide(subject);
        let rc = unsafe {
            ffi::dg_regmatch_dfa_w(
                self.raw,
                ws.as_ptr(),
                ws.len() - 1,
                0,
                0,
                ptr::null_mut(),
                ptr::null_mut(),
            )
        };
        rc == 1
    }

    pub fn search(&self, subject: &str) -> Option<WideMatch> {
        let ws = to_wide(subject);
        let mut m = ffi::dg_regexp_match_w::default();
        let rc = unsafe { ffi::dg_regsearch_w(self.raw, ws.as_ptr(), ws.len() - 1, 0, 0, &mut m) };
        if rc != 1 {
            return None;
        }
        let mut groups = Vec::with_capacity(m.count as usize);
        for g in 0..(m.count as usize) {
            if m.start[g] == ffi::DG_PCRE2_UNSET || m.end[g] == ffi::DG_PCRE2_UNSET {
                groups.push(None);
            } else {
                groups.push(Some(from_wide_slice(&ws[m.start[g]..m.end[g]])));
            }
        }
        Some(WideMatch {
            groups,
            start: m.start[0],
            end: m.end[0],
        })
    }

    pub fn replace_all(&self, subject: &str, replacement: &str) -> Option<String> {
        let ws = to_wide(subject);
        let wr = to_wide(replacement);
        let mut out_len = 0usize;
        let ptr = unsafe {
            ffi::dg_regreplace_w(
                self.raw,
                ws.as_ptr(),
                ws.len() - 1,
                wr.as_ptr(),
                1,
                0,
                &mut out_len,
            )
        };
        if ptr.is_null() {
            return None;
        }
        let slice = unsafe { std::slice::from_raw_parts(ptr, out_len) };
        let res = from_wide_slice(slice);
        unsafe { ffi::dg_regstrfree_w(ptr) };
        Some(res)
    }

    pub fn split(&self, subject: &str, max_splits: usize) -> Vec<String> {
        let ws = to_wide(subject);
        let mut count = 0usize;
        let parts = unsafe {
            ffi::dg_regsplit_w(self.raw, ws.as_ptr(), ws.len() - 1, max_splits, 0, &mut count)
        };
        if parts.is_null() {
            return Vec::new();
        }
        let mut out = Vec::with_capacity(count);
        for i in 0..count {
            let p = unsafe { *parts.add(i) };
            if !p.is_null() {
                let mut len = 0usize;
                unsafe {
                    while *p.add(len) != 0 {
                        len += 1;
                    }
                    out.push(from_wide_slice(std::slice::from_raw_parts(p, len)));
                }
            }
        }
        unsafe { ffi::dg_regsplit_free_w(parts, count) };
        out
    }

    pub fn escape(literal: &str) -> Option<String> {
        let wl = to_wide(literal);
        let mut out_len = 0usize;
        let ptr = unsafe { ffi::dg_regescape_w(wl.as_ptr(), wl.len() - 1, &mut out_len) };
        if ptr.is_null() {
            return None;
        }
        let slice = unsafe { std::slice::from_raw_parts(ptr, out_len) };
        let res = from_wide_slice(slice);
        unsafe { ffi::dg_regstrfree_w(ptr) };
        Some(res)
    }
}

impl Drop for RegexW {
    fn drop(&mut self) {
        unsafe { ffi::dg_regfree_w(self.raw) };
    }
}

// =========================================================================
// E6B Aviation Engineering Helpers (e6b.h)
// =========================================================================

pub struct E6b;

impl E6b {
    pub fn isa_temp(alt_m: f64) -> f64 {
        unsafe { ffi::e6b_isa_temp(alt_m) }
    }

    pub fn tas_from_mach_oat(oat_c: f64, mach: f64) -> f64 {
        unsafe { ffi::e6b_tas_from_mach_oat(oat_c, mach) }
    }

    pub fn ias_from_mach(alt_m: f64, mach: f64) -> f64 {
        unsafe { ffi::e6b_ias_from_mach(alt_m, mach) }
    }

    pub fn gc_dist_m(lat1: f64, lon1: f64, lat2: f64, lon2: f64) -> f64 {
        unsafe { ffi::e6b_gcdist(lat1, lon1, lat2, lon2, ptr::null_mut()) }
    }

    pub fn gc_bearing_rad(lat1: f64, lon1: f64, lat2: f64, lon2: f64) -> f64 {
        unsafe { ffi::e6b_gcbearing(lat1, lon1, lat2, lon2) }
    }

    pub fn magvar_rad(
        lat_deg: f64,
        lon_deg: f64,
        alt_m: f64,
        year: i32,
        month: i32,
        day: i32,
    ) -> Result<ffi::e6b_magvar_result, i32> {
        let mut res = ffi::e6b_magvar_result::default();
        let rc = unsafe {
            ffi::e6b_calc_magvar_ymd(
                lat_deg,
                lon_deg,
                alt_m,
                year,
                month,
                day,
                ffi::E6B_WMM_AUTO,
                &mut res,
            )
        };
        if rc != 0 { Ok(res) } else { Err(rc) }
    }
}

// =========================================================================
// Complex Arithmetic (dgfft.h)
// =========================================================================

pub struct Complex;

impl Complex {
    pub fn make(re: f64, im: f64) -> ffi::dg_complex { unsafe { ffi::dg_complex_make(re, im) } }
    pub fn from_polar(mag: f64, phase_rad: f64) -> ffi::dg_complex { unsafe { ffi::dg_complex_from_polar(mag, phase_rad) } }
    pub fn add(a: ffi::dg_complex, b: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_add(a, b) } }
    pub fn sub(a: ffi::dg_complex, b: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_sub(a, b) } }
    pub fn mul(a: ffi::dg_complex, b: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_mul(a, b) } }
    pub fn div(a: ffi::dg_complex, b: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_div(a, b) } }
    pub fn div_safe(a: ffi::dg_complex, b: ffi::dg_complex) -> Option<ffi::dg_complex> {
        let mut out = ffi::dg_complex::default();
        if unsafe { ffi::dg_complex_div_safe(a, b, &mut out) } == 0 { Some(out) } else { None }
    }
    pub fn scale(a: ffi::dg_complex, s: f64) -> ffi::dg_complex { unsafe { ffi::dg_complex_scale(a, s) } }
    pub fn neg(a: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_neg(a) } }
    pub fn conj(a: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_conj(a) } }
    pub fn abs(a: ffi::dg_complex) -> f64 { unsafe { ffi::dg_complex_abs(a) } }
    pub fn norm(a: ffi::dg_complex) -> f64 { unsafe { ffi::dg_complex_norm(a) } }
    pub fn arg(a: ffi::dg_complex) -> f64 { unsafe { ffi::dg_complex_arg(a) } }
    pub fn sqrt(a: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_sqrt(a) } }
    pub fn exp(a: ffi::dg_complex) -> ffi::dg_complex { unsafe { ffi::dg_complex_exp(a) } }
    pub fn eq(a: ffi::dg_complex, b: ffi::dg_complex, eps: f64) -> bool { unsafe { ffi::dg_complex_eq(a, b, eps) != 0 } }
}

// =========================================================================
// Poolable 2D & 3D Matrices (dgmatrix.h)
// =========================================================================

pub struct Mat2D {
    raw: *mut ffi::dg_mat2d,
}

impl Mat2D {
    fn from_raw(raw: *mut ffi::dg_mat2d) -> Option<Self> {
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn from_slice(rows: usize, cols: usize, vals: &[f64], sparse: bool, pooled: bool) -> Option<Self> {
        if vals.len() < rows.saturating_mul(cols) { return None; }
        let st = if sparse { ffi::DG_MAT_SPARSE } else { ffi::DG_MAT_DENSE };
        Self::from_raw(unsafe { ffi::dg_mat2d_from_array(rows, cols, vals.as_ptr(), st, if pooled { 1 } else { 0 }) })
    }

    pub fn identity(n: usize, sparse: bool, pooled: bool) -> Option<Self> {
        let st = if sparse { ffi::DG_MAT_SPARSE } else { ffi::DG_MAT_DENSE };
        Self::from_raw(unsafe { ffi::dg_mat2d_identity(n, st, if pooled { 1 } else { 0 }) })
    }

    pub fn get(&self, r: usize, c: usize) -> f64 { unsafe { ffi::dg_mat2d_get(self.raw, r, c) } }
    pub fn set(&mut self, r: usize, c: usize, v: f64) -> bool { unsafe { ffi::dg_mat2d_set(self.raw, r, c, v) == 0 } }
    pub fn rows(&self) -> usize { unsafe { ffi::dg_mat2d_rows(self.raw) } }
    pub fn cols(&self) -> usize { unsafe { ffi::dg_mat2d_cols(self.raw) } }
    pub fn nnz(&self) -> usize { unsafe { ffi::dg_mat2d_nnz(self.raw) } }
    pub fn is_pooled(&self) -> bool { unsafe { ffi::dg_mat2d_is_pooled(self.raw) != 0 } }
    pub fn classify(&self, eps: f64) -> u32 { unsafe { ffi::dg_mat2d_classify(self.raw, eps) } }
    pub fn to_sparse(&self, eps: f64) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat2d_to_sparse(self.raw, eps) }) }
    pub fn mul(&self, other: &Self) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat2d_mul(self.raw, other.raw) }) }
    pub fn transpose(&self) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat2d_transpose(self.raw) }) }
    pub fn inverse(&self, eps: f64) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat2d_inverse(self.raw, eps) }) }
    pub fn to_staircase(&self, eps: f64) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat2d_to_staircase(self.raw, eps) }) }
    pub fn rank(&self, eps: f64) -> usize { unsafe { ffi::dg_mat2d_rank(self.raw, eps) } }
    pub fn det(&self, eps: f64) -> Option<f64> {
        let mut d = 0.0;
        if unsafe { ffi::dg_mat2d_det(self.raw, eps, &mut d) } == 0 { Some(d) } else { None }
    }
    pub fn bsearch_row(&self, row: usize, target: f64, eps: f64) -> Option<usize> {
        let mut col = 0usize;
        if unsafe { ffi::dg_mat2d_bsearch_row(self.raw, row, target, eps, &mut col) } != 0 { Some(col) } else { None }
    }
    pub fn equals(&self, other: &Self, eps: f64) -> bool { unsafe { ffi::dg_mat2d_equals(self.raw, other.raw, eps) != 0 } }
}

impl Drop for Mat2D {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe { ffi::dg_mat2d_kill(self.raw) };
            self.raw = ptr::null_mut();
        }
    }
}

pub struct Mat3D {
    raw: *mut ffi::dg_mat3d,
}

impl Mat3D {
    fn from_raw(raw: *mut ffi::dg_mat3d) -> Option<Self> {
        if raw.is_null() { None } else { Some(Self { raw }) }
    }

    pub fn identity(depth: usize, n: usize, sparse: bool, pooled: bool) -> Option<Self> {
        let st = if sparse { ffi::DG_MAT_SPARSE } else { ffi::DG_MAT_DENSE };
        Self::from_raw(unsafe { ffi::dg_mat3d_identity(depth, n, st, if pooled { 1 } else { 0 }) })
    }

    pub fn get(&self, z: usize, r: usize, c: usize) -> f64 { unsafe { ffi::dg_mat3d_get(self.raw, z, r, c) } }
    pub fn classify(&self, eps: f64) -> u32 { unsafe { ffi::dg_mat3d_classify(self.raw, eps) } }
    pub fn batch_mul(&self, other: &Self) -> Option<Self> { Self::from_raw(unsafe { ffi::dg_mat3d_batch_mul(self.raw, other.raw) }) }
    pub fn equals(&self, other: &Self, eps: f64) -> bool { unsafe { ffi::dg_mat3d_equals(self.raw, other.raw, eps) != 0 } }
}

impl Drop for Mat3D {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe { ffi::dg_mat3d_kill(self.raw) };
            self.raw = ptr::null_mut();
        }
    }
}
