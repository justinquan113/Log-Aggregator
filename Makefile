# Group 6 - Concurrent POSIX Log Aggregation Daemon
#
#   C (Josen):  logctl, daemon, loggen, producer   - section below, as written
#   A (Justin): logd, test_workers, dispatcher_test

# `make` with no argument builds the FIRST target in the file, so `all`
# has to stay above everything else.
# logd is first so a failure in the tooling targets does not block the
# daemon build. (producer currently fails - see note at the bottom.)
all: logd logctl loggen producer

CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -g -O0 -std=gnu11 -pthread -I./include
HDR        = include/common.h
LHDR        = include/harness.h
CLIENT = src/logctl/logctl.c
SERVER = src/logctl/testcontrol.c
LOGGEN = src/loggen/gen.c src/loggen/harness.c 
PRODUCER = src/loggen/producer.c

logctl:
	$(CC) $(CFLAGS) $(CLIENT) -o logctl

daemon:
	$(CC) $(CFLAGS) $(SERVER) -o daemon

loggen: $(LOGGEN) $(LHDR) $(HDR)
	$(CC) $(CFLAGS) $(LOGGEN) $(LDFLAGS) -o $@

producer: $(PRODUCER) $(HDR)
	$(CC) $(CFLAGS) $(PRODUCER) $(LDFLAGS) -o $@


# Everything depends on the shared contract: touch common.h and all three
# binaries rebuild, so nobody ever runs against a stale struct layout.
CORE       = src/common.c src/daemon/queue.c src/daemon/workers.c
DISPATCHER = src/daemon/dispatcher.c
DAEMON     = $(CORE) $(DISPATCHER) src/daemon/main.c

logd: $(DAEMON) $(HDR)
	$(CC) $(CFLAGS) $(DAEMON) -o $@


# Queue + worker pool only. No FIFO, no poll(), no signals - main() in the
# test plays the dispatcher's role by pushing directly.
#
# Week 2: once worker_main() calls rules_match()/output_write(), add
# src/daemon/rules.c and src/daemon/output.c to both lines below.
test_workers: $(CORE) test/workers_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) test/workers_test.c -o $@

# Real FIFO and real poll() loop, with dispatcher_run on its own thread so
# the test's main() can write to the FIFO and then set g_shutdown.
dispatcher_test: $(CORE) $(DISPATCHER) test/dispatcher_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(DISPATCHER) test/dispatcher_test.c -o $@

tests: test_workers dispatcher_test

test: tests
	@echo "===== test_workers ====="
	@./test_workers
	@echo
	@echo "===== dispatcher_test ====="
	@./dispatcher_test

# ======================================================================
# Shared targets - make cannot have two rules with the same name, so
# these three are the only places the two sections meet.
# ======================================================================

clean:
	rm -rf logd logctl loggen daemon producer test_workers dispatcher_test *.dSYM
	rm -f /tmp/logd.fifo /tmp/logd.sock

.PHONY: all clean logctl daemon loggen producer tests test


