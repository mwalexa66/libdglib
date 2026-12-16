gcc -std=c89 -Wall -O0 -g -I ../src stress_json.c ../src/sbuf.c ../src/dom.c ../src/json.c -o stress_json
valgrind --leak-check=full --show-leak-kinds=all ./stress_json