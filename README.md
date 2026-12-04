# logd — Concurrent POSIX Log Aggregation Daemon

Group 6 · COMP 3659 Project 2

Collects log lines from many concurrent processes through a named pipe,
routes each one to a log file based on `config/rules.conf`, and stays
controllable while running.

```
producers ──▶ /tmp/logd.fifo ──▶ dispatcher ──▶ queue ──▶ workers ──▶ logs/*.log
                                                (1024)    (N threads)
```
---

## Build

```bash
cd ~/Desktop/Log-Aggravator
make clean
make            # logd, logctl, loggen, producer
```

## Terminal 1 — the daemon

```bash
rm -rf logs /tmp/logd.fifo /tmp/logd.sock
./logd -w 4
```

`-w N` sets the worker thread count (default 4). Leave it running — it
prints `SIGHUP - reloaded N rules` and shutdown messages as they happen.

## Terminal 2 — the demo

**1. A single message by hand**

```bash
echo "WARN|auth|login failed for bob" > /tmp/logd.fifo
cat logs/auth.log
```

Format is `LEVEL|source|message`, no spaces around the pipes. Quote the
string — unquoted, the shell reads `|` as a pipeline operator.

**2. Load — 8 processes, 10,000 messages each**

```bash
./loggen run -p 8 -n 10000
```

Each producer is a separate process writing to the same FIFO. Every line
goes out in one `write()` so the kernel can't interleave them.

**3. Ask the daemon how it's doing**

```bash
./logctl          # interactive; type: status
```

Currently answers `ERR not implemented yet` — `control.c` is still a stub.
The socket, accept, reply and close path all work.

**4. Live reconfiguration**

```bash
# add a rule ABOVE the * line, for example web INFO logs/web.log
kill -HUP $(pgrep -f './logd')   /*triggers rules reload*/
echo "INFO|web|after reload" > /tmp/logd.fifo
cat logs/web.log
```

The daemon re-reads `rules.conf` without restarting. Messages already
written stay where they were; only new ones use the new rules.

**5. Clean shutdown, and the count**

```bash
kill -TERM $(pgrep -f './logd') /*shuts down the queue and the workers will drain anything in it*/
cat logs/*.log | wc -l
```

`SIGTERM` stops the dispatcher, drains everything still queued, joins all
workers, and removes the FIFO and socket. The line count should match what
was sent

---

## Tests

```bash
make test       # unit tests
make check      # benchmark: 1, 2, 4, 8 workers -> benchmark_results.csv
./queue_test    # runs on macOS too; proves the drain on shutdown
```
