#!/bin/sh
set -e
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgscan.c ../src/dgalloc.c ../src/dgscan.c ../src/dgnet.c ../src/dgthread.c \
    ../src/dgdatetime.c ../src/dggetopt.c ../src/version.c ../src/dglog.c \
    ../src/sbuf.c ../src/sbuf_w.c ../src/dom.c ../src/parray.c ../src/htab.c ../src/mpool.c ../src/dgmatrix.c \
    -pthread -lm -o ./sample_dgscan

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgscan
