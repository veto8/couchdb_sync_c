# API Reference

This document describes the public C interface exposed by `include/couchdb_sync.h`.

## Header

```c
#include "couchdb_sync.h"
```

The header is C and C++ compatible (`extern "C"` when included from C++).

## Types

### `couchdb_sync`

```c
typedef struct couchdb_sync couchdb_sync;
```

Opaque handle representing an open sync context. It holds:
- resolved configuration (server URL, database name, SQLite path, optional credentials)
- HTTP client state (libcurl)
- local SQLite store handle
- direction-specific replication ids (pull and push)
- a session id used for checkpoint writes

Create with `couchdb_sync_open()` and destroy with `couchdb_sync_close()`.

### `couchdb_sync_config`

```c
typedef struct {
    const char *server_url;
    const char *db_name;
    const char *sqlite_path;
    const char *username;
    const char *password;
} couchdb_sync_config;
```

Configuration for opening a sync context.

| Field | Required | Description |
|---|---|---|
| `server_url` | yes | CouchDB server base URL, e.g. `http://127.0.0.1:5984` or `https://db.example.com` |
| `db_name` | yes | Remote database name, e.g. `mydb` |
| `sqlite_path` | yes | Path to local SQLite database file (created/opened by the library) |
| `username` | no | HTTP basic auth username (`NULL` to disable) |
| `password` | no | HTTP basic auth password |

Notes:
- `server_url`, `db_name`, and `sqlite_path` must be non-`NULL`.
- String values are copied by `couchdb_sync_open()`; the caller retains ownership of the input strings.
- Basic auth is applied when `username` is provided.

### `couchdb_sync_result`

```c
typedef struct {
    long docs_read;
    long docs_written;
    const char *last_seq;
} couchdb_sync_result;
```

Result of a one-direction replication run (`pull` or `push`).

| Field | Description |
|---|---|
| `docs_read` | Number of change entries/documents read from the source side during the run |
| `docs_written` | Number of documents written/applied to the target side during the run |
| `last_seq` | Final checkpoint sequence for the run (heap-allocated string), or `NULL` on failure/when unavailable |

Semantics by direction:
- **Pull:** `docs_read` counts remote change items processed; `docs_written` counts docs stored locally; `last_seq` is the remote CouchDB changes sequence checkpoint.
- **Push:** `docs_read` counts local `by-sequence` change rows scanned; `docs_written` counts docs uploaded to CouchDB in `_bulk_docs` batches (after `_revs_diff` filtering); `last_seq` is the local SQLite sequence checkpoint (string form).

Ownership/lifetime:
- On success with a non-`NULL` `result`, `last_seq` points to memory allocated by the library. The caller is responsible for releasing it with `free((void *)result->last_seq)` when no longer needed.
- If `result` is passed as `NULL`, the library does not expose `last_seq`.
- `docs_read` and `docs_written` are set to `0` at the start of a run when `result` is non-`NULL`.

### `couchdb_sync_bidi_result`

```c
typedef struct {
    couchdb_sync_result push;
    couchdb_sync_result pull;
} couchdb_sync_bidi_result;
```

Combined result for `couchdb_sync_sync()`.

| Field | Description |
|---|---|
| `push` | Result of the push phase (local → remote) |
| `pull` | Result of the pull phase (remote → local) |

Ownership/lifetime:
- If `result` is non-`NULL`, each of `push.last_seq` and `pull.last_seq` may be heap-allocated and must be freed by the caller when present.
- If `result` is `NULL`, the library frees internal sequence strings.

### `couchdb_sync_doc`

```c
typedef struct {
    char *id;
    char *rev;
    int deleted;
    char *json;
} couchdb_sync_doc;
```

One locally stored document revision.

| Field | Description |
|---|---|
| `id` | Document id |
| `rev` | Revision string (`<prefix>-<hash>`) |
| `deleted` | Non-zero when this is a tombstone revision |
| `json` | Full stored document JSON, including `_id`, `_rev`, and `_deleted` when applicable |

Documents returned by `couchdb_sync_get()`, `couchdb_sync_put()` and
`couchdb_sync_delete()` are heap-allocated and must be released with
`couchdb_sync_doc_free()`.

### `couchdb_sync_all_docs_options`

```c
typedef struct {
    int include_deleted;
    size_t skip;
    size_t limit;
} couchdb_sync_all_docs_options;
```

Options for `couchdb_sync_all_docs()`.

| Field | Default | Description |
|---|---|---|
| `include_deleted` | `0` | Include tombstone revisions |
| `skip` | `0` | Number of documents to skip |
| `limit` | `0` | Maximum number of documents; `0` means no limit |

### `couchdb_sync_doc_list`

```c
typedef struct {
    couchdb_sync_doc *docs;
    size_t count;
} couchdb_sync_doc_list;
```

Result of `couchdb_sync_all_docs()`. Release with
`couchdb_sync_doc_list_free()`.


## Functions

### `couchdb_sync_open`

```c
int couchdb_sync_open(const couchdb_sync_config *config, couchdb_sync **out);
```

Opens and initializes a sync context.

Behavior:
1. Validates required config fields (`server_url`, `db_name`, `sqlite_path`) and `out`.
2. Copies configuration strings.
3. Initializes HTTP client state (libcurl globals and per-context settings).
4. Opens/creates the SQLite database at `sqlite_path`.
5. Initializes the local schema (tables and indexes aligned with PouchDB websql-core store names).
6. Computes direction-specific replication ids for pull and push.
7. Generates a session id for checkpoint writes.
8. Returns an opaque handle via `*out` on success.

Parameters:
- `config`: pointer to configuration (must remain valid only for the duration of the call; values are copied)
- `out`: receives the created handle on success

Returns:
- `0` on success
- non-zero on failure (invalid arguments, allocation failure, HTTP/store initialization failure, etc.)

### `couchdb_sync_pull`

```c
int couchdb_sync_pull(couchdb_sync *sync, couchdb_sync_result *result);
```

Replicates changes from the remote CouchDB database to the local SQLite store (remote → local), resuming from the stored pull checkpoint.

Behavior (MVP):
1. Reads pull checkpoint (`last_seq`) from local store using the pull replication id; defaults to `"0"` if none.
2. Requests changes in batches: `GET /{db}/_changes?feed=normal&style=all_docs&since=<seq>&limit=100&include_docs=true`.
3. For each change item, extracts document id/rev/deleted and included doc JSON and stores it locally.
4. Applies each batch in a local transaction and writes the updated pull checkpoint.
5. Continues until a batch yields no processable results/end condition, then returns final counters and `last_seq`.

Parameters:
- `sync`: open sync handle
- `result`: optional output result; may be `NULL`

Returns:
- `0` on success
- non-zero on failure (HTTP/request error, parse/storage/checkpoint failure)

### `couchdb_sync_push`

```c
int couchdb_sync_push(couchdb_sync *sync, couchdb_sync_result *result);
```

Replicates local changes from SQLite to the remote CouchDB database (local → remote), resuming from the stored push checkpoint.

Behavior (MVP):
1. Reads push checkpoint (local sequence, stored as string) from local store using the push replication id; defaults to `"0"` if none.
2. Reads local changes from `by-sequence` in batches (`seq > since`, ordered ascending).
3. Builds `_revs_diff` request for batch revisions and calls `POST /{db}/_revs_diff`.
4. Uploads missing revisions via `POST /{db}/_bulk_docs` with `{"new_edits": false, "docs": [...]}`.
5. Writes updated push checkpoint after successful batch handling.
6. Continues until no more local changes are found.

Parameters:
- `sync`: open sync handle
- `result`: optional output result; may be `NULL`

Returns:
- `0` on success
- non-zero on failure

Notes:
- If `_revs_diff` cannot be completed/parsed for a batch, the implementation falls back to attempting upload of batch docs.
- Pushed document bodies are taken from stored local revision JSON.

### `couchdb_sync_sync`

```c
int couchdb_sync_sync(couchdb_sync *sync, couchdb_sync_bidi_result *result);
```

Runs bidirectional synchronization using separated directional operations.

Behavior:
1. Runs `push` (local → remote).
2. Runs `pull` (remote → local).
3. Returns combined results in `result` when provided.

Parameters:
- `sync`: open sync handle
- `result`: optional combined output; may be `NULL`

Returns:
- `0` only if both push and pull succeed
- non-zero if either direction fails (results for executed phases may still be populated in `result`)

Checkpointing:
- Pull and push use different replication ids and therefore independent checkpoints, similar to PouchDB running two replications for `sync`.

### `couchdb_sync_close`

```c
void couchdb_sync_close(couchdb_sync *sync);
```

Closes and frees a sync context.

Behavior:
- closes the SQLite store
- releases HTTP/config/session/replication-id resources
- frees the handle

Safe to call with `NULL`.

### `couchdb_sync_get`

```c
int couchdb_sync_get(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
```

Reads the current winning revision of a local document.

Parameters:
- `sync`: open sync handle
- `id`: document id
- `out`: receives a heap-allocated document; release with `couchdb_sync_doc_free()`

Returns:
- `0` when the document exists (including a tombstone; check `deleted`)
- `1` when the document is unknown locally
- `-1` on invalid arguments or storage failure

### `couchdb_sync_put`

```c
int couchdb_sync_put(couchdb_sync *sync, const char *id, const char *json, couchdb_sync_doc **out);
```

Creates or updates a local document and marks it for the next push.

Parameters:
- `sync`: open sync handle
- `id`: document id, or `NULL` to generate a UUID
- `json`: document body as a JSON object (may be `NULL` or empty for `{}`)
- `out`: optional output document; may be `NULL`

Behavior:
- The library owns `_id`, `_rev` and `_deleted`. Any `_id`, `_rev` or `_deleted`
  members in the body are ignored, so the full JSON returned by
  `couchdb_sync_get()` can be passed back after editing.
- On create, the revision prefix starts at `1`; on update it is the current
  prefix plus one.
- When the current revision is a tombstone, a put recreates the document with a
  new revision derived from the tombstone.
- The write is stored in `by-sequence` and `document-store` inside one
  transaction and recorded in `local-changes` as pending.

Returns:
- `0` on success
- `-1` on invalid arguments, invalid JSON body (not an object) or storage failure

### `couchdb_sync_delete`

```c
int couchdb_sync_delete(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
```

Creates a tombstone revision for a local document and marks it for the next
push.

Parameters:
- `sync`: open sync handle
- `id`: document id
- `out`: optional output tombstone document; may be `NULL`

Returns:
- `0` on success
- `1` when the document is unknown or already deleted
- `-1` on invalid arguments or storage failure

### `couchdb_sync_all_docs`

```c
int couchdb_sync_all_docs(couchdb_sync *sync, const couchdb_sync_all_docs_options *options, couchdb_sync_doc_list *out);
```

Lists current winning revisions ordered by document id.

The list includes every winning document in the local store, including
`_design/*` documents if the database has them. Callers that only want one
document type should filter on the `type` field in `json`.

Parameters:
- `sync`: open sync handle
- `options`: optional options; may be `NULL` (no deleted documents, no
  skip/limit)
- `out`: receives the result; release with `couchdb_sync_doc_list_free()`

Returns:
- `0` on success (an empty list is success)
- `-1` on invalid arguments or storage failure

### `couchdb_sync_pending_count`

```c
long couchdb_sync_pending_count(couchdb_sync *sync);
```

Returns the number of distinct documents with local revisions that have not yet
been pushed to CouchDB. A successful push clears the pending marker for every
processed local revision.

Returns:
- number of pending documents (`>= 0`)
- `-1` on invalid arguments or storage failure

### `couchdb_sync_doc_free`

```c
void couchdb_sync_doc_free(couchdb_sync_doc *doc);
```

Frees a document returned by `couchdb_sync_get()`, `couchdb_sync_put()` or
`couchdb_sync_delete()`. Safe to call with `NULL`.

### `couchdb_sync_doc_list_free`

```c
void couchdb_sync_doc_list_free(couchdb_sync_doc_list *list);
```

Frees a list returned by `couchdb_sync_all_docs()` and resets it to empty.
Safe to call with `NULL`.

## Local Storage Model (MVP)

The SQLite schema is initialized by `couchdb_sync_open()` and is modeled after PouchDB's websql-core stores:

- `metadata-store`
- `document-store`
- `by-sequence` (+ indexes)
- `local-store` (used for checkpoints as `_local/<replication-id>`)
- `local-changes` (local revisions awaiting push; drives `couchdb_sync_pending_count()`)
- `attach-store`
- `attach-seq-store` (+ indexes)

Current replication behavior stores/pushes document revision records and updates document metadata in a simplified way suitable for MVP. Full PouchDB-style revision-tree/conflict semantics are not yet implemented.

## Error Handling and Limitations

- Functions return `0` on success and `-1` on failure; `couchdb_sync_get()` and `couchdb_sync_delete()` return `1` for a missing (or already deleted) document. There is no detailed public error code/message API yet.
- HTTP failures and non-2xx responses are treated as replication failures for the affected run. Push does not inspect per-document errors inside a successful `_bulk_docs` response yet.
- JSON handling is minimal and purpose-built for current replication paths; a full JSON library is planned for robustness.
- Pull currently uses `changes` with `include_docs=true` (MVP path), not a full `revsDiff`/`bulkGet` (or `open_revs`) flow.
- Attachments, full rev-tree merge/winning/conflict logic, live/continuous replication, retry/backoff, filtered/selector replication, and remote checkpoint coordination are not fully implemented.
- Pull does not protect locally pending revisions: the caller decides how to merge or resolve conflicts (for example by comparing an `updated_at` field) and when to push.
- The library is not thread-safe unless externally synchronized.

## Usage Examples

### Pull (remote → local)

```c
#include <stdio.h>
#include <stdlib.h>
#include "couchdb_sync.h"

int main(void) {
    couchdb_sync_config config = {0};
    couchdb_sync *sync = NULL;
    couchdb_sync_result result = {0};

    config.server_url = "http://127.0.0.1:5984";
    config.db_name = "example";
    config.sqlite_path = "example.sqlite3";

    if (couchdb_sync_open(&config, &sync) != 0) return 1;
    if (couchdb_sync_pull(sync, &result) != 0) {
        couchdb_sync_close(sync);
        return 1;
    }

    printf("read=%ld written=%ld last_seq=%s\n",
           result.docs_read, result.docs_written,
           result.last_seq ? result.last_seq : "(null)");

    free((void *)result.last_seq);
    couchdb_sync_close(sync);
    return 0;
}
```

### Local documents (create, read, update, delete)

```c
couchdb_sync_doc *doc = NULL;
couchdb_sync_doc_list list = {0};
couchdb_sync_all_docs_options options = {0};
char id[128];

if (couchdb_sync_put(sync, NULL, "{\"type\":\"note\",\"title\":\"Hello\"}", &doc) == 0) {
    snprintf(id, sizeof(id), "%s", doc->id);
    couchdb_sync_doc_free(doc);

    if (couchdb_sync_get(sync, id, &doc) == 0) {
        /* doc->id, doc->rev, doc->deleted, doc->json */
        couchdb_sync_doc_free(doc);
    }

    couchdb_sync_put(sync, id, "{\"type\":\"note\",\"title\":\"Hello again\"}", NULL);
    couchdb_sync_delete(sync, id, NULL);
}

if (couchdb_sync_all_docs(sync, &options, &list) == 0) {
    /* list.count, list.docs[i] */
    couchdb_sync_doc_list_free(&list);
}

printf("pending=%ld\n", couchdb_sync_pending_count(sync));
```

The body passed to `couchdb_sync_put()` is a JSON object without CouchDB
metadata. The library adds `_id`, `_rev` and `_deleted` itself.

### Push (local → remote)

```c
couchdb_sync_result res = {0};
if (couchdb_sync_push(sync, &res) == 0) {
    /* use res.docs_read, res.docs_written, res.last_seq */
    free((void *)res.last_seq);
}
```

### Bidirectional sync

```c
couchdb_sync_bidi_result res = {0};
if (couchdb_sync_sync(sync, &res) == 0) {
    /* res.push and res.pull populated */
}
free((void *)res.push.last_seq);
free((void *)res.pull.last_seq);
```
