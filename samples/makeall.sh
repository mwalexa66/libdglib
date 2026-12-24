#!/bin/sh
set -e

LIB_SRCS=""
for f in ../src/*.c; do
    case "$f" in
        */dllmain.c) ;;
        *) LIB_SRCS="$LIB_SRCS $f" ;;
    esac
done

gcc -ansi -pedantic -Wall -Wextra -Werror -DMODULE -g3 -O0 -I../src \
    sample_all.c \
    sample_arena.c sample_avl.c sample_avlset.c sample_bitset.c sample_bloom.c sample_btree.c \
    sample_cconv.c sample_css.c sample_csv.c sample_dgalloc.c sample_dgdatetime.c sample_dgdirlist.c sample_dgfft.c sample_dgfilemap.c \
    sample_dggetline.c sample_dghash.c sample_dglog.c sample_dgmapline.c sample_dgmatrix.c sample_dgmem.c sample_dgnet.c sample_dgpasswd.c sample_dgpath.c sample_dgscan.c sample_dgsort.c \
    sample_dgstr.c sample_dgthread.c sample_digraph.c sample_dlist.c sample_dom.c sample_dsu.c \
    sample_heap.c sample_htab.c sample_html.c sample_httpconf.c sample_ini.c sample_json.c \
    sample_kdtree.c sample_lru.c sample_mmap.c sample_mpool.c sample_netrc.c sample_parray.c \
    sample_queue.c sample_rbtree.c sample_rbuf.c sample_regexp.c sample_regexp_w.c sample_sbuf.c sample_sbuf_w.c sample_skiplist.c \
    sample_slist.c sample_smbconf.c sample_sqconf.c sample_stack.c sample_trie.c sample_xml.c \
    $LIB_SRCS -pthread -lm -o ./sample_all

#valgrind --leak-check=full --show-leak-kinds=all \
#         --track-origins=yes --error-exitcode=1 \
#         ./sample_all --all
