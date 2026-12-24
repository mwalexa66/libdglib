#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_csv.c ../src/dgalloc.c ../src/csv.c ../src/sbuf.c \
    ../src/dgdatetime.c -lm -o ./sample_csv

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_csv
