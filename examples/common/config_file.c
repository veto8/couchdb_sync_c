#include "config_file.h"

#include <stdio.h>
#include <string.h>

static char *trim(char *s) {
    char *end;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
        s++;
    }
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        end--;
    }
    *end = '\0';
    return s;
}

static void copy_value(char *dst, size_t size, const char *value) {
    size_t len = strlen(value);

    if (len >= 2 &&
        ((value[0] == '"' && value[len - 1] == '"') ||
         (value[0] == '\'' && value[len - 1] == '\''))) {
        value++;
        len -= 2;
    }
    if (len >= size) {
        len = size - 1;
    }
    memcpy(dst, value, len);
    dst[len] = '\0';
}

static void set_defaults(couchdb_sync_config_storage *storage) {
    copy_value(storage->server_url, sizeof storage->server_url, "http://127.0.0.1:5984");
    copy_value(storage->db_name, sizeof storage->db_name, "example");
    copy_value(storage->sqlite_path, sizeof storage->sqlite_path, "example.sqlite3");
    storage->username[0] = '\0';
    storage->password[0] = '\0';
}

static FILE *open_config(const char *path) {
    FILE *file;
    char candidate[1024];
    int depth;

    file = fopen(path, "r");
    if (file != NULL || strchr(path, '/') != NULL) {
        return file;
    }
    for (depth = 1; depth <= 3 && file == NULL; depth++) {
        size_t len = 0;
        int i;

        candidate[0] = '\0';
        for (i = 0; i < depth; i++) {
            len += (size_t)snprintf(candidate + len, sizeof candidate - len, i == 0 ? ".." : "/..");
        }
        snprintf(candidate + len, sizeof candidate - len, "/%s", path);
        file = fopen(candidate, "r");
    }
    return file;
}

int example_config_load(const char *path, couchdb_sync_config_storage *storage,
                        couchdb_sync_config *config) {
    FILE *file;
    char line[1024];
    int found = 0;

    set_defaults(storage);

    file = open_config(path);
    if (file != NULL) {
        while (fgets(line, sizeof line, file) != NULL) {
            char *key = trim(line);
            char *value;
            char *eq;

            if (*key == '\0' || *key == '#') {
                continue;
            }
            eq = strchr(key, '=');
            if (eq == NULL) {
                continue;
            }
            *eq = '\0';
            key = trim(key);
            value = trim(eq + 1);

            if (strcmp(key, "server_url") == 0) {
                copy_value(storage->server_url, sizeof storage->server_url, value);
            } else if (strcmp(key, "db_name") == 0) {
                copy_value(storage->db_name, sizeof storage->db_name, value);
            } else if (strcmp(key, "sqlite_path") == 0) {
                copy_value(storage->sqlite_path, sizeof storage->sqlite_path, value);
            } else if (strcmp(key, "username") == 0) {
                copy_value(storage->username, sizeof storage->username, value);
            } else if (strcmp(key, "password") == 0) {
                copy_value(storage->password, sizeof storage->password, value);
            }
        }
        fclose(file);
        found = 1;
    }

    config->server_url = storage->server_url;
    config->db_name = storage->db_name;
    config->sqlite_path = storage->sqlite_path;
    config->username = storage->username[0] != '\0' ? storage->username : NULL;
    config->password = storage->password[0] != '\0' ? storage->password : NULL;

    return found ? 0 : 1;
}
