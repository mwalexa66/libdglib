#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgfft.c ../src/dgalloc.c ../src/dgfft.c \
    ../src/dgdatetime.c -lm -o ./sample_dgfft

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgfft
