use libdglib::{ffi, library_name, library_version, E6b, Hash, LibraryGuard, Password, Regex, RegexW, Sbuf, SbufW, Str};

fn main() {
    let _guard = LibraryGuard::new();

    println!("=== Rust FFI Demo for {} {} ===", library_name(), library_version());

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

    println!("Rust FFI demo: ALL PASSED");
}
