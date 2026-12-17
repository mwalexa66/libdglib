# =============================================================================
# Makefile - Convenience top-level wrapper for Makefile.dll, Makefile.so,
#            and Makefile.static
#
# Usage:
#   mingw32-make               (Windows: builds DLL & static lib in release mode)
#   make                       (Linux/POSIX: builds .so & static lib in release)
#   make release               (builds shared + static in release mode)
#   make debug                 (builds shared + static in debug mode)
#   make dll                   (builds Windows DLL only)
#   make so                    (builds Linux/POSIX .so only)
#   make static                (builds static lib only)
#   make clean                 (cleans DLL, .so & static lib builds)
#   make rebuild               (clean + all)
# =============================================================================

BUILD ?= release

ifeq ($(OS),Windows_NT)
    RM_RF = if exist "$(subst /,\,$(1))" rmdir /S /Q "$(subst /,\,$(1))"
    SHARED_TARGET = dll
else
    RM_RF = rm -rf "$(1)"
    SHARED_TARGET = so
endif

.PHONY: all dll so static release debug clean rebuild help

all: $(SHARED_TARGET) static

dll:
	$(MAKE) -f Makefile.dll BUILD=$(BUILD) all

so:
	$(MAKE) -f Makefile.so BUILD=$(BUILD) all

static:
	$(MAKE) -f Makefile.static BUILD=$(BUILD) all

release:
	$(MAKE) BUILD=release all

debug:
	$(MAKE) BUILD=debug all

clean:
	$(MAKE) -f Makefile.dll clean
	$(MAKE) -f Makefile.so clean
	$(MAKE) -f Makefile.static clean
	@$(call RM_RF,build)

rebuild: clean all

help:
	@echo Top-level targets:
	@echo   all      Build platform shared lib (DLL on Windows, .so on POSIX) and static lib
	@echo   dll      Build Windows DLL (lib/libdglib.dll + lib/libdglib_def.def)
	@echo   so       Build POSIX/Linux shared library (lib/libdglib.so.1.1.0.1)
	@echo   static   Build static library (lib/libdglib_static.a)
	@echo   release  Build in release mode (-O2)
	@echo   debug    Build in debug mode (-g3 -O0)
	@echo   clean    Clean all build artifacts and outputs
	@echo   rebuild  Clean and rebuild everything
