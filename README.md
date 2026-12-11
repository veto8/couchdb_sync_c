<img src="couchdb_sync_c.svg" alt="couchdb_sync_c logo" width="120">

# couchdb_sync_c

`couchdb_sync_c` is a C library for synchronizing documents between a CouchDB server and a local SQLite database. It is a reimplementation of PouchDB/CouchDB replication and storage concepts in C (not a port of PouchDB's JavaScript code), using the local PouchDB source in `../pouchdb` as behavioral reference.

The library currently provides separated replication APIs in the style of PouchDB direction-specific operations:
- **Pull:** remote CouchDB → local SQLite
- **Push:** local SQLite → remote CouchDB
- **Sync:** bidirectional (push, then pull) with independent checkpoints

> Status: MVP implementation scaffold. It is suitable for experimentation and incremental development, but not yet a complete, fully compatible PouchDB/CouchDB replication engine.

## Contents

- [Features](#features)
- [API Overview](#api-overview)
- [Build and Test](#build-and-test)
- [Quick Start](#quick-start)
- [Configuration](#configuration)
- [Usage Examples](#usage-examples)
- [How Replication Works (Current MVP)](#how-replication-works-current-mvp)
- [Local SQLite Storage](#local-sqlite-storage)
- [Checkpoints and Replication IDs](#checkpoints-and-replication-ids)
- [Project Layout](#project-layout)
- [Documentation](#documentation)
- [Limitations and Roadmap](#limitations-and-roadmap)
- [PouchDB Reference](#pouchdb-reference)

## Features

- C11 library with an opaque handle API (`couchdb_sync_*`)
- Local document API: create, read, update, delete and list documents without a server
- CouchDB over HTTP via `libcurl` (optional HTTP basic auth)
- Local persistence in SQLite3
- Separated APIs:
  - `couchdb_sync_pull()`
  - `couchdb_sync_push()`
  - `couchdb_sync_sync()` (bidirectional)
- Pending-change tracking for local edits (`couchdb_sync_pending_count()`)
- Event-driven/one-shot sync calls (not a continuous live replication stream): run sync when your app decides (startup, user action, local change, reconnect, timer, etc.)
- Resumable replication via stored checkpoints (`_local/<replication-id>`) in local SQLite
- Direction-specific replication ids/checkpoints for pull and push
- SQLite schema and store naming aligned with PouchDB websql-core concepts (`metadata-store`, `document-store`, `by-sequence`, `local-store`, `attach-store`, `attach-seq-store`), plus `local-changes` for pending local revisions
- CMake build, CTest-based basic tests, and `ask.sh`/`ask.d` task runner

## API Overview

Public header: [`include/couchdb_sync.h`](include/couchdb_sync.h)  
Detailed reference: [`docs/api.md`](docs/api.md)

### Core types

- `couchdb_sync` — opaque sync context handle
- `couchdb_sync_config` — server/database/sqlite path and optional credentials
- `couchdb_sync_result` — result of a pull or push run (`docs_read`, `docs_written`, `last_seq`)
- `couchdb_sync_bidi_result` — combined `{ push, pull }` result for bidirectional sync
- `couchdb_sync_doc` — one locally stored revision (`id`, `rev`, `deleted`, full `json`)
- `couchdb_sync_doc_list` / `couchdb_sync_all_docs_options` — list result and list options

### Core functions

```c
int  couchdb_sync_open(const couchdb_sync_config *config, couchdb_sync **out);
int  couchdb_sync_pull(couchdb_sync *sync, couchdb_sync_result *result);
int  couchdb_sync_push(couchdb_sync *sync, couchdb_sync_result *result);
int  couchdb_sync_sync(couchdb_sync *sync, couchdb_sync_bidi_result *result);
void couchdb_sync_close(couchdb_sync *sync);

int  couchdb_sync_get(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
int  couchdb_sync_put(couchdb_sync *sync, const char *id, const char *json, couchdb_sync_doc **out);
int  couchdb_sync_delete(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
int  couchdb_sync_all_docs(couchdb_sync *sync, const couchdb_sync_all_docs_options *options, couchdb_sync_doc_list *out);
long couchdb_sync_pending_count(couchdb_sync *sync);
void couchdb_sync_doc_free(couchdb_sync_doc *doc);
void couchdb_sync_doc_list_free(couchdb_sync_doc_list *list);
```

Return convention: `0` on success, non-zero on failure. `couchdb_sync_get()`
and `couchdb_sync_delete()` return `1` when the document is missing.

## Build and Test

### Requirements

- CMake (>= 3.16)
- C11 compiler
- `libcurl` development package
- `sqlite3` development package

### Commands

From `/home/veto/webs/github/couchdb_sync_c`:

```sh
# Configure + build (default)
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build

# Run tests
ctest --test-dir build --output-on-failure

# Shared library build
cmake -S . -B build -DBUILD_TESTING=ON -DBUILD_SHARED_LIBS=ON
cmake --build build
```

### Task runner (`ask.sh` / `ask.d`)

```sh
./ask.sh
# or
sh ask.sh
```

Tasks:
- `1` BUILD — Configure + build (`cmake -S . -B build -DBUILD_TESTING=ON && cmake --build build`)
- `2` BUILD — Compile only (`cmake --build build`)
- `3` TEST — Run tests (`ctest --test-dir build --output-on-failure`)
- `4` BUILD — Configure + build shared (`-DBUILD_SHARED_LIBS=ON`)
- `5` SETUP — Create `couchdb.conf` from `couchdb.conf.example`

Each example and test folder is self-contained and ships its own `CMakeLists.txt`, `ask.sh` and `ask.d/`:

```sh
cd examples/pull_once && ./ask.sh      # build / run / clean the pull example
cd examples/simple_sync && ./ask.sh    # build / run (pull|push|sync) / clean
cd tests/test_api && ./ask.sh          # build / test / clean
```

### Build outputs (expected)

After a successful build in `build/`:
- Library: `build/libcouchdb_sync_c.a` (static, default) or `build/libcouchdb_sync_c.so` (shared)
- Example: `build/couchdb_sync_example`
- Test binary: `build/tests/test_api`

(Exact names/paths can vary by platform and CMake configuration.)

## Quick Start

1. Ensure CouchDB is reachable and the target database exists.
2. Build the library and example.
3. Edit `couchdb.conf` (create it from `couchdb.conf.example` if missing) or pass values on the command line.
4. Run a pull into a local SQLite file.

```sh
cp couchdb.conf.example couchdb.conf
./build/couchdb_sync_example
./build/couchdb_sync_example http://192.168.43.2:5984 mydb mydb.sqlite3
./build/couchdb_sync_example http://192.168.43.2:5984 mydb mydb.sqlite3 admin secret
```

The shipped example is `examples/pull_once/pull_once.c`.

## Configuration

Both examples read a key/value config file, by default `couchdb.conf`. The file is looked up in the working directory and up to three parent directories; set `COUCHDB_SYNC_CONFIG` to use a different path.

| Key | Default | Meaning |
|---|---|---|
| `server_url` | `http://127.0.0.1:5984` | CouchDB base URL |
| `db_name` | `example` | Remote database name |
| `sqlite_path` | `example.sqlite3` | Local SQLite file |
| `username` | *(empty)* | HTTP basic auth user; leave empty to disable auth |
| `password` | *(empty)* | HTTP basic auth password |

- Command-line arguments override the config file; config values override the built-in defaults.
- `couchdb.conf` is gitignored because it may hold credentials; `couchdb.conf.example` is the committed template. `ask.sh` task `5` creates it if missing.
- Credentials are only needed if the CouchDB server requires authentication.

## Usage Examples

### Local documents (no server required)

```c
couchdb_sync_doc *doc = NULL;
couchdb_sync_doc_list list = {0};
couchdb_sync_all_docs_options options = {0};

/* create (id NULL generates a UUID) */
couchdb_sync_put(sync, NULL, "{\"type\":\"note\",\"title\":\"Hello\"}", &doc);
couchdb_sync_doc_free(doc);

/* update / delete */
couchdb_sync_put(sync, "note-id", "{\"type\":\"note\",\"title\":\"Hello again\"}", NULL);
couchdb_sync_delete(sync, "note-id", NULL);

/* list current documents (tombstones hidden unless requested) */
options.include_deleted = 0;
options.skip = 0;
options.limit = 100;
if (couchdb_sync_all_docs(sync, &options, &list) == 0) {
    /* list.count, list.docs[i].id, list.docs[i].json */
    couchdb_sync_doc_list_free(&list);
}

/* local documents waiting for the next push */
long pending = couchdb_sync_pending_count(sync);
```

The body is a JSON object without CouchDB metadata; the library adds `_id`,
`_rev` and `_deleted` (and ignores those members if they are present). A
successfully completed push clears the pending marker.

### Pull (remote CouchDB → local SQLite)

```c
couchdb_sync_config config = {0};
couchdb_sync *sync = NULL;
couchdb_sync_result res = {0};

config.server_url = "http://127.0.0.1:5984";
config.db_name = "mydb";
config.sqlite_path = "local.sqlite3";
config.username = "user";      /* optional */
config.password = "pass";      /* optional */

if (couchdb_sync_open(&config, &sync) == 0) {
    if (couchdb_sync_pull(sync, &res) == 0) {
        /* res.docs_read, res.docs_written, res.last_seq */
    }
    free((void *)res.last_seq); /* if set */
    couchdb_sync_close(sync);
}
```

### Push (local SQLite → remote CouchDB)

```c
couchdb_sync_result res = {0};
if (couchdb_sync_push(sync, &res) == 0) {
    /* res.docs_read, res.docs_written, res.last_seq */
}
free((void *)res.last_seq);
```

### Bidirectional sync

```c
couchdb_sync_bidi_result res = {0};
if (couchdb_sync_sync(sync, &res) == 0) {
    /* res.push.*, res.pull.* */
}
free((void *)res.push.last_seq);
free((void *)res.pull.last_seq);
```

Notes:
- `result` parameters are optional (`NULL` allowed).
- When provided, `last_seq` is heap-allocated by the library; caller should `free((void *)last_seq)` when present.
- `couchdb_sync_sync()` runs **push then pull** (separate checkpoints/replication ids), similar in structure to PouchDB `sync`.

## How Replication Works (Current MVP)

The implementation follows PouchDB/CouchDB replication concepts but is intentionally simplified.

This library is intentionally **not** a PouchDB-style live replication loop. Sync is explicit and event-driven: the application calls `pull`/`push`/`sync` when needed, which keeps behavior stable and avoids constant background traffic. This is the same sync model used by Willdo's simpler CouchDB sync (one-shot push then pull on selected triggers).

### Pull (remote → local)

1. Load pull checkpoint (`last_seq`) from local `_local/<pull-replication-id>`; default `"0"`.
2. Fetch remote changes in batches:  
   `GET /{db}/_changes?feed=normal&style=all_docs&since=<seq>&limit=100&include_docs=true`
3. For each change item, extract `id`, leaf `rev`, `deleted`, and included `doc` JSON.
4. Store document revisions in local SQLite (`by-sequence` + `document-store` update) inside a transaction per batch.
5. Write updated pull checkpoint and continue until caught up.

### Push (local → remote)

1. Load push checkpoint (local sequence, string form) from local `_local/<push-replication-id>`; default `"0"`.
2. Read local changes from `by-sequence` where `seq > since` (batched, ascending).
3. Ask remote which revs are missing: `POST /{db}/_revs_diff`.
4. Upload missing revisions: `POST /{db}/_bulk_docs` with `new_edits:false`.
5. On success, clear the pending markers for the processed local revisions.
6. Write updated push checkpoint and continue until no local changes remain.

### Bidirectional sync

- Executes `push`, then `pull`.
- Uses separate, direction-specific replication ids and checkpoints (PouchDB-like separation of push/pull replications).

## Local SQLite Storage

On open, the library initializes a schema modeled after PouchDB websql-core stores:

- `metadata-store` — database metadata
- `document-store` — document metadata/winning sequence tracking
- `by-sequence` — per-revision rows (`seq`, `doc_id`, `rev`, `deleted`, `json`) and indexes
- `local-store` — non-replicated local docs, including checkpoints (`_local/<replication-id>`)
- `local-changes` — local revisions awaiting push (drives `couchdb_sync_pending_count()`)
- `attach-store` — attachment storage (schema present; full replication handling is MVP/incomplete)
- `attach-seq-store` — attachment/sequence linkage (schema present)

The storage layer is implemented in `src/store_sqlite.c`. Current behavior is an MVP mapping and does not yet implement full revision-tree merge/conflict semantics.

## Checkpoints and Replication IDs

- Checkpoints are stored locally in `local-store` as `_local/<replication-id>` documents with fields such as `last_seq`, `session_id`, `version`, and `replicator`.
- Pull and push use **different replication ids** (direction-sensitive), so their progress is tracked independently.
- Replication ids are currently deterministic MVP hashes derived from endpoint/path/direction (not byte-for-byte identical to PouchDB's md5-based ids, but serving the same role).

## Project Layout

```text
include/                Public API header(s)
src/                    Library implementation
  couchdb_sync.c        Open/close + public API entry points
  doc.c                 Local document CRUD, listing and pending count
  http_curl.c           HTTP client (libcurl)
  store_sqlite.c        SQLite schema and storage operations
  checkpointer.c        Checkpoint get/write helpers
  replication_id.c      Direction-sensitive replication id generation
  sync_pull.c           Pull replication (remote -> local)
  sync_push.c           Push replication (local -> remote)
  rev.c                 Revision parsing utilities
  util.c                Internal helpers
  internal.h            Internal types and declarations
examples/               One folder per example, each self-contained
  common/               Shared config-file reader for the examples
  pull_once/            pull_once.c + CMakeLists.txt + ask.sh/ask.d/
  simple_sync/          simple_sync.c + CMakeLists.txt + ask.sh/ask.d/
tests/                  CTest-based basic tests
  test_api/             test_api.c + CMakeLists.txt + ask.sh/ask.d/
ask.sh, ask.d/          Task runner (configure/build/compile/test/shared/config)
couchdb.conf.example    Config template (server, database, sqlite path, auth)
couchdb.conf            Local config (gitignored, may hold credentials)
docs/                   Design and API documentation
pages/public/           Static project page (index.html + logo)
PLAN.md                 PouchDB-to-C/SQLite mapping and next steps
```

## Documentation

- [How to Use](docs/howtouse.md) — step-by-step setup, build, integration, and usage guide
- [Tutorial](docs/tutorial.md) — detailed step-by-step tutorial to build a simple app using this library
- [API Reference](docs/api.md) — public types, functions, behavior, ownership, and examples
- [PouchDB Mapping Notes](docs/pouchdb-mapping.md) — inspected PouchDB modules and current C mapping/status
- [PLAN.md](PLAN.md) — implementation plan, schema mapping, and next steps

## Limitations and Roadmap

### Current limitations (MVP)

- No detailed public error reporting (functions return success/failure only)
- Minimal/purpose-built JSON parsing and generation (not a full JSON library integration)
- Pull path uses `changes` with `include_docs=true`; does not yet implement full `revsDiff`/`bulkGet` (or `open_revs`) document fetch flow
- Local revisions use a generated UUID suffix rather than a content hash; full local rev-tree merge/conflict resolution is still not implemented
- Push treats a successful `_bulk_docs` HTTP response as success; per-document errors in the response body are not inspected
- Attachments: schema exists, but end-to-end attachment replication/handling is incomplete
- Pull does not protect locally pending revisions; conflict/`updated_at` resolution is left to the application
- No full PouchDB-style revision-tree merge, winning rev/conflict resolution, or compaction logic
- No live/continuous replication, retry/backoff policies, selectors/filters/views replication options, or remote checkpoint coordination
- Not thread-safe without external synchronization

### Planned/next steps

- Integrate a robust JSON library and typed document models
- Implement pull-side `revsDiff`/`bulkGet`/attachment handling (closer to `getDocs.js`)
- Port/adapt `pouchdb-merge` and `pouchdb-adapter-utils` logic (`parseDoc`, `merge`, `winningRev`, `updateDoc`) for correctness
- Add richer error reporting and configuration options
- Add live/continuous sync, retry/backoff, filtering/selectors, and compaction
- Expand tests (integration tests against CouchDB, conflict/attachment cases)

## PouchDB Reference

Local clone used as reference: `../pouchdb`

Primary modules consulted:
- `pouchdb-replication/src/replicate.js`, `getDocs.js`, `sync.js`, `replicateWrapper.js`, `replication.js`
- `pouchdb-checkpointer/src/index.js`
- `pouchdb-generate-replication-id/src/index.js`
- `pouchdb-adapter-http/src/index.js`
- `pouchdb-adapter-websql-core/src/{index,constants,utils,bulkDocs}.js`
- `pouchdb-adapter-utils/src/{parseDoc,processDocs,updateDoc}.js`
- `pouchdb-merge/src/{merge,winningRev,collectLeaves,...}.js`
