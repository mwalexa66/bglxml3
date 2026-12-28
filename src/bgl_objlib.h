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
 * @file bgl_objlib.h
 * @brief Library object dictionary mapping 128-bit GUIDs to friendly names
 *        from @c library_objects.txt, backed by libdglib @c htab, @c sbuf,
 *        and @c dg_mapfile.
 */

#ifndef BGL_OBJLIB_H
#define BGL_OBJLIB_H

#include "bgl_types.h"

/** @brief Opaque library objects dictionary handle. */
typedef struct bgl_objlib bgl_objlib;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty library objects hash table.
 * @return Newly initialized handle, or NULL on allocation failure.
 */
bgl_objlib BGL_API *bgl_objlib_init(void);

/**
 * @brief Destroy the dictionary and release all keys, slab-pooled names, and table memory.
 * @param lib Dictionary handle (NULL-safe).
 */
void BGL_API bgl_objlib_kill(bgl_objlib *lib);

/**
 * @brief Load GUID-to-name mappings from a narrow file path (e.g. "library_objects.txt").
 *
 * Uses @c dg_mapfile_open() + @c dg_mapline_to_sbuf() for fast zero-copy parsing.
 * Comments beginning with @c ';' and blank lines are skipped; duplicate GUIDs
 * keep the first entry cleanly without leaking memory.
 *
 * @param lib  Target dictionary.
 * @param path Narrow path to library objects text file.
 * @param log  Optional libdglib logger for diagnostics (may be NULL).
 * @return Number of unique entries loaded (>= 0), or -1 if the file could not be opened.
 */
long BGL_API bgl_objlib_load(bgl_objlib *lib, const char *path, dg_logger *log);

/**
 * @brief Wide (@c wchar_t) counterpart to bgl_objlib_load() using @c dg_mapfile_open_w().
 *
 * @param lib   Target dictionary.
 * @param wpath Wide path to library objects text file.
 * @param log   Optional libdglib logger for diagnostics (may be NULL).
 * @return Number of unique entries loaded (>= 0), or -1 if the file could not be opened.
 */
long BGL_API bgl_objlib_load_w(bgl_objlib *lib, const wchar_t *wpath, dg_logger *log);

/**
 * @brief Look up a friendly object name by its 128-bit binary ::bgl_guid in O(1).
 *
 * @param lib  Dictionary handle (NULL-safe).
 * @param guid Binary 128-bit GUID to look up.
 * @return Pointer to slab-pooled ::sbuf holding the object name, or NULL if absent.
 */
const sbuf BGL_API *bgl_objlib_lookup(const bgl_objlib *lib, const bgl_guid *guid);

/**
 * @brief Return the total number of unique GUID mappings stored in @p lib.
 */
size_t BGL_API bgl_objlib_count(const bgl_objlib *lib);

#ifdef __cplusplus
}
#endif

#endif /* BGL_OBJLIB_H */
