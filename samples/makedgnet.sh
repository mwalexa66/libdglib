#!/bin/sh
set -e
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgnet.c ../src/dgnet.c ../src/dgthread.c \
    ../src/dgdatetime.c ../src/version.c ../src/dglog.c ../src/sbuf.c \
    ../src/dom.c ../src/parray.c ../src/htab.c ../src/mpool.c \
    -pthread -lm -o ./sample_dgnet

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgnet
