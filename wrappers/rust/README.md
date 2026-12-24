# Rust FFI Wrapper for `libdglib`

Zero-dependency Rust 2021 crate wrapping **Dogging God 89 (`libdglib`)**, including the pluggable global memory allocator (`Alloc`), `Complex` arithmetic (`dgfft.h`), poolable 2D/3D dense & sparse matrices (`Mat2D`, `Mat3D`), native `wchar_t` wide string buffer (`SbufW`), native `wchar_t` Unicode regex (`RegexW`), `Sbuf`, `Str` justification helpers, `Regex`, `Password`, `Hash`, `E6b`, and `LibraryGuard` RAII teardown.

## Building & Running the Demo

### Windows (MSVC Rust toolchain)
1. Build the MSVC solution (`msvc/libdglib.sln`, `Release|x64`).
2. Copy `msvc\bin\x64\Release\libdglib.dll` into `wrappers\rust\` (or add it to `PATH`) and run:
   ```bat
   cd wrappers\rust
   cargo run --example demo
   ```

### Windows (GNU/MinGW Rust toolchain) or Linux/POSIX
1. Build `libdglib` (`mingw32-make` on Windows or `make -f Makefile.so` on Linux).
2. Run:
   ```sh
   cd wrappers/rust
   LD_LIBRARY_PATH=../../lib cargo run --example demo
   ```

Override the library search folder with `LIBDGLIB_LIB_DIR=/path/to/lib` or opt into static linking with `LIBDGLIB_STATIC=1`.
