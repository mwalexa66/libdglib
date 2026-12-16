# =============================================================================
# Makefile - Convenience top-level wrapper for Makefile.dll & Makefile.static
#
# Usage:
#   mingw32-make               (builds both DLL & static lib in release mode)
#   mingw32-make release       (builds both in release mode)
#   mingw32-make debug         (builds both in debug mode)
#   mingw32-make dll           (builds DLL only; accepts BUILD=debug|release)
#   mingw32-make static        (builds static lib only; accepts BUILD=debug|release)
#   mingw32-make clean         (cleans both DLL & static lib builds)
#   mingw32-make rebuild       (clean + all)
# =============================================================================

BUILD ?= release

ifeq ($(OS),Windows_NT)
    RM_RF = if exist "$(subst /,\,$(1))" rmdir /S /Q "$(subst /,\,$(1))"
else
    RM_RF = rm -rf "$(1)"
endif

.PHONY: all dll static release debug clean rebuild help

all: dll static

dll:
	$(MAKE) -f Makefile.dll BUILD=$(BUILD) all

static:
	$(MAKE) -f Makefile.static BUILD=$(BUILD) all

release:
	$(MAKE) BUILD=release all

debug:
	$(MAKE) BUILD=debug all

clean:
	$(MAKE) -f Makefile.dll clean
	$(MAKE) -f Makefile.static clean
	@$(call RM_RF,build)

rebuild: clean all

help:
	@echo Top-level targets:
	@echo   all      Build both DLL and static library (BUILD=release or BUILD=debug)
	@echo   dll      Build Windows DLL (lib/libdglib.dll + lib/libdglib_def.def)
	@echo   static   Build static library (lib/libdglib_static.a)
	@echo   release  Build both in release mode (-O2)
	@echo   debug    Build both in debug mode (-g3 -O0)
	@echo   clean    Clean all build artifacts and outputs
	@echo   rebuild  Clean and rebuild everything
