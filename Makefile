CC     = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Icore -Iindex
LIB    = core/table.c core/modify.c core/util.c index/index_hash.c index/index_avl.c index/index_list.c
HDRS   = core/c-bd.h index/index.h

all: demo test bench

demo: exemples/demo.c $(LIB) $(HDRS)
	$(CC) $(CFLAGS) exemples/demo.c $(LIB) -o demo

test: tests/test.c $(LIB) $(HDRS)
	$(CC) $(CFLAGS) tests/test.c $(LIB) -o test

bench: benchmark/bench.c $(LIB) $(HDRS)
	$(CC) $(CFLAGS) benchmark/bench.c $(LIB) -o bench

check: tests/test.c $(LIB) $(HDRS)
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined -fno-sanitize-recover=all tests/test.c $(LIB) -o test_san
	./test_san

clean:
	rm -rf demo test bench test_san *.dSYM demo.exe test.exe bench.exe

.PHONY: all check clean
