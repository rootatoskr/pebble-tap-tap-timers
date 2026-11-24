CFLAGS = -std=c99 -Wall -Wextra -Werror -pedantic -I../src/c/modules
SRC = ../src/c/modules/schedule.c ../src/c/modules/taps.c
TESTS = test_main.c test_schedule.c test_taps.c

.PHONY: test clean

test: build/run_tests
	./build/run_tests

build/run_tests: $(TESTS) runner.h $(SRC) ../src/c/modules/schedule.h ../src/c/modules/taps.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(TESTS) $(SRC)

clean:
	rm -rf build
