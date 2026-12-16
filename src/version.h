/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 ******************************************************************************/
/**
 * @file version.h
 * @brief Library name and semantic version query routines for @c libdglib.
 */

#ifndef VERSION_H
#define VERSION_H

#include "libdglib.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Retrieve the library version string (e.g. @c "1.0").
 *
 * When @p buff is @c NULL, returns a pointer to the internal static version
 * string. When @p buff is non-NULL, copies the NUL-terminated version string
 * into @p buff and returns @p buff.
 *
 * @param buff Optional caller-supplied destination buffer (must be large enough
 *             to hold the version string plus NUL terminator), or @c NULL.
 * @return Pointer to the version string (either static storage or @p buff).
 */
const char EXPORT *libdglib_getversion(char *buff);

/**
 * @brief Retrieve the library name string (e.g. @c "Libdglib").
 *
 * When @p buff is @c NULL, returns a pointer to the internal static library
 * name string. When @p buff is non-NULL, copies the NUL-terminated name string
 * into @p buff and returns @p buff.
 *
 * @param buff Optional caller-supplied destination buffer (must be large enough
 *             to hold the library name plus NUL terminator), or @c NULL.
 * @return Pointer to the library name string (either static storage or @p buff).
 */
const char EXPORT *libdglib_getname(char *buff);

/**
 * @brief Retrieve the library description string (e.g. @c "Dogging God").
 *
 * When @p buff is @c NULL, returns a pointer to the internal static library
 * name string. When @p buff is non-NULL, copies the NUL-terminated name string
 * into @p buff and returns @p buff.
 *
 * @param buff Optional caller-supplied destination buffer (must be large enough
 *             to hold the library name plus NUL terminator), or @c NULL.
 * @return Pointer to the library name string (either static storage or @p buff).
 */
const char EXPORT *libdglib_getdescription(char *buff);

/**
 * @brief Release all internal global memory pools owned by @c libdglib.
 *
 * Shuts down the embedded slab pools of @c sbuf (sbuf_pool_shutdown()),
 * @c dom (dom_pool_shutdown()), @c parray (parray_pool_shutdown()), and
 * @c htab (htab_pool_shutdown()) in a single call.
 *
 * Safe to call even if no pooled containers were ever created, and safe to
 * invoke multiple times (idempotent). Call once at application shutdown after
 * destroying all active library containers so Valgrind and leak detectors
 * report zero reachable blocks.
 */
void EXPORT dglib_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* VERSION_H */