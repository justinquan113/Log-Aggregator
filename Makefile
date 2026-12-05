# Group 6 - Concurrent POSIX Log Aggregation Daemon
#
#   C (Josen):  logctl, daemon, loggen, producer   - section below, as written
#   A (Justin): logd, test_workers, dispatcher_test
# 	B (Paul):   test_part_b - 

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
HARNESS = src/loggen/harness.c

logctl:
	$(CC) $(CFLAGS) $(CLIENT) -o logctl

daemon:
	$(CC) $(CFLAGS) $(SERVER) -o daemon

loggen: $(LOGGEN) $(LHDR) $(HDR)
	$(CC) $(CFLAGS) $(LOGGEN) $(LDFLAGS) -o $@


include/log_defs.h: loggen defs/events.def
	./loggen gen

producer: $(PRODUCER) $(HDR) include/log_defs.h
	$(CC) $(CFLAGS) $(PRODUCER) $(LDFLAGS) -o $@

harness.o: $(HARNESS) $(LHDR) $(HDR)
	$(CC) $(CFLAGS) -c $(HARNESS) -o $@

# Everything depends on the shared contract: touch common.h and all three
# binaries rebuild, so nobody ever runs against a stale struct layout.
CORE       = src/common.c src/daemon/queue.c src/daemon/workers.c
ROUTING    = src/daemon/rules.c src/daemon/output.c
DISPATCHER = src/daemon/dispatcher.c
DAEMON     = $(CORE) $(DISPATCHER) src/daemon/main.c src/daemon/rules.c src/daemon/output.c src/daemon/control.c

logd: $(DAEMON) $(HDR)
	$(CC) $(CFLAGS) $(DAEMON) -o $@

# The bounded queue ALONE: 1 producer, 4 consumers, 10000 messages through
# a 1024-slot ring. Uses its own counting consumer rather than worker_main,
# so it links against queue.c only - no rules table, no sem_init, no
# rules.conf. Runs anywhere, including macOS.
queue_test: src/daemon/queue.c tests/queue_test.c $(HDR)
	$(CC) $(CFLAGS) src/daemon/queue.c tests/queue_test.c -o $@

# Queue + worker pool, with real routing. Needs Paul's rules.c/output.c,
# which means it needs a working sem_init - it will not run on macOS.
test_workers: $(CORE) $(ROUTING) tests/workers_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(ROUTING) tests/workers_test.c -o $@

# Real FIFO and real poll() loop, with dispatcher_run on its own thread so
# the test's main() can write to the FIFO and then set g_shutdown.
dispatcher_test: $(CORE) $(ROUTING) src/daemon/control.c $(DISPATCHER) tests/dispatcher_test.c $(HDR)
	$(CC) $(CFLAGS) $(CORE) $(ROUTING) src/daemon/control.c $(DISPATCHER) tests/dispatcher_test.c -o $@

# ======================================================================
# Part B unit tests
# ======================================================================
PART_B = src/daemon/rules.c src/daemon/output.c src/daemon/control.c

test_part_b: src/common.c $(PART_B) tests/test_part_b.c $(HDR)
	$(CC) $(CFLAGS) src/common.c $(PART_B) tests/test_part_b.c -o $@

# ======================================================================
# Loggen unit tests
# ======================================================================

TEST_LOGGEN_SRC = tests/test_loggen/test_gen.c
TEST_PRODUCER_SRC = tests/test_loggen/test_producer.c
TEST_HARNESS_SRC = tests/test_loggen/test_harness.c

test_loggen: $(TEST_LOGGEN_SRC) src/loggen/gen.c $(LHDR) $(HDR)
	$(CC) $(CFLAGS) -DLOGGEN_TEST \
	$(TEST_LOGGEN_SRC) src/loggen/gen.c \
	-o $@

test_producer: producer $(TEST_PRODUCER_SRC) $(HDR)
	$(CC) $(CFLAGS) -I./include \
	$(TEST_PRODUCER_SRC) \
	-o $@

test_harness: producer $(TEST_HARNESS_SRC) harness.o  $(LHDR) $(HDR)
	$(CC) $(CFLAGS) -DLOGGEN_TEST \
	$(TEST_HARNESS_SRC) harness.o \
	-o $@

# ======================================================================
# Logctl unit tests
# ======================================================================
TEST_LOGCTL_SRC = tests/test_logctl/test_logctl.c

test_logctl: $(TEST_LOGCTL_SRC) $(CLIENT) $(HDR)
	$(CC) $(CFLAGS) -DLOGCTL_TEST $(TEST_LOGCTL_SRC) -o $@

tests: queue_test test_workers dispatcher_test test_part_b test_loggen test_producer test_harness test_logctl

test: tests
	@echo "===== queue_test ====="
	@./queue_test
	@echo
	@echo "===== test_workers ====="
	@./test_workers
	@echo
	@echo "===== dispatcher_test ====="
	@./dispatcher_test
	@echo
	@echo "===== test_part_b ====="
	@./test_part_b
	@echo
	@echo "===== test_loggen ====="
	@./test_loggen
	@echo "===== test_producer ====="
	@./test_producer
	@echo "===== test_harness ====="
	@./test_harness
	@echo "===== test logctl ====="
	@./test_logctl


check: 
	bash tests/check.sh
# ======================================================================
# Shared targets - make cannot have two rules with the same name, so
# these three are the only places the two sections meet.
# ======================================================================

clean:
	rm -rf logd queue_test test_workers dispatcher_test test_part_b logctl loggen daemon producer test_loggen test_producer test_harness test_logctl *.dSYM *.o
	rm -f /tmp/logd.fifo /tmp/logd.sock

.PHONY: all clean logctl daemon loggen producer tests test test_loggen test_producer test_harness test_logctl test_workers dispatcher_test test_part_b 


