gcc -std=c89 -Wall -O0 -g -I ../src stress_lru.c ../src/htab.c ../src/primes.c ../src/dlist.c ../src/mpool.c ../src/lru.c -o stress_lru
valgrind --leak-check=full --show-leak-kinds=all ./stress_lru