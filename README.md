# Mini-Redis

![CI](https://github.com/AzizZmerli/mini-redis/actions/workflows/ci.yml/badge.svg)

Our group project for **Programming I (C)** at IE University.

Mini-Redis is a small key-value database server written in C, inspired by
[Redis](https://redis.io). A server keeps the data in memory, and clients connect
to it over TCP to store and read values. We used it to put together what we
learned in the course: pointers and structs, linked lists, files, the
preprocessor, bit manipulation, threads and sockets.

## What it can do

- Store text values under keys (`SET`, `GET`, `DEL`, `EXISTS`)
- Counters (`INCR`, `DECR`)
- Keys that expire after some seconds (`SET key value EX 60`, `EXPIRE`, `TTL`)
- List keys with a pattern (`KEYS user:*`)
- Save the data to a file (`SAVE`), and load it again when the server starts
- Serve several clients at the same time with a thread pool
- Stop cleanly with `SHUTDOWN` (saves first)

## Build

You need CMake, a C compiler and GoogleTest. The easiest way is with conda:

```bash
conda env create -f environment.yml
conda activate mini-redis
```

Then build (works on Linux, macOS and WSL):

```bash
cmake -B build
cmake --build build
```

This creates `build/mini-redis-server`, `build/mini-redis-cli` and the tests.

## Run

Terminal 1, the server:

```
$ ./build/mini-redis-server
[server] loaded 0 keys from dump.mrdb
[server] listening on 127.0.0.1:6379 with 16 worker threads
```

Terminal 2, the client:

```
$ ./build/mini-redis-cli
Connected to Mini-Redis on port 6379. Type HELP for the commands.
mini-redis> SET name Aziz
OK
mini-redis> GET name
"Aziz"
mini-redis> INCR visits
(integer) 1
mini-redis> SET code 1234 EX 60
OK
mini-redis> TTL code
(integer) 60
mini-redis> SHUTDOWN
OK
```

You can also run one command directly: `./build/mini-redis-cli GET name`.
Use another port with `./build/mini-redis-server 6380` and `./build/mini-redis-cli -p 6380`.

Note: Ctrl+C stops the server without saving. Use `SAVE` or `SHUTDOWN` to keep your data.

## Commands

| Command | What it does |
|---|---|
| `PING [message]` | answers PONG (or the message) |
| `SET key value [EX seconds]` | stores a value, optionally with an expiry time |
| `GET key` | returns the value, or (nil) |
| `DEL key [key ...]` | deletes keys, returns how many were deleted |
| `EXISTS key [key ...]` | how many of the keys exist |
| `INCR key` / `DECR key` | adds or subtracts 1 |
| `EXPIRE key seconds` | sets an expiry time on an existing key |
| `TTL key` | seconds left (-1 = never expires, -2 = no such key) |
| `KEYS pattern` | keys matching a pattern with `*` and `?` |
| `DBSIZE` | number of keys |
| `FLUSHALL` | deletes everything |
| `SAVE` | writes the database to `dump.mrdb` |
| `HELP` | list of commands |
| `QUIT` | closes the connection |
| `SHUTDOWN` | saves and stops the server |

## How it works

```
mini-redis-cli  --TCP-->  server.c       main thread: select() + accept()
                              |
                          thread_pool.c  a worker thread takes the client
                              |
                          protocol.c     reads the request
                              |
                          commands.c     runs the command
                              |
                          hashtable.c    the data (protected by a mutex)
                              |
                          persistence.c  SAVE / SHUTDOWN write dump.mrdb
```

Requests and replies use RESP, the same text format as Redis. Because of that,
the official `redis-cli` can also talk to our server for simple commands.

## Where we used each part of the course

| Course topic | Where in our code |
|---|---|
| Module I: error handling (errno, perror), GoogleTest, CMake | every file, `tests/` |
| Module II: pointers, structs, malloc/free, function pointers | `Entry` and `HashTable` structs, `Task` in the thread pool |
| Linked lists (insert / delete) | each bucket of the hash table |
| Recursion | `match_pattern()` for KEYS, `print_reply()` in the client |
| Module III: binary files (fwrite, fread, fseek) | `persistence.c` |
| Module III: preprocessor (#define, #ifdef, `__FILE__`, `__LINE__`) | `config.h`, `DEBUG_PRINT`, `MSG_NOSIGNAL` check |
| Module IV: bit shifts and masks, enum, typedef | `hash_key()`, `& (NUM_BUCKETS - 1)`, `Status`, `CommandType` |
| Module V: mutex, condition variables, thread pool | `hashtable.c`, `thread_pool.c` |
| Module VI: TCP sockets, setsockopt, select | `server.c`, `client_main.c` |

## Project structure

```
include/            header files
src/
  main.c            starts the server
  server.c          sockets and client handling
  thread_pool.c     worker threads
  protocol.c        reading requests, building replies
  commands.c        the commands
  hashtable.c       the database
  persistence.c     saving and loading
  status.c          error codes
  client_main.c     mini-redis-cli
tests/              GoogleTest tests
```

## Tests

```bash
ctest --test-dir build --output-on-failure
```

34 tests: hash table (including 8 threads incrementing the same key), request
parsing with good and bad input, every command, saving and loading, and the
thread pool. GitHub Actions runs them on Linux and macOS for every push.

To see debug messages, build with `cmake -B build -DENABLE_DEBUG_LOGS=ON`.

## Limits

- Values are text up to 512 characters, keys up to 64.
- At most 16 clients are served at the same time; the next ones wait in a queue.
- No password, so the server only accepts connections from the same computer.

## Team

- Flavia
- Aziz
- Mansur
- Gonzalo
- Miguel
