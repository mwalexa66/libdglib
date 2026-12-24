#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_lru.c ../src/dgalloc.c ../src/lru.c ../src/htab.c \
    ../src/dlist.c ../src/mpool.c ../src/dgfilemap.c ../src/dgstr.c \
    ../src/dgdatetime.c -lm -o ./sample_lru

if [ -n "$1" ]; then
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_lru "$1"
else
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_lru sample_guids.txt
fi
