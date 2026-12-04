#!/bin/bash

# Group 6 - Concurrent POSIX Log Aggregation Daemon
# Part C - Basic Performance Benchmark
#
# Tests the daemon with different worker counts.
#
# TODO:
# - Verify that all messages are processed, not just submitted.
# - Add median calculations.
# - Add speedup calculations.
# - Add Amdahl's Law calculations.
# - Verify log file contents once output.c is integrated.
# - Add proper daemon readiness checking.

# Stop immediately if a command fails.
set -e

# ---------------------------------------
# Benchmark configuration
# ---------------------------------------

WORKERS=(1 2 4 8)

RUNS=3
PRODUCERS=8
MESSAGES=10000

EXPECTED_MESSAGES=$((PRODUCERS * MESSAGES))

RESULTS_FILE="benchmark_results.csv"

# ---------------------------------------
# Cleanup function
# ---------------------------------------

cleanup() {

    # TODO:
    # Replace this basic cleanup with graceful daemon shutdown
    # once SIGTERM handling is implemented.

    if [ -n "$DAEMON_PID" ]; then
        kill "$DAEMON_PID" 2>/dev/null || true
        wait "$DAEMON_PID" 2>/dev/null || true
        DAEMON_PID=""
    fi

    rm -f /tmp/logd.fifo
}

# Ensure cleanup happens if the script exits.
trap cleanup EXIT INT TERM

# ---------------------------------------
# Build project
# ---------------------------------------

echo "Building project..."

make clean
make

# TODO:
# Confirm that the Makefile builds the complete daemon,
# including rules.c, output.c, and control.c when implemented.

# ---------------------------------------
# Prepare results file
# ---------------------------------------

echo "workers,run,producers,messages,elapsed_seconds" > "$RESULTS_FILE"

# ---------------------------------------
# Run benchmark
# ---------------------------------------

for worker_count in "${WORKERS[@]}"; do

    echo ""
    echo "======================================"
    echo "Testing with $worker_count workers"
    echo "======================================"

    for run in $(seq 1 "$RUNS"); do

        echo ""
        echo "Run $run of $RUNS"

        # Remove old output files.
        # TODO:
        # Replace this with controlled cleanup of only benchmark logs.
        rm -f logs/*.log 2>/dev/null || true

        # Remove an old FIFO before starting the daemon.
        rm -f /tmp/logd.fifo

        # ---------------------------------------
        # Start daemon
        # ---------------------------------------

        echo "Starting daemon with $worker_count workers..."

        ./logd -w "$worker_count" &
        DAEMON_PID=$!

        # TODO:
        # Checking only whether the FIFO exists is not enough to confirm
        # that the daemon has finished initializing.
        # Implement a proper readiness check before starting producers.

        # Basic wait for FIFO creation.
        for attempt in $(seq 1 50); do
            if [ -p /tmp/logd.fifo ]; then
                break
            fi

            sleep 0.1
        done

        if [ ! -p /tmp/logd.fifo ]; then
            echo "ERROR: Daemon did not create FIFO."
            exit 1
        fi

        # ---------------------------------------
        # Run producers and measure time
        # ---------------------------------------

        echo "Starting $PRODUCERS producers..."

        START=$(date +%s.%N)

        ./loggen run -p "$PRODUCERS" -n "$MESSAGES"

        END=$(date +%s.%N)

        # Calculate elapsed time.
        ELAPSED=$(awk -v start="$START" -v end="$END" \
            'BEGIN { printf "%.6f", end - start }')

        echo "Elapsed time: $ELAPSED seconds"

        # ---------------------------------------
        # Stop daemon
        # ---------------------------------------

        # TODO:
        # This currently sends SIGTERM, which terminates the daemon
        # immediately because signal handlers are not implemented.
        #
        # Once graceful shutdown is implemented, this should allow
        # the daemon to finish processing its remaining queue.

        kill "$DAEMON_PID" 2>/dev/null || true
        wait "$DAEMON_PID" 2>/dev/null || true
        DAEMON_PID=""

        # ---------------------------------------
        # Record results
        # ---------------------------------------

        echo "$worker_count,$run,$PRODUCERS,$EXPECTED_MESSAGES,$ELAPSED" \
            >> "$RESULTS_FILE"

        echo "Run completed."

    done

done

# ---------------------------------------
# Display results
# ---------------------------------------

echo ""
echo "======================================"
echo "Benchmark Results"
echo "======================================"

column -t -s ',' "$RESULTS_FILE" 2>/dev/null || cat "$RESULTS_FILE"

echo ""
echo "Results saved to $RESULTS_FILE"

# TODO:
# 1. Calculate median elapsed time for each worker count.
# 2. Calculate speedup:
#       Speedup = time with 1 worker / time with N workers
#
# 3. Calculate throughput:
#       Throughput = messages / elapsed time
#
# 4. Estimate serial fraction using Amdahl's Law:
#       S(N) = 1 / (f + (1-f)/N)
#
# 5. Compare measured and theoretical speedup.
#
# IMPORTANT:
# The current elapsed time measures producer completion.
# It does NOT guarantee that all EXPECTED_MESSAGES were processed.
