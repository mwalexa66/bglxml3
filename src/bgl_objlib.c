/******************************************************************************
 * MIT License
 *
 * Copyright (c) 2004-2026 Alessandro G. Antonini (Dogging God in Thailand)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/**
 * @file bgl_objlib.c
 * @brief Implementation of the libdglib @c htab-backed library_objects.txt
 *        dictionary replacing the legacy chrmempool array.
 */

#include "bgl_objlib.h"
#include "bgl_tables.h"

struct bgl_objlib {
    htab *table;
};

/* Hash 16-byte canonical bgl_guid using libdglib FNV-1a */
static size_t objlib_guid_hash(const void *key, void *user_ctx)
{
    const bgl_guid *g = (const bgl_guid *)key;
    (void)user_ctx;
    return (size_t)dg_fnv1a_64(g, sizeof(*g));
}

static int objlib_guid_cmp(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return memcmp(a, b, sizeof(bgl_guid));
}

static void objlib_free_key(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    free(ptr);
}

static void objlib_free_val(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    sbuf_kill((sbuf *)ptr);
}

bgl_objlib BGL_API *bgl_objlib_init(void)
{
    bgl_objlib *lib;

    lib = (bgl_objlib *)malloc(sizeof(*lib));
    if (lib == NULL) {
        return NULL;
    }

    /* Pre-size for ~6,300+ FSX library objects to avoid early rehashes */
    lib->table = htab_init(8192, objlib_guid_hash, objlib_guid_cmp);
    if (lib->table == NULL) {
        free(lib);
        return NULL;
    }

    return lib;
}

void BGL_API bgl_objlib_kill(bgl_objlib *lib)
{
    if (lib == NULL) {
        return;
    }
    if (lib->table != NULL) {
        htab_kill(lib->table, objlib_free_key, objlib_free_val, NULL);
        lib->table = NULL;
    }
    free(lib);
}

static long objlib_parse_mapped(bgl_objlib *lib, dg_mapfile *mf, dg_logger *log)
{
    sbuf   *line;
    sbuf   *name_tmp;
    long    loaded = 0;
    size_t  dupes = 0;
    ssize_t nread;

    line = sbuf_init(256);
    name_tmp = sbuf_init(128);
    if (line == NULL || name_tmp == NULL) {
        sbuf_kill(line);
        sbuf_kill(name_tmp);
        return -1;
    }

    while ((nread = dg_mapline_to_sbuf(line, mf)) >= 0) {
        const char *text;
        const char *semi;
        const char *lbrace;
        const char *rbrace;
        size_t      name_len;
        bgl_guid    guid;
        bgl_guid   *key_copy;
        sbuf       *val_copy;

        (void)nread;
        sbuf_trim(line);
        if (sbuf_is_empty(line)) {
            continue;
        }

        text = sbuf_cstr(line);
        if (text[0] == ';') {
            continue;
        }

        /* Strip trailing inline ';' comment if present */
        semi = strchr(text, ';');
        if (semi != NULL) {
            sbuf_truncate(line, (size_t)(semi - text));
            sbuf_trim(line);
            if (sbuf_is_empty(line)) {
                continue;
            }
            text = sbuf_cstr(line);
        }

        /* Expect format: "<name>  {xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}" */
        lbrace = strchr(text, '{');
        if (lbrace == NULL) {
            continue;
        }
        rbrace = strchr(lbrace + 1, '}');
        if (rbrace == NULL) {
            continue;
        }

        if (bgl_guid_parse(lbrace, &guid) != 0) {
            continue;
        }

        if (htab_contains(lib->table, &guid)) {
            ++dupes;
            continue;
        }

        name_len = (size_t)(lbrace - text);
        sbuf_clear(name_tmp);
        if (sbuf_append_mem(name_tmp, text, name_len) != 0) {
            continue;
        }
        sbuf_trim(name_tmp);
        if (sbuf_is_empty(name_tmp)) {
            continue;
        }

        key_copy = (bgl_guid *)malloc(sizeof(*key_copy));
        val_copy = sbuf_clone(name_tmp);
        if (key_copy == NULL || val_copy == NULL) {
            free(key_copy);
            sbuf_kill(val_copy);
            sbuf_kill(line);
            sbuf_kill(name_tmp);
            return -1;
        }
        *key_copy = guid;

        if (htab_insert(lib->table, key_copy, val_copy, NULL) < 0) {
            free(key_copy);
            sbuf_kill(val_copy);
            sbuf_kill(line);
            sbuf_kill(name_tmp);
            return -1;
        }
        ++loaded;
    }

    sbuf_kill(line);
    sbuf_kill(name_tmp);

    if (log != NULL) {
        dg_log_verbose(log, "Loaded %ld unique library objects (%lu duplicates ignored)",
                       loaded, (unsigned long)dupes);
    }
    return loaded;
}

long BGL_API bgl_objlib_load(bgl_objlib *lib, const char *path, dg_logger *log)
{
    dg_mapfile *mf;
    long        rc;

    if (lib == NULL || path == NULL || *path == '\0') {
        return -1;
    }
    mf = dg_mapfile_open(path);
    if (mf == NULL) {
        if (log != NULL) {
            dg_log_verbose(log, "Library object catalog not found: %s", path);
        }
        return -1;
    }
    rc = objlib_parse_mapped(lib, mf, log);
    dg_mapfile_close(mf);
    return rc;
}

long BGL_API bgl_objlib_load_w(bgl_objlib *lib, const wchar_t *wpath, dg_logger *log)
{
    dg_mapfile *mf;
    long        rc;

    if (lib == NULL || wpath == NULL || *wpath == L'\0') {
        return -1;
    }
    mf = dg_mapfile_open_w(wpath);
    if (mf == NULL) {
        if (log != NULL) {
            sbuf_w *ws = sbuf_from_cstr_w(wpath);
            sbuf   *u8 = (ws != NULL) ? sbuf_to_utf8_w(ws) : NULL;
            dg_log_verbose(log, "Library object catalog not found: %s",
                           (u8 != NULL) ? sbuf_cstr(u8) : "<wide-path>");
            sbuf_kill(u8);
            sbuf_kill_w(ws);
        }
        return -1;
    }
    rc = objlib_parse_mapped(lib, mf, log);
    dg_mapfile_close(mf);
    return rc;
}

const sbuf BGL_API *bgl_objlib_lookup(const bgl_objlib *lib, const bgl_guid *guid)
{
    if (lib == NULL || lib->table == NULL || guid == NULL) {
        return NULL;
    }
    return (const sbuf *)htab_search(lib->table, guid);
}

size_t BGL_API bgl_objlib_count(const bgl_objlib *lib)
{
    if (lib == NULL || lib->table == NULL) {
        return 0;
    }
    return htab_size(lib->table);
}
