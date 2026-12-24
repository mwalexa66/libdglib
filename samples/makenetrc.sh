#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_netrc.c ../src/dgalloc.c ../src/netrc.c ../src/dom.c \
    ../src/sbuf.c ../src/dgdatetime.c -lm -o ./sample_netrc

if [ -n "$1" ]; then
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_netrc "$1"
else
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_netrc
fi
