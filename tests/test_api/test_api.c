#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "couchdb_sync.h"

static int failures = 0;

static void check(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        failures++;
    }
}

static void remove_db_files(void) {
    remove("test_api.sqlite3");
    remove("test_api.sqlite3-wal");
    remove("test_api.sqlite3-shm");
}

int main(void) {
    couchdb_sync *sync = NULL;
    couchdb_sync_config config = {0};
    couchdb_sync_doc *doc = NULL;
    couchdb_sync_doc *read = NULL;
    couchdb_sync_doc_list list = {0};
    couchdb_sync_all_docs_options options = {0};
    char id[128];
    int rc;

    remove_db_files();

    rc = couchdb_sync_open(NULL, &sync);
    check(rc != 0, "open rejects NULL config");

    config.server_url = "http://127.0.0.1:5984";
    config.db_name = "example";
    config.sqlite_path = NULL;
    rc = couchdb_sync_open(&config, &sync);
    check(rc != 0, "open rejects NULL sqlite_path");

    config.sqlite_path = "test_api.sqlite3";
    rc = couchdb_sync_open(&config, &sync);
    check(rc == 0, "open succeeds");
    if (rc != 0) return 1;

    check(couchdb_sync_pending_count(sync) == 0, "pending count starts at 0");

    rc = couchdb_sync_put(sync, NULL, "{\"type\":\"note\",\"title\":\"hello\"}", &doc);
    check(rc == 0 && doc && doc->id && doc->rev, "put creates a document");
    check(doc && strncmp(doc->rev, "1-", 2) == 0, "new document rev starts at 1");
    check(doc && strstr(doc->json, "\"title\":\"hello\"") != NULL, "stored json keeps body");
    check(couchdb_sync_pending_count(sync) == 1, "pending count after put");
    if (!doc) return 1;
    snprintf(id, sizeof(id), "%s", doc->id);
    couchdb_sync_doc_free(doc);
    doc = NULL;

    rc = couchdb_sync_get(sync, id, &read);
    check(rc == 0 && read && strcmp(read->id, id) == 0, "get returns the document");
    check(read && read->deleted == 0, "get reports not deleted");
    check(read && strstr(read->json, "\"type\":\"note\"") != NULL, "get returns the body");
    couchdb_sync_doc_free(read);
    read = NULL;

    rc = couchdb_sync_get(sync, "missing", &read);
    check(rc == 1 && read == NULL, "get reports missing document");

    rc = couchdb_sync_put(sync, id, "{\"_id\":\"wrong\",\"_rev\":\"99-wrong\",\"_deleted\":true,\"type\":\"note\",\"title\":\"updated\"}", &doc);
    check(rc == 0 && doc && strncmp(doc->rev, "2-", 2) == 0, "update increments rev");
    check(doc && strcmp(doc->id, id) == 0, "update keeps the requested id");
    check(doc && strstr(doc->json, "99-wrong") == NULL && strstr(doc->json, "\"_deleted\"") == NULL, "update strips metadata from body");
    check(doc && strstr(doc->json, "\"title\":\"updated\"") != NULL, "update keeps body fields");
    check(couchdb_sync_pending_count(sync) == 1, "pending count stays 1 for one document");
    couchdb_sync_doc_free(doc);
    doc = NULL;

    rc = couchdb_sync_all_docs(sync, &options, &list);
    check(rc == 0 && list.count == 1, "all_docs returns one document");
    check(list.count == 1 && list.docs[0].deleted == 0, "all_docs returns current revision");
    couchdb_sync_doc_list_free(&list);

    rc = couchdb_sync_delete(sync, id, &doc);
    check(rc == 0 && doc && doc->deleted == 1, "delete tombstones the document");
    check(doc && strncmp(doc->rev, "3-", 2) == 0, "delete increments rev");
    couchdb_sync_doc_free(doc);
    doc = NULL;

    rc = couchdb_sync_get(sync, id, &read);
    check(rc == 0 && read && read->deleted == 1, "get returns tombstone");
    couchdb_sync_doc_free(read);
    read = NULL;

    options.include_deleted = 0;
    rc = couchdb_sync_all_docs(sync, &options, &list);
    check(rc == 0 && list.count == 0, "all_docs hides tombstones by default");
    couchdb_sync_doc_list_free(&list);

    options.include_deleted = 1;
    rc = couchdb_sync_all_docs(sync, &options, &list);
    check(rc == 0 && list.count == 1, "all_docs can include tombstones");
    check(list.count == 1 && list.docs[0].deleted == 1, "all_docs tombstone is marked deleted");
    couchdb_sync_doc_list_free(&list);

    rc = couchdb_sync_delete(sync, id, NULL);
    check(rc == 1, "deleting a tombstone reports not found");

    rc = couchdb_sync_put(sync, id, "{\"type\":\"note\",\"title\":\"again\"}", &doc);
    check(rc == 0 && doc && strncmp(doc->rev, "4-", 2) == 0, "put recreates a tombstone");
    couchdb_sync_doc_free(doc);
    doc = NULL;

    options.include_deleted = 0;
    rc = couchdb_sync_all_docs(sync, &options, &list);
    check(rc == 0 && list.count == 1, "recreated document appears in all_docs");
    couchdb_sync_doc_list_free(&list);

    check(couchdb_sync_pending_count(sync) == 1, "pending count covers local revisions");

    couchdb_sync_close(sync);
    remove_db_files();

    if (failures != 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
