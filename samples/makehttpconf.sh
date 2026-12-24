#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_httpconf.c ../src/dgalloc.c ../src/httpconf.c ../src/dom.c \
    ../src/sbuf.c ../src/htab.c ../src/dgdatetime.c -lm -o ./sample_httpconf

if [ -n "$1" ]; then
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_httpconf "$1"
else
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_httpconf
fi
