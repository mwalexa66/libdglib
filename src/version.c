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
 * @file version.c
 * @brief Implementation of library name and version query functions.
 */

#include "libdglib.h"
#include "version.h"

static const char *libdglib_name_str = "Libdglib";
static const char *libdglib_desc_str = "Dogging God 89 Library";
static const char *libdglib_version_str = "1.3.1.0";

const char EXPORT *libdglib_getversion(char *buff)
{
    if (NULL == buff) {
        return libdglib_version_str;
    }
    strcpy(buff, libdglib_version_str);
    return buff;
}
const char EXPORT *libdglib_getdescription(char *buff)
{
    if (NULL == buff) {
        return libdglib_desc_str;
    }
    strcpy(buff, libdglib_desc_str);
    return buff;
}

const char EXPORT *libdglib_getname(char *buff)
{
    if (NULL == buff) {
        return libdglib_name_str;
    }
    strcpy(buff, libdglib_name_str);
    return buff;
}

void EXPORT dglib_shutdown(void)
{
    dg_net_shutdown();
    dg_log_global_shutdown();
    sbuf_pool_shutdown();
    sbuf_pool_shutdown_w();
    dom_pool_shutdown();
    parray_pool_shutdown();
    htab_pool_shutdown();
    dg_matrix_pool_shutdown();
}