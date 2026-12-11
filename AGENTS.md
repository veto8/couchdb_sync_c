# AGENTS.md — couchdb_sync_c

## What this is

A C library project to sync documents between a CouchDB server and local SQLite storage, modeled after PouchDB/CouchDB replication concepts.

## Stack

- Language: C (C11 target)
- HTTP: libcurl
- JSON: minimal internal parsing for MVP; replace with a full JSON library for complete handling
- Storage: SQLite3
- Build: CMake

## Structure

- `include/` — public API headers
- `src/` — implementation (`couchdb_sync`, `doc`, `http_curl`, `store_sqlite`, `checkpointer`, `replication_id`, `sync_pull`, `sync_push`, `rev`, `util`, `internal.h`)
- `examples/` — one folder per example (`pull_once/`, `simple_sync/`), each with its own `CMakeLists.txt`, `ask.sh` and `ask.d/`; `common/` holds the shared config-file reader
- `tests/` — one folder per test (`test_api/`), each with its own `CMakeLists.txt`, `ask.sh` and `ask.d/`
- `couchdb.conf.example` / `couchdb.conf` — config template and local config (server, DB, SQLite path, optional auth); examples read `couchdb.conf` from the working directory, `$COUCHDB_SYNC_CONFIG` overrides the path
- `ask.sh`, `ask.d/` — task runner (`1` configure+build, `2` compile, `3` test, `4` configure+build shared)
- `docs/` — design/reference notes (`pouchdb-mapping.md`)
- `pages/public/` — static project page (`index.html` + logo)
- `PLAN.md` — mapping from PouchDB replication/storage to C + SQLite

## APIs

- `couchdb_sync_pull()` remote → local
- `couchdb_sync_push()` local → remote
- `couchdb_sync_sync()` bidirectional (push then pull), with separate checkpoints/replication ids
- `couchdb_sync_get()` / `couchdb_sync_put()` / `couchdb_sync_delete()` local document CRUD
- `couchdb_sync_all_docs()` list current documents
- `couchdb_sync_pending_count()` local revisions awaiting push
- `couchdb_sync_doc_free()` / `couchdb_sync_doc_list_free()` release results

## Conventions

- Follow workspace `~/webs/agents/AGENTS.md` conventions (no git commands, no builds/checks by agent, literal naming, no comments unless asked).
- Keep storage behind an interface so sync logic is independent from SQLite schema details.
- Preserve CouchDB document fields (`_id`, `_rev`, `_deleted`) and checkpoint state explicitly.
- MVP scope: pull/push/sync with resumable checkpoints; extend later for revision-tree/full replication behavior, attachments, and live sync.

## Notes

- Local PouchDB clone used as reference: `../pouchdb` (modules: replication, checkpointer, generate-replication-id, adapter-http, adapter-websql-core, adapter-utils, merge).
- This is a reimplementation in C, not a JS port.
- Agent does not build/test; user runs CMake/build on host.
