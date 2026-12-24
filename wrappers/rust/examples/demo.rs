use std::ffi::c_void;
use std::sync::atomic::{AtomicUsize, Ordering};
use libdglib::{ffi, library_name, library_version, Alloc, Complex, E6b, Hash, LibraryGuard, Mat2D, Mat3D, Password, Regex, RegexW, Sbuf, SbufW, Str};

static CUST_ALLOCS: AtomicUsize = AtomicUsize::new(0);
static CUST_FREES: AtomicUsize = AtomicUsize::new(0);
static mut RTL_HOOKS: ffi::dg_allocator = ffi::dg_allocator {
    malloc_fn: None,
    calloc_fn: None,
    realloc_fn: None,
    free_fn: None,
};

unsafe extern "C" fn track_malloc(sz: usize) -> *mut c_void {
    CUST_ALLOCS.fetch_add(1, Ordering::Relaxed);
    RTL_HOOKS.malloc_fn.unwrap()(sz)
}

unsafe extern "C" fn track_calloc(nmemb: usize, sz: usize) -> *mut c_void {
    CUST_ALLOCS.fetch_add(1, Ordering::Relaxed);
    RTL_HOOKS.calloc_fn.unwrap()(nmemb, sz)
}

unsafe extern "C" fn track_realloc(p: *mut c_void, sz: usize) -> *mut c_void {
    RTL_HOOKS.realloc_fn.unwrap()(p, sz)
}

unsafe extern "C" fn track_free(p: *mut c_void) {
    CUST_FREES.fetch_add(1, Ordering::Relaxed);
    RTL_HOOKS.free_fn.unwrap()(p)
}

fn main() {
    let _guard = LibraryGuard::new();

    println!("=== Rust FFI Demo for {} {} ===", library_name(), library_version());

    {
        // 1. Sbuf (trim, slice, justify) + SbufW (native wchar_t) + dgstr justify
        let mut sb = Sbuf::from_str("  Hello from ").expect("sbuf");
        sb.append("Rust + libdglib!  ").expect("append");
        sb.left_trim();
        sb.right_trim();
        assert_eq!(sb.as_str(), "Hello from Rust + libdglib!");
        let mut sb_box = Sbuf::from_str("VTBS").expect("sbuf box");
        sb_box.center(8).expect("center");
        assert_eq!(sb_box.as_str(), "  VTBS  ");
        println!("[sbuf]     {} | centered=\"{}\"", sb.as_str(), sb_box.as_str());

        let mut sbw = SbufW::from_utf8("  Αθήνα - กรุงเทพ  ").expect("sbuf_w");
        sbw.left_trim();
        sbw.right_trim();
        assert_eq!(sbw.to_utf8().unwrap().as_str(), "Αθήνα - กรุงเทพ");
        sbw.left(5);
        assert_eq!(sbw.as_string(), "Αθήνα");
        sbw.right_justify(8).expect("right_justify_w");
        assert_eq!(sbw.as_string(), "   Αθήνα");
        assert_eq!(Str::left_justify("DG", 5).as_deref(), Some("DG   "));
        assert_eq!(Str::center("DG", 6).as_deref(), Some("  DG  "));
        assert_eq!(Str::right_justify_w("αβ", 5).as_deref(), Some("   αβ"));
        println!("[sbuf_w]   right_justified=\"{}\" | dgstr center=\"{}\"",
                 sbw.as_string(), Str::center("DG", 6).unwrap());

        // 2. Hash & GUID
        let sha = Hash::sha256_hex(b"abc");
        assert_eq!(sha, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        let guid = Hash::guid_v4(Some("rust-demo"), ffi::DG_GUID_FMT_LOWER);
        println!("[sha256]   {}", sha);
        println!("[guid]     {}", guid);

        // 3. Password generator (narrow + native wide)
        let strong = Password::strong(15);
        let easy = Password::easy(12, ffi::DG_PASSWD_SALT_ALL);
        let (sw, ew) = Password::generate_wide(15, 11, ffi::DG_PASSWD_SALT_NONE);
        assert_eq!(strong.len(), 15);
        assert_eq!(easy.len(), 12);
        assert_eq!(sw.len(), 15);
        assert_eq!(ew.len(), 11);
        println!("[passwd]   strong={} ({:.1} bits) | easy+salt={} | easy_w={}",
                 strong, Password::entropy(&strong), easy, ew);

        // 4. Narrow Regex
        let re = Regex::compile(r"([a-z]+)-(\d+)", ffi::DG_PCRE2_CASELESS).expect("compile");
        assert!(re.is_match("Flight-777"));
        let rep = re.replace_all("VTBS-01 and KJFK-99", "$2:$1").expect("replace");
        assert_eq!(rep, "01:VTBS and 99:KJFK");
        println!("[regexp]   {}", rep);

        // 5. Native Wide Unicode Regex (dg_regexp_w - zero UTF-8 conversion on NT!)
        let rew = RegexW::compile(r"(?<city>[\x{0370}-\x{03FF}\x{0E00}-\x{0E7F}\w]+)\s*=\s*(?<val>\d+)", ffi::DG_PCRE2_CASELESS)
            .expect("compile_w");
        assert!(rew.is_dfa_eligible());
        let g_city = rew.named_group("city").expect("named group city");
        let m = rew.search("Route: กรุงเทพ = 2026 / Αθήνα = 42").expect("search_w");
        assert_eq!(m.groups[g_city].as_deref(), Some("กรุงเทพ"));
        let swapped = rew.replace_all("Αθήνα = 10, กรุงเทพ = 20", "${val}:${city}").expect("replace_w");
        assert_eq!(swapped, "10:Αθήνα, 20:กรุงเทพ");
        let parts = RegexW::compile(r"\s*,\s*", 0).unwrap().split("α, β, γ, δ", 0);
        assert_eq!(parts, vec!["α", "β", "γ", "δ"]);
        println!("[regexp_w] matched={} | replaced={} | split={:?}", m.groups[g_city].as_deref().unwrap(), swapped, parts);

        // 6. E6B Aviation
        let dist_nm = E6b::gc_dist_m(13.6811, 100.7473, 51.4700, -0.4543) / 1852.0;
        let mv = E6b::magvar_rad(13.6811, 100.7473, 0.0, 2026, 12, 22).expect("magvar");
        println!("[e6b]      VTBS->EGLL = {:.1} NM | ISA FL350 = {:.1} C | MagVar = {:.2} deg",
                 dist_nm, E6b::isa_temp(10668.0), mv.magvar_rad.to_degrees());

        // 6b. dg_complex arithmetic & poolable 2D/3D matrices
        let za = Complex::make(3.0, 4.0);
        let zb = Complex::make(1.0, -2.0);
        let zq = Complex::div(za, zb);
        assert!(Complex::eq(zq, Complex::make(-1.0, 2.0), 1e-12));
        let m2 = Mat2D::from_slice(2, 2, &[4.0, 7.0, 2.0, 6.0], false, true).expect("mat2d");
        let m2_inv = m2.inverse(ffi::DG_MAT_DEFAULT_EPS).expect("inverse");
        let m2_id = Mat2D::identity(2, false, true).expect("id2");
        assert!(m2.mul(&m2_inv).unwrap().equals(&m2_id, 1e-10));
        let m2_sp = m2.to_sparse(ffi::DG_MAT_DEFAULT_EPS).expect("sparse");
        assert_eq!(m2_sp.bsearch_row(0, 7.0, 1e-12), Some(1));
        let m3 = Mat3D::identity(2, 3, true, true).expect("mat3d");
        assert!((m3.classify(ffi::DG_MAT_DEFAULT_EPS) & ffi::DG_MAT_KIND_IDENTITY) != 0);
        println!("[matrix]   (3+4i)/(1-2i)=({:.1}{:+.1}i) | det={:.1} | 3D sparse pooled identity OK",
                 zq.re, zq.im, m2.det(ffi::DG_MAT_DEFAULT_EPS).unwrap());
    }

    // 7. Custom Global Allocator (dgalloc.h) — all handles above are dropped first!
    unsafe {
        ffi::dglib_shutdown();
        RTL_HOOKS = Alloc::get();
        Alloc::set_hooks(
            Some(track_malloc),
            Some(track_calloc),
            Some(track_realloc),
            Some(track_free),
        );
        assert!(Alloc::is_custom());
        {
            let tmp = Sbuf::from_str("tracked via custom allocator").expect("tracked sbuf");
            assert_eq!(tmp.as_str(), "tracked via custom allocator");
        }
        ffi::dglib_shutdown();
        Alloc::reset();
        assert!(!Alloc::is_custom());
        let a = CUST_ALLOCS.load(Ordering::Relaxed);
        let f = CUST_FREES.load(Ordering::Relaxed);
        assert!(a > 0 && a == f, "allocator leak: allocs={} frees={}", a, f);
        println!("[dgalloc]  custom hooks verified: allocs={} frees={} (0 leaks)", a, f);
    }

    println!("Rust FFI demo: ALL PASSED");
}
