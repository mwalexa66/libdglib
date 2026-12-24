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
 ******************************************************************************/

/**
 * @file samples.h
 * @brief Shared entry-point prototypes for all modular @c libdglib sample apps.
 *
 * Compile individual sample files with @c -DMODULE to omit their standalone
 * @c main() functions and link them together into a single @c dggetopt-driven
 * sample runner.
 */

#ifndef DGLIB_SAMPLES_H
#define DGLIB_SAMPLES_H

#ifdef __cplusplus
extern "C" {
#endif

int queue_test(int argc, char *argv[]);
int stack_test(int argc, char *argv[]);
int slist_test(int argc, char *argv[]);
int dlist_test(int argc, char *argv[]);
int avl_test(int argc, char *argv[]);
int rbtree_test(int argc, char *argv[]);
int heap_test(int argc, char *argv[]);
int htab_test(int argc, char *argv[]);
int mmap_test(int argc, char *argv[]);
int rbuf_test(int argc, char *argv[]);
int digraph_test(int argc, char *argv[]);
int mpool_test(int argc, char *argv[]);
int sbuf_test(int argc, char *argv[]);
int dom_test(int argc, char *argv[]);
int arena_test(int argc, char *argv[]);
int trie_test(int argc, char *argv[]);
int bitset_sample_test(int argc, char *argv[]);
int parray_test(int argc, char *argv[]);
int json_test(int argc, char *argv[]);
int ini_test(int argc, char *argv[]);
int lru_test(int argc, char *argv[]);
int xml_test(int argc, char *argv[]);
int html_test(int argc, char *argv[]);
int css_test(int argc, char *argv[]);
int netrc_test(int argc, char *argv[]);
int httpconf_test(int argc, char *argv[]);
int smbconf_test(int argc, char *argv[]);
int sqconf_test(int argc, char *argv[]);
int regexp_test(int argc, char *argv[]);
int cconv_test(int argc, char *argv[]);
int dgstr_test(int argc, char *argv[]);
int dggetline_test(int argc, char *argv[]);
int dgmapline_test(int argc, char *argv[]);
int dgfilemap_test(int argc, char *argv[]);
int dgdatetime_test(int argc, char *argv[]);
int dgpath_test(int argc, char *argv[]);
int dgfft_test(int argc, char *argv[]);
int dgmem_test(int argc, char *argv[]);
int avlset_test(int argc, char *argv[]);
int skiplist_test(int argc, char *argv[]);
int kdtree_test(int argc, char *argv[]);
int bloom_test(int argc, char *argv[]);
int btree_test(int argc, char *argv[]);
int dsu_test(int argc, char *argv[]);
int dghash_test(int argc, char *argv[]);
int csv_test(int argc, char *argv[]);
int dgthread_test(int argc, char *argv[]);
int dglog_test(int argc, char *argv[]);
int dgnet_test(int argc, char *argv[]);
int dgscan_test(int argc, char *argv[]);
int dgsort_test(int argc, char *argv[]);
int dgdirlist_test(int argc, char *argv[]);
int dgpasswd_test(int argc, char *argv[]);
int regexp_w_test(int argc, char *argv[]);
int sbuf_w_test(int argc, char *argv[]);
int dgalloc_test(int argc, char *argv[]);
int dgmatrix_test(int argc, char *argv[]);

#ifdef __cplusplus
}
#endif

#endif /* DGLIB_SAMPLES_H */
