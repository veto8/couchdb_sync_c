#ifndef COUCHDB_SYNC_EXAMPLE_CONFIG_FILE_H
#define COUCHDB_SYNC_EXAMPLE_CONFIG_FILE_H

#include <stddef.h>

#include "couchdb_sync.h"

typedef struct {
    char server_url[256];
    char db_name[128];
    char sqlite_path[512];
    char username[128];
    char password[256];
} couchdb_sync_config_storage;

int example_config_load(const char *path, couchdb_sync_config_storage *storage,
                        couchdb_sync_config *config);

#endif
