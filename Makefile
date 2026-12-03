# Group 6 - Concurrent POSIX Log Aggregation Daemon
#
#   C (Josen):  logctl, daemon, loggen, producer   - section below, as written
#   A (Justin): logd, test_workers, dispatcher_test

# `make` with no argument builds the FIRST target in the file, so `all`
# has to stay above everything else.
# logd is first so a failure in the tooling targets does not block the
# daemon build. (producer currently fails - see note at the bottom.)
all: logd logctl daemon loggen producer



CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -g -O0 -std=gnu11 -pthread -I./include
CLIENT = src/logctl/logctl.c
SERVER = src/logctl/testcontrol.c
LOGGEN = src/loggen/gen.c
PRODUCER = src/loggen/producer.c

logctl:
	$(CC) $(CFLAGS) $(CLIENT) -o logctl

daemon:
	$(CC) $(CFLAGS) $(SERVER) -o daemon

loggen:
	$(CC) $(CFLAGS) $(LOGGEN) -o loggen

producer:
	$(CC) $(CFLAGS) $(PRODUCER) -o producer



HDR        = include/common.h
CORE       = src/common.c src/daemon/queue.c src/daemon/workers.c
ROUTING    = src/daemon/rules.c src/daemon/output.c src/daemon/control.c
DISPATCHER = src/daemon/dispatcher.c
DAEMON     = $(CORE) $(DISPATCHER) src/daemon/main.c src/daemon/rules.c src/daemon/output.c src/daemon/control.c

logd: $(DAEMON) $(HDR)
	$(CC) $(CFLAGS) $(DAEMON) -o $@

# The bounded queue ALONE: 1 producer, 4 consumers, 10000 messages through
# a 1024-slot ring. Uses its own counting consumer rather than worker_main,
# so it links against queue.c only - no rules table, no sem_init, no
# rules.conf. Runs anywhere, including macOS.
queue_test: src/daemon/queue.c test/queue_test.c $(HDR)
	$(CC) $(CFLAGS) src/daemon/queue.c test/queue_test.c -o $@

# Queue + worker pool, with real routing. Needs Paul's rules.c/output.c,
# which means it needs a working sem_init - it will not run on macOS.
test_workers: $(CORE) $(ROUTING) test/workers_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(ROUTING) test/workers_test.c -o $@

# Real FIFO and real poll() loop, with dispatcher_run on its own thread so
# the test's main() can write to the FIFO and then set g_shutdown.
dispatcher_test: $(CORE) $(ROUTING) $(DISPATCHER) test/dispatcher_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(ROUTING) $(DISPATCHER) test/dispatcher_test.c -o $@

tests: queue_test test_workers dispatcher_test

test: tests
	@echo "===== queue_test ====="
	@./queue_test
	@echo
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
	rm -f logctl daemon loggen producer
	rm -rf logd queue_test test_workers dispatcher_test *.dSYM
	rm -f /tmp/logd.fifo /tmp/logd.sock

.PHONY: all clean logctl daemon loggen producer tests test


