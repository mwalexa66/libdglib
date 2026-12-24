#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_html.c ../src/dgalloc.c ../src/html.c ../src/dom.c \
    ../src/sbuf.c ../src/htab.c ../src/bitset.c ../src/mpool.c \
    ../src/dgdatetime.c -lm -o ./sample_html

if [ -n "$1" ]; then
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_html "$1"
else
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_html
fi
