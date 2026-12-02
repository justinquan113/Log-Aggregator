# Week 1 Makefile - builds logd and Role A's two test harnesses.
# C (Josen) owns this file from Week 2 and adds logctl / loggen / producer.

CC      = gcc
CFLAGS  = -Wall -Wextra -pthread -g -Iinclude
LDFLAGS = -pthread

# Sources shared by the daemon and both tests.
CORE       = src/common.c src/daemon/queue.c src/daemon/workers.c
DISPATCHER = src/daemon/dispatcher.c
DAEMON     = $(CORE) $(DISPATCHER) src/daemon/main.c
LOGGEN = src/loggen/gen.c src/loggen/harness.c 
PRODUCER = src/loggen/producer.c

# Everything depends on the shared contract: touch common.h and all three
# binaries rebuild, so nobody ever runs against a stale struct layout.
HDR = include/common.h
LHDR = include/harness.h

all: logd loggen producer

logd: $(DAEMON) $(HDR)
	$(CC) $(CFLAGS) $(DAEMON) $(LDFLAGS) -o $@

loggen: $(LOGGEN) $(LHDR) $(HDR)
	$(CC) $(CFLAGS) $(LOGGEN) $(LDFLAGS) -o $@

producer: $(PRODUCER) $(HDR)
	$(CC) $(CFLAGS) $(PRODUCER) $(LDFLAGS) -o $@

# Queue + worker pool only. No FIFO, no poll(), no signals - main() in the
# test plays the dispatcher's role by pushing directly.
test_workers: $(CORE) test/workers_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) test/workers_test.c $(LDFLAGS) -o $@

# Real FIFO and real poll() loop, with dispatcher_run on its own thread so
# the test's main() can write to the FIFO and then set g_shutdown.
dispatcher_test: $(CORE) $(DISPATCHER) test/dispatcher_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(DISPATCHER) test/dispatcher_test.c $(LDFLAGS) -o $@

tests: test_workers dispatcher_test

test: tests
	@echo "===== test_workers ====="
	@./test_workers
	@echo
	@echo "===== dispatcher_test ====="
	@./dispatcher_test

clean:
	rm -rf logd loggen producer test_workers dispatcher_test *.dSYM
	rm -f /tmp/logd.fifo /tmp/logd.sock

.PHONY: all tests test clean
