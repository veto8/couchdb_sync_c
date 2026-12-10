#include <stdio.h>
#include <stdlib.h>

#include "couchdb_sync.h"
#include "config_file.h"

static void print_usage(const char *prog) {
    fprintf(stderr, "Usage: %s [server_url] [db_name] [sqlite_path] [username] [password]\n", prog);
    fprintf(stderr, "  config: $COUCHDB_SYNC_CONFIG or ./couchdb.conf\n");
    fprintf(stderr, "  defaults: http://127.0.0.1:5984 example example.sqlite3 (no auth)\n");
}

int main(int argc, char **argv) {
    couchdb_sync_config config = {0};
    couchdb_sync_config_storage storage;
    const char *config_path = getenv("COUCHDB_SYNC_CONFIG");
    couchdb_sync *sync = NULL;
    couchdb_sync_result result = {0};

    if (argc > 6) {
        print_usage(argv[0]);
        return 1;
    }

    if (config_path == NULL) {
        config_path = "couchdb.conf";
    }
    if (example_config_load(config_path, &storage, &config) != 0) {
        fprintf(stderr, "config %s not found - using defaults\n", config_path);
    }

    if (argc > 1) {
        config.server_url = argv[1];
    }
    if (argc > 2) {
        config.db_name = argv[2];
    }
    if (argc > 3) {
        config.sqlite_path = argv[3];
    }
    if (argc > 4) {
        config.username = argv[4];
    }
    if (argc > 5) {
        config.password = argv[5];
    }

    if (couchdb_sync_open(&config, &sync) != 0) {
        fprintf(stderr, "open failed\n");
        return 1;
    }

    if (couchdb_sync_pull(sync, &result) != 0) {
        fprintf(stderr, "pull failed\n");
        free((void *)result.last_seq);
        couchdb_sync_close(sync);
        return 1;
    }

    printf("docs_read=%ld docs_written=%ld last_seq=%s\n",
           result.docs_read, result.docs_written,
           result.last_seq ? result.last_seq : "(null)");
    free((void *)result.last_seq);
    couchdb_sync_close(sync);
    return 0;
}
