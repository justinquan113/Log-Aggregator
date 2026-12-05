#!/bin/bash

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

        rm -f logs/*.log 2>/dev/null || true

        # Remove an old FIFO before starting the daemon.
        rm -f /tmp/logd.fifo

        # ---------------------------------------
        # Start daemon
        # ---------------------------------------

        echo "Starting daemon with $worker_count workers..."

        ./logd -w "$worker_count" &
        DAEMON_PID=$!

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

