CFLAGS = -std=c99 -Wall -Wextra -Werror -pedantic -I../src/c/modules
MODULES = ../src/c/modules
SRC = $(MODULES)/schedule.c $(MODULES)/taps.c $(MODULES)/timer_core.c $(MODULES)/format.c $(MODULES)/editor_core.c $(MODULES)/settings_core.c $(MODULES)/ring_core.c $(MODULES)/launch_core.c $(MODULES)/idle_core.c
HEADERS = $(MODULES)/schedule.h $(MODULES)/taps.h $(MODULES)/timer_core.h $(MODULES)/format.h $(MODULES)/editor_core.h $(MODULES)/settings_core.h $(MODULES)/ring_core.h $(MODULES)/launch_core.h $(MODULES)/idle_core.h
TESTS = test_main.c test_schedule.c test_taps.c test_timer_core.c test_format.c test_editor_core.c test_settings_core.c test_ring_core.c test_launch_core.c test_idle_core.c

.PHONY: test clean

test: build/run_tests
	./build/run_tests

build/run_tests: $(TESTS) runner.h $(SRC) $(HEADERS)
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(TESTS) $(SRC)

clean:
	rm -rf build
