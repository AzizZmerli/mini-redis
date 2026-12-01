# Mini-Redis

![CI](https://github.com/AzizZmerli/mini-redis/actions/workflows/ci.yml/badge.svg)

Our group project for **Programming I (C)** at IE University.

Mini-Redis is a small key-value database server in C, inspired by [Redis](https://redis.io).
The server keeps the data in memory, and clients connect over TCP to store and read
values. We used it to put together what we learned in the course: pointers and structs,
linked lists, recursion, files, the preprocessor, bit manipulation, threads and sockets.

## Build

You need CMake, a C compiler and GoogleTest. With conda:

```bash
conda env create -f environment.yml
conda activate mini-redis
cmake -B build
cmake --build build
```

Works on Linux, macOS and WSL.

## Run

Terminal 1:

```
$ ./build/mini-redis-server
[server] loaded 0 keys from dump.mrdb
[server] listening on 127.0.0.1:6379 with 16 worker threads
```

Terminal 2:

```
$ ./build/mini-redis-cli
Connected to Mini-Redis on port 6379. Commands: SET GET DEL INCR TTL KEYS SAVE QUIT SHUTDOWN
mini-redis> SET name Aziz
OK
mini-redis> GET name
"Aziz"
mini-redis> SET code 1234 EX 10
OK
mini-redis> TTL code
(integer) 10
mini-redis> INCR visits
(integer) 1
mini-redis> KEYS *
name visits code
mini-redis> SHUTDOWN
OK
```

`SHUTDOWN` saves the data to `dump.mrdb` and stops the server. The next time the
server starts, it loads that file. (Ctrl+C stops the server without saving.)

## Commands

| Command | What it does |
|---|---|
| `SET key value [EX seconds]` | store a value (optionally deleted after some seconds) |
| `GET key` | read a value, or (nil) |
| `DEL key` | delete a key |
| `INCR key` | add 1 to a number |
| `TTL key` | seconds left (-1 = never expires, -2 = no such key) |
| `KEYS pattern` | keys matching a pattern with `*` and `?` |
| `SAVE` | write everything to dump.mrdb |
| `QUIT` | close the connection |
| `SHUTDOWN` | save and stop the server |

Values are one word (no spaces), up to 512 characters. Keys up to 64 characters.

## How it works

Every command is one line of text, and every reply is one line of text.

```
mini-redis-cli --TCP--> server.c       select() + accept() in the main thread
                            |
                        thread_pool.c  one of 16 workers takes the client
                            |
                        commands.c     splits the line and runs the command
                            |
                        hashtable.c    the data, protected by a mutex
                            |
                        persistence.c  SAVE / SHUTDOWN write dump.mrdb
```

## Where we used each part of the course

| Course topic | Where in our code |
|---|---|
| Module I: error handling (perror, errno), GoogleTest, CMake | all files, `tests/` |
| Module II: pointers, structs, malloc/free, function pointers | `Entry`, `HashTable`, `Task` |
| Linked lists | each bucket of the hash table |
| Recursion | `match_pattern()` for KEYS |
| Module III: binary files (fwrite, fread, fseek) | `persistence.c` |
| Module III: preprocessor (#define, #ifdef, `__FILE__`, `__LINE__`) | `config.h`, `DEBUG_PRINT`, `MSG_NOSIGNAL` |
| Module IV: bit shifts and masks, enum, typedef | `hash_key()`, `& (NUM_BUCKETS - 1)`, `Status`, `CommandType` |
| Module V: mutex, condition variables, thread pool | `hashtable.c`, `thread_pool.c` |
| Module VI: TCP sockets, setsockopt, select | `server.c`, `client_main.c` |

## Tests

```bash
ctest --test-dir build --output-on-failure
```

16 tests: the hash table (including 8 threads doing INCR on the same key), splitting
lines, the commands, saving and loading, and the thread pool. GitHub Actions runs them
on Linux and macOS for every push. Build with `-DENABLE_DEBUG_LOGS=ON` to see debug messages.

## Limits

- 16 clients are served at the same time; the next ones wait in a queue.
- Values can't contain spaces.
- No password, so the server only accepts connections from the same computer.

## Team

- Flavia
- Aziz
- Mansur
- Gonzalo
- Miguel
