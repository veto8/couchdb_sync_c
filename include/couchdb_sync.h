#ifndef COUCHDB_SYNC_H
#define COUCHDB_SYNC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct couchdb_sync couchdb_sync;

typedef struct {
    const char *server_url;
    const char *db_name;
    const char *sqlite_path;
    const char *username;
    const char *password;
} couchdb_sync_config;

typedef struct {
    long docs_read;
    long docs_written;
    const char *last_seq;
} couchdb_sync_result;

typedef struct {
    couchdb_sync_result push;
    couchdb_sync_result pull;
} couchdb_sync_bidi_result;

typedef struct {
    char *id;
    char *rev;
    int deleted;
    char *json;
} couchdb_sync_doc;

typedef struct {
    int include_deleted;
    size_t skip;
    size_t limit;
} couchdb_sync_all_docs_options;

typedef struct {
    couchdb_sync_doc *docs;
    size_t count;
} couchdb_sync_doc_list;

int couchdb_sync_open(const couchdb_sync_config *config, couchdb_sync **out);
int couchdb_sync_pull(couchdb_sync *sync, couchdb_sync_result *result);
int couchdb_sync_push(couchdb_sync *sync, couchdb_sync_result *result);
int couchdb_sync_sync(couchdb_sync *sync, couchdb_sync_bidi_result *result);
void couchdb_sync_close(couchdb_sync *sync);

int couchdb_sync_get(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
int couchdb_sync_put(couchdb_sync *sync, const char *id, const char *json, couchdb_sync_doc **out);
int couchdb_sync_delete(couchdb_sync *sync, const char *id, couchdb_sync_doc **out);
int couchdb_sync_all_docs(couchdb_sync *sync, const couchdb_sync_all_docs_options *options, couchdb_sync_doc_list *out);
long couchdb_sync_pending_count(couchdb_sync *sync);
void couchdb_sync_doc_free(couchdb_sync_doc *doc);
void couchdb_sync_doc_list_free(couchdb_sync_doc_list *list);

#ifdef __cplusplus
}
#endif

#endif
