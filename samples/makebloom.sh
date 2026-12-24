#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_bloom.c ../src/dgalloc.c ../src/bloom.c ../src/bitset.c \
    ../src/dgdatetime.c -lm -o ./sample_bloom

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_bloom
