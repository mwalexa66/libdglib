#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgmem.c ../src/dgalloc.c ../src/dgmem.c \
    ../src/dgdatetime.c -lm -o ./sample_dgmem

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgmem
