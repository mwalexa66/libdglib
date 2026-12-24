# Java 22+ FFM Wrapper for `libdglib`

Zero-dependency Java wrapper built on the standard **Foreign Function & Memory (FFM) API** (`java.lang.foreign.*`), requiring **no JNI C glue** and **no external JARs**.

Because Java `String` / `char[]` is natively UTF-16, calling `sbuf_*_w` (`SbufW`), `dg_str*_w`, and `dg_reg*_w` (`RegexW`) on Windows NT passes UTF-16 directly to `libdglib` with zero UTF-8 conversion overhead. On Linux/POSIX, `LibDgLib` automatically marshals `wchar_t` as 32-bit UTF-32. Also exposes `dgalloc` (`allocInit`, `allocSet`, `allocSetHooks`, `allocGet`, `allocReset`, `allocIsCustom`), `dg_complex` arithmetic (`Complex`), and poolable 2D/3D matrices (`Mat2D`, `Mat3D`).

## Building & Running (JDK 22+)

### Windows
```bat
cd wrappers\java
build_and_run.bat
```

### Linux / POSIX
```sh
cd wrappers/java
sh ./build_and_run.sh
```

Set `LIBDGLIB_PATH` to override the shared library path (`libdglib.dll` or `libdglib.so`).
