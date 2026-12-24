#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dghash.c ../src/dgalloc.c ../src/dghash.c \
    ../src/dgdatetime.c -lm -o ./sample_dghash

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dghash
