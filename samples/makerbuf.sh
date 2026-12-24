gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_rbuf.c ../src/dgalloc.c ../src/rbuf.c ../src/dggetline.c \
    ../src/dgstr.c ../src/sbuf.c ../src/dgdatetime.c -lm -o sample_rbuf

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_rbuf sample_guids.txt