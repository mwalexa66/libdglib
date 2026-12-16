gcc -g -O0 -Wall -Wextra -I../src trie_stress.c ../src/trie.c -o trie_stress
valgrind --leak-check=full --show-leak-kinds=all ./trie_stress