# Mini-Redis

![CI](https://github.com/AzizZmerli/mini-redis/actions/workflows/ci.yml/badge.svg)

A small, multi-threaded, in-memory key-value database server written in C.
It speaks the real Redis protocol (RESP), so the official `redis-cli` and
`redis-benchmark` tools can talk to it directly.

Group project for **Programming I (C)**, IE University, BCSAI.

---

## Features

- TCP server that serves many clients at the same time (one thread per client)
- Thread-safe hash table written from scratch (separate chaining, automatic resizing)
- Redis-compatible commands: `SET`, `GET`, `DEL`, `EXISTS`, `INCR`, `DECR`,
  `EXPIRE`, `TTL`, `KEYS`, `DBSIZE`, `FLUSHALL`, `SAVE`, `PING`, `ECHO`, `HELP`, `QUIT`
- Key expiration (`SET key value EX 60`, `EXPIRE`, `TTL`)
- Saving to disk: `SAVE`, plus an automatic save on Ctrl+C; the data is loaded again on startup
- Our own command line client, `mini-redis-cli`
- Input checking: limits on request size, number of arguments and string lengths
- 42 GoogleTest unit tests, with CI on Linux and macOS

## Quick start

### 1. Install the dependencies (conda)

```bash
conda env create -f environment.yml
conda activate mini-redis
```

You can also use your system's compiler and CMake. If GoogleTest is not
installed, CMake downloads it automatically.

### 2. Build

```bash
cmake -B build
cmake --build build
```

This creates two programs, `build/mini-redis-server` and `build/mini-redis-cli`.

### 3. Run the server

```bash
./build/mini-redis-server
```

```
[INFO]  loaded 0 keys from 'dump.mrdb'
[INFO]  Mini-Redis listening on 127.0.0.1:6379 (press Ctrl+C to stop)
```

Options:

| Option        | Default     | Meaning                     |
|---------------|-------------|-----------------------------|
| `--host IP`   | `127.0.0.1` | address to listen on        |
| `--port N`    | `6379`      | TCP port                    |
| `--file PATH` | `dump.mrdb` | file used by `SAVE`         |

### 4. Talk to it

Open a second terminal and use our client:

```
$ ./build/mini-redis-cli
127.0.0.1:6379> SET name Aziz
OK
127.0.0.1:6379> GET name
"Aziz"
127.0.0.1:6379> SET code 1234 EX 60
OK
127.0.0.1:6379> TTL code
(integer) 60
127.0.0.1:6379> INCR visits
(integer) 1
127.0.0.1:6379> KEYS *
1) "name"
2) "code"
3) "visits"
```

Or run a single command: `./build/mini-redis-cli GET name`

**If you have Redis installed**, the official tools work too:

```bash
redis-cli PING
redis-benchmark -t set,get -n 100000 -c 50 -q
```

## Commands

| Command                     | Reply                                         |
|-----------------------------|-----------------------------------------------|
| `PING [message]`            | `PONG`, or the message                        |
| `ECHO message`              | the message                                   |
| `SET key value [EX sec]`    | `OK` (optional expiry in seconds)             |
| `GET key`                   | the value, or `(nil)`                         |
| `DEL key [key ...]`         | number of keys deleted                        |
| `EXISTS key [key ...]`      | number of keys that exist                     |
| `INCR key` / `DECR key`     | the new number                                |
| `EXPIRE key seconds`        | `1` if the key exists, `0` if not             |
| `TTL key`                   | seconds left, `-1` no expiry, `-2` no key     |
| `KEYS pattern`              | matching keys (`*` and `?` wildcards)         |
| `DBSIZE`                    | number of keys                                |
| `FLUSHALL`                  | deletes everything                            |
| `SAVE`                      | writes the database to disk                   |
| `HELP`                      | list of commands                              |
| `QUIT`                      | closes the connection                         |

## How it works

```
  redis-cli / mini-redis-cli                 mini-redis-server
  --------------------------                 -----------------
                                     +------------------------------+
   "SET name Aziz"  ---- TCP ---->   | main thread: accept()        |
                                     |   creates one thread/client  |
                                     +--------------+---------------+
                                                    |
                                     +--------------v---------------+
                                     | client thread                |
                                     |  recv() -> protocol.c parse  |
                                     |  commands.c execute          |
                                     |  send() reply                |
                                     +--------------+---------------+
                                                    |
                                     +--------------v---------------+
                                     | hashtable.c (shared, mutex)  |
                                     |  buckets -> linked lists     |
                                     +--------------+---------------+
                                                    | SAVE / Ctrl+C
                                     +--------------v---------------+
   "+OK"  <------ TCP -----------    | persistence.c -> dump.mrdb   |
                                     +------------------------------+
```

## Project structure

```
mini-redis/
|-- CMakeLists.txt          build configuration
|-- environment.yml         conda dependencies
|-- include/                header files (public interfaces)
|   |-- config.h            constants + logging macros
|   |-- status.h            shared error codes (enum)
|   |-- hashtable.h         thread-safe hash table
|   |-- protocol.h          RESP parser + reply builders
|   |-- commands.h          command table + dispatcher
|   |-- persistence.h       save / load
|   `-- server.h            TCP server
|-- src/
|   |-- main.c              server entry point (argument parsing)
|   |-- client_main.c       mini-redis-cli entry point
|   |-- hashtable.c
|   |-- protocol.c
|   |-- commands.c
|   |-- persistence.c
|   |-- server.c
|   `-- status.c
|-- tests/                  GoogleTest unit tests
`-- .github/workflows/      CI pipeline
```

## Course topics used

| Topic                         | Where                                                       |
|-------------------------------|-------------------------------------------------------------|
| Pointers, dynamic memory      | linked lists in `hashtable.c`, growable `Buffer` in `protocol.c` (safe `realloc`) |
| Structs, typedef, enums       | `Entry`, `HashTable`, `Request`, `CommandInfo`, `Status`, `CommandType` |
| Function pointers             | `EntryVisitor` used by `ht_foreach()` to save the database  |
| Error handling                | `Status` codes everywhere, `errno` / `perror` / `strerror`, input limits |
| File I/O                      | `persistence.c` (`fopen`, `fprintf`, `fwrite`, `fread`, atomic `rename`) |
| Preprocessor                  | include guards, constants in `config.h`, `LOG_DEBUG` with `#ifdef DEBUG` |
| Bit manipulation              | djb2 hash (`hash << 5`), bucket index with `hash & (capacity - 1)` |
| Threads and mutexes           | one `pthread` per client, mutex in the hash table and client counter |
| Sockets                       | `socket`, `bind`, `listen`, `accept`, `recv`, `send`, `connect` |
| Testing and build             | CMake, GoogleTest, GitHub Actions, conda                    |

## Testing

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests cover the hash table (including 8 threads incrementing the same key
at once), the protocol parser (valid, incomplete and malicious input), every
command, and saving and loading files.

To see debug logs, build with `-DENABLE_DEBUG_LOGS=ON`.

## Limitations

- Values are text strings: a value cannot contain the `\0` byte.
- Only string values (no lists, sets or hashes like real Redis).
- One thread per client is simple but does not scale to thousands of clients.
- No authentication: by default the server only listens on `127.0.0.1`
  (your own machine) for this reason.

## Team

- Flavia
- Aziz
- Mansur
- Gonzalo
- Miguel
