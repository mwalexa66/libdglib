gcc -std=c89 -Wall -O0 -g -I../src stress_html.c ../src/sbuf.c ../src/dom.c ../src/htab.c ../src/bitset.c ../src/mpool.c ../src/html.c -o stress_html
valgrind --leak-check=full --show-leak-kinds=all ./stress_html
