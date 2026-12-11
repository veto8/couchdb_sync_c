#include "internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *escape_json(const char *s) {
    size_t i;
    size_t n = 0;
    char *out;
    char *p;

    if (!s) return NULL;
    for (i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':
        case '\\':
        case '\b':
        case '\f':
        case '\n':
        case '\r':
        case '\t':
            n += 2;
            break;
        default:
            n += c < 0x20 ? 6 : 1;
            break;
        }
    }
    out = (char *)malloc(n + 1);
    if (!out) return NULL;
    p = out;
    for (i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': *p++ = '\\'; *p++ = '"'; break;
        case '\\': *p++ = '\\'; *p++ = '\\'; break;
        case '\b': *p++ = '\\'; *p++ = 'b'; break;
        case '\f': *p++ = '\\'; *p++ = 'f'; break;
        case '\n': *p++ = '\\'; *p++ = 'n'; break;
        case '\r': *p++ = '\\'; *p++ = 'r'; break;
        case '\t': *p++ = '\\'; *p++ = 't'; break;
        default:
            if (c < 0x20) {
                p += sprintf(p, "\\u%04x", c);
            } else {
                *p++ = (char)c;
            }
            break;
        }
    }
    *p = '\0';
    return out;
}

static int object_body(const char *body, const char **start, size_t *len) {
    const char *p;
    const char *begin;
    int depth = 0;
    int in_str = 0;
    int esc = 0;

    *start = NULL;
    *len = 0;
    if (!body) return 0;
    p = body;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '\0') return 0;
    if (*p != '{') return -1;
    begin = p + 1;
    p++;
    while (*p) {
        char c = *p++;
        if (in_str) {
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
        } else if (c == '"') {
            in_str = 1;
        } else if (c == '{') {
            depth++;
        } else if (c == '}') {
            if (depth == 0) {
                const char *end = p;
                while (*end && isspace((unsigned char)*end)) end++;
                if (*end != '\0') return -1;
                *start = begin;
                *len = (size_t)((p - 1) - begin);
                return 0;
            }
            depth--;
        }
    }
    return -1;
}

static int is_reserved_key(const char *key, size_t len) {
    static const char *const reserved[] = {"_id", "_rev", "_deleted"};
    size_t i;
    for (i = 0; i < sizeof(reserved) / sizeof(reserved[0]); i++) {
        if (strlen(reserved[i]) == len && memcmp(key, reserved[i], len) == 0) {
            return 1;
        }
    }
    return 0;
}

static int append_bytes(char **buf, size_t *cap, size_t *used, const char *data, size_t n) {
    if (*used + n + 1 > *cap) {
        size_t newcap = *cap ? *cap : 64;
        char *tmp;
        while (newcap < *used + n + 1) newcap *= 2;
        tmp = (char *)realloc(*buf, newcap);
        if (!tmp) return -1;
        *buf = tmp;
        *cap = newcap;
    }
    memcpy(*buf + *used, data, n);
    *used += n;
    (*buf)[*used] = '\0';
    return 0;
}

static int strip_reserved_body(const char *start, size_t len, char **out, size_t *out_len) {
    const char *p;
    const char *end;
    char *buf = NULL;
    size_t cap = 0;
    size_t used = 0;
    int count = 0;

    *out = NULL;
    *out_len = 0;
    if (!start || len == 0) return 0;
    p = start;
    end = start + len;
    while (p < end) {
        const char *member_start;
        const char *key_start;
        const char *key_end;
        const char *q;
        int esc = 0;
        int in_str = 0;
        int depth = 0;

        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= end) break;
        member_start = p;
        if (*p != '"') goto fail;

        key_start = p + 1;
        q = key_start;
        esc = 0;
        while (q < end) {
            char c = *q;
            if (esc) {
                esc = 0;
            } else if (c == '\\') {
                esc = 1;
            } else if (c == '"') {
                break;
            }
            q++;
        }
        if (q >= end) goto fail;
        key_end = q;
        q++;

        while (q < end && isspace((unsigned char)*q)) q++;
        if (q >= end || *q != ':') goto fail;
        q++;
        while (q < end && isspace((unsigned char)*q)) q++;

        in_str = 0;
        esc = 0;
        depth = 0;
        while (q < end) {
            char c = *q;
            if (in_str) {
                if (esc) esc = 0;
                else if (c == '\\') esc = 1;
                else if (c == '"') in_str = 0;
            } else if (c == '"') {
                in_str = 1;
            } else if (c == '{' || c == '[') {
                depth++;
            } else if (c == '}' || c == ']') {
                if (depth == 0) goto fail;
                depth--;
            } else if (c == ',' && depth == 0) {
                break;
            }
            q++;
        }
        if (in_str || depth != 0) goto fail;

        if (!is_reserved_key(key_start, (size_t)(key_end - key_start))) {
            if (count > 0 && append_bytes(&buf, &cap, &used, ",", 1) != 0) goto fail;
            if (append_bytes(&buf, &cap, &used, member_start, (size_t)(q - member_start)) != 0) goto fail;
            count++;
        }
        p = q;
        if (p < end && *p == ',') p++;
    }

    *out = buf;
    *out_len = used;
    return 0;

fail:
    free(buf);
    return -1;
}

static char *build_doc_json(const char *id, const char *rev, int deleted, const char *body) {
    const char *start = NULL;
    size_t body_len = 0;
    char *clean = NULL;
    size_t clean_len = 0;
    char *esc_id = NULL;
    char *esc_rev = NULL;
    char *out = NULL;
    size_t need;
    size_t pos = 0;

    if (!id || !rev) return NULL;
    if (object_body(body, &start, &body_len) != 0) return NULL;
    if (strip_reserved_body(start, body_len, &clean, &clean_len) != 0) return NULL;
    esc_id = escape_json(id);
    esc_rev = escape_json(rev);
    if (!esc_id || !esc_rev) goto done;

    need = strlen(esc_id) + strlen(esc_rev) + clean_len + 64;
    out = (char *)malloc(need);
    if (!out) goto done;
    pos += (size_t)snprintf(out + pos, need - pos, "{\"_id\":\"%s\",\"_rev\":\"%s\"", esc_id, esc_rev);
    if (deleted) {
        pos += (size_t)snprintf(out + pos, need - pos, ",\"_deleted\":true");
    }
    if (clean_len > 0) {
        out[pos++] = ',';
        memcpy(out + pos, clean, clean_len);
        pos += clean_len;
    }
    out[pos++] = '}';
    out[pos] = '\0';

done:
    free(clean);
    free(esc_id);
    free(esc_rev);
    return out;
}

static char *next_rev(const char *current_rev) {
    int prefix = 0;
    const char *rev_id = NULL;
    char *uuid;
    char *rev;
    size_t n;

    if (current_rev) {
        if (couchdb_parse_rev(current_rev, &prefix, &rev_id) != 0) {
            prefix = 0;
        }
    }
    prefix += 1;
    uuid = couchdb_generate_uuid();
    if (!uuid) return NULL;
    n = strlen(uuid) + 16;
    rev = (char *)malloc(n);
    if (!rev) {
        free(uuid);
        return NULL;
    }
    snprintf(rev, n, "%d-%s", prefix, uuid);
    free(uuid);
    return rev;
}

static couchdb_sync_doc *make_doc(const char *id, const char *rev, int deleted, const char *json) {
    couchdb_sync_doc *doc = (couchdb_sync_doc *)calloc(1, sizeof(*doc));
    if (!doc) return NULL;
    doc->id = couchdb_strdup(id);
    doc->rev = couchdb_strdup(rev);
    doc->deleted = deleted;
    doc->json = couchdb_strdup(json);
    if (!doc->id || !doc->rev || !doc->json) {
        couchdb_sync_doc_free(doc);
        return NULL;
    }
    return doc;
}

int couchdb_sync_get(couchdb_sync *sync, const char *id, couchdb_sync_doc **out) {
    char *rev = NULL;
    char *json = NULL;
    int deleted = 0;
    int rc;
    couchdb_sync_doc *doc;

    if (out) *out = NULL;
    if (!sync || !id || !out) return -1;
    rc = couchdb_store_get_doc(&sync->store, id, &rev, &deleted, &json);
    if (rc != 0) {
        free(rev);
        free(json);
        return rc;
    }
    doc = (couchdb_sync_doc *)calloc(1, sizeof(*doc));
    if (!doc) {
        free(rev);
        free(json);
        return -1;
    }
    doc->id = couchdb_strdup(id);
    doc->rev = rev;
    doc->deleted = deleted;
    doc->json = json;
    if (!doc->id) {
        couchdb_sync_doc_free(doc);
        return -1;
    }
    *out = doc;
    return 0;
}

int couchdb_sync_put(couchdb_sync *sync, const char *id, const char *json, couchdb_sync_doc **out) {
    char *doc_id = NULL;
    char *cur_rev = NULL;
    char *rev = NULL;
    char *doc_json = NULL;
    couchdb_sync_doc *doc = NULL;
    int rc;

    if (out) *out = NULL;
    if (!sync) return -1;

    if (id) {
        doc_id = couchdb_strdup(id);
    } else {
        doc_id = couchdb_generate_uuid();
    }
    if (!doc_id) return -1;

    rc = couchdb_store_get_doc(&sync->store, doc_id, &cur_rev, NULL, NULL);
    if (rc < 0) {
        free(doc_id);
        return -1;
    }
    rev = next_rev(rc == 0 ? cur_rev : NULL);
    free(cur_rev);
    if (!rev) {
        free(doc_id);
        return -1;
    }

    doc_json = build_doc_json(doc_id, rev, 0, json);
    if (!doc_json) {
        free(doc_id);
        free(rev);
        return -1;
    }

    if (out) {
        doc = make_doc(doc_id, rev, 0, doc_json);
        if (!doc) {
            free(doc_id);
            free(rev);
            free(doc_json);
            return -1;
        }
    }

    if (couchdb_store_begin(&sync->store) != 0) goto fail;
    if (couchdb_store_put_doc_ex(&sync->store, doc_id, rev, 0, doc_json, 1, NULL) != 0) {
        couchdb_store_rollback(&sync->store);
        goto fail;
    }
    if (couchdb_store_commit(&sync->store) != 0) {
        couchdb_store_rollback(&sync->store);
        goto fail;
    }

    if (out) *out = doc;
    free(doc_id);
    free(rev);
    free(doc_json);
    return 0;

fail:
    couchdb_sync_doc_free(doc);
    free(doc_id);
    free(rev);
    free(doc_json);
    return -1;
}

int couchdb_sync_delete(couchdb_sync *sync, const char *id, couchdb_sync_doc **out) {
    char *rev = NULL;
    char *doc_json = NULL;
    couchdb_sync_doc *doc = NULL;
    int deleted = 0;
    int rc;

    if (out) *out = NULL;
    if (!sync || !id) return -1;

    rc = couchdb_store_get_doc(&sync->store, id, &rev, &deleted, NULL);
    if (rc != 0) {
        free(rev);
        return rc;
    }
    if (deleted) {
        free(rev);
        return 1;
    }

    {
        char *next = next_rev(rev);
        free(rev);
        rev = next;
    }
    if (!rev) return -1;

    doc_json = build_doc_json(id, rev, 1, NULL);
    if (!doc_json) {
        free(rev);
        return -1;
    }

    if (out) {
        doc = make_doc(id, rev, 1, doc_json);
        if (!doc) {
            free(rev);
            free(doc_json);
            return -1;
        }
    }

    if (couchdb_store_begin(&sync->store) != 0) goto fail;
    if (couchdb_store_put_doc_ex(&sync->store, id, rev, 1, doc_json, 1, NULL) != 0) {
        couchdb_store_rollback(&sync->store);
        goto fail;
    }
    if (couchdb_store_commit(&sync->store) != 0) {
        couchdb_store_rollback(&sync->store);
        goto fail;
    }

    if (out) *out = doc;
    free(rev);
    free(doc_json);
    return 0;

fail:
    couchdb_sync_doc_free(doc);
    free(rev);
    free(doc_json);
    return -1;
}

int couchdb_sync_all_docs(couchdb_sync *sync, const couchdb_sync_all_docs_options *options, couchdb_sync_doc_list *out) {
    couchdb_local_change *rows = NULL;
    int count = 0;
    int i;
    sqlite3_int64 skip = 0;
    sqlite3_int64 limit = -1;

    if (!out) return -1;
    out->docs = NULL;
    out->count = 0;
    if (!sync) return -1;

    if (options) {
        skip = (sqlite3_int64)options->skip;
        if (options->limit > 0) limit = (sqlite3_int64)options->limit;
    }

    if (couchdb_store_list_docs(&sync->store, options ? options->include_deleted : 0, skip, limit, &rows, &count) != 0) {
        return -1;
    }
    if (count == 0) {
        couchdb_store_free_changes(rows, count);
        return 0;
    }

    out->docs = (couchdb_sync_doc *)calloc((size_t)count, sizeof(*out->docs));
    if (!out->docs) {
        couchdb_store_free_changes(rows, count);
        return -1;
    }
    for (i = 0; i < count; i++) {
        out->docs[i].id = rows[i].doc_id;
        out->docs[i].rev = rows[i].rev;
        out->docs[i].deleted = rows[i].deleted;
        out->docs[i].json = rows[i].json;
        rows[i].doc_id = NULL;
        rows[i].rev = NULL;
        rows[i].json = NULL;
    }
    out->count = (size_t)count;
    couchdb_store_free_changes(rows, count);
    return 0;
}

long couchdb_sync_pending_count(couchdb_sync *sync) {
    long count = 0;
    if (!sync) return -1;
    if (couchdb_store_pending_count(&sync->store, &count) != 0) return -1;
    return count;
}

void couchdb_sync_doc_free(couchdb_sync_doc *doc) {
    if (!doc) return;
    free(doc->id);
    free(doc->rev);
    free(doc->json);
    free(doc);
}

void couchdb_sync_doc_list_free(couchdb_sync_doc_list *list) {
    size_t i;
    if (!list) return;
    for (i = 0; i < list->count; i++) {
        free(list->docs[i].id);
        free(list->docs[i].rev);
        free(list->docs[i].json);
    }
    free(list->docs);
    list->docs = NULL;
    list->count = 0;
}
