#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_json.c ../src/dgalloc.c ../src/json.c ../src/dom.c \
    ../src/sbuf.c ../src/dgdatetime.c -lm -o ./sample_json

if [ -n "$1" ]; then
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_json "$1"
else
    valgrind --leak-check=full --show-leak-kinds=all \
             --track-origins=yes --error-exitcode=1 \
             ./sample_json
fi
