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
 * @file bgl_scan.c
 * @brief Core BGL SAX scanner lifecycle, header validation, section sorting,
 *        bitset filtering, and cross-reference index management.
 */

#include "bgl_scan_priv.h"
#include <math.h>
#include <stdarg.h>

/* =========================================================================
 * Destructors & Hash Helpers for libdglib Containers
 * ========================================================================= */

static void free_sbuf_item(void *item, void *user_ctx)
{
    (void)user_ctx;
    sbuf_kill((sbuf *)item);
}

static size_t u32_hash_fn(const void *key, void *user_ctx)
{
    const dg_u32 *v = (const dg_u32 *)key;
    (void)user_ctx;
    return (size_t)dg_fnv1a_32(v, sizeof(*v));
}

static int u32_cmp_fn(const void *a, const void *b, void *user_ctx)
{
    const dg_u32 *va = (const dg_u32 *)a;
    const dg_u32 *vb = (const dg_u32 *)b;
    (void)user_ctx;
    if (*va < *vb) {
        return -1;
    }
    return (*va > *vb) ? 1 : 0;
}

static void free_raw_ptr(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    free(ptr);
}

static void free_offset_dlist(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dlist_kill((dlist *)ptr, dlist_freenode_cb, NULL);
}

static void free_cstr_key(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dg_strfree(ptr);
}

/* =========================================================================
 * Portable C89 Signed Readers & sbuf String Helpers
 * ========================================================================= */

int bgl_mget_s8(dg_filemap *fm, int *out)
{
    dg_u8 u;

    if (out == NULL || dg_mget1(fm, &u) != 0) {
        return -1;
    }
    *out = (u & 0x80U) ? ((int)u - 256) : (int)u;
    return 0;
}

int bgl_mget_s16(dg_filemap *fm, int *out)
{
    dg_u16 u;

    if (out == NULL || dg_mget2(fm, &u) != 0) {
        return -1;
    }
    *out = (u & 0x8000U) ? ((int)u - 65536) : (int)u;
    return 0;
}

int bgl_mget_s32(dg_filemap *fm, long *out)
{
    dg_u32 u;

    if (out == NULL || dg_mget4(fm, &u) != 0) {
        return -1;
    }
    if (u >= 0x80000000UL) {
        *out = -(long)(0xFFFFFFFFUL - u) - 1L;
    } else {
        *out = (long)u;
    }
    return 0;
}

int bgl_read_fixed_sbuf(dg_filemap *fm, size_t len, sbuf *dst)
{
    const unsigned char *p;
    size_t               actual;

    if (fm == NULL || dst == NULL) {
        return -1;
    }
    sbuf_clear(dst);
    if (len == 0) {
        return 0;
    }
    p = (const unsigned char *)dg_mview(fm, len);
    if (p == NULL) {
        return -1;
    }

    /* Stop at first embedded NUL byte if present, then trim trailing spaces */
    actual = 0;
    while (actual < len && p[actual] != '\0') {
        ++actual;
    }
    if (actual > 0 && sbuf_append_mem(dst, p, actual) != 0) {
        return -1;
    }
    sbuf_right_trim(dst);
    return 0;
}

int bgl_read_bounded_cstr(dg_filemap *fm, size_t limit_end, sbuf *dst)
{
    size_t               pos;
    size_t               avail;
    const unsigned char *base;
    size_t               i;

    if (fm == NULL || dst == NULL) {
        return -1;
    }
    sbuf_clear(dst);
    pos = dg_mtell(fm);
    if (pos >= limit_end || limit_end > dg_msize(fm)) {
        return -1;
    }
    avail = limit_end - pos;
    base = dg_mptr(fm);
    if (base == NULL) {
        return -1;
    }

    i = 0;
    while (i < avail && base[i] != '\0') {
        ++i;
    }
    if (i > 0 && sbuf_append_mem(dst, base, i) != 0) {
        return -1;
    }
    /* Advance past terminating NUL if found within limit_end */
    if (i < avail && base[i] == '\0') {
        ++i;
    }
    if (dg_mskip(fm, i) != 0) {
        return -1;
    }
    return 0;
}

/* =========================================================================
 * Geographic Radius Filter & Warning Logger
 * ========================================================================= */

int bgl_in_radius(const bgl_scanner *sc, double lat, double lon)
{
    double dist;

    if (sc == NULL || !sc->cfg.partial_decode) {
        return 1;
    }
    dist = e6b_gcdist(sc->cfg.center_lat, sc->cfg.center_lon, lat, lon, NULL);
    if (dist < 0.0) {
        return 0;
    }
    return (dist <= sc->cfg.radius_m) ? 1 : 0;
}

int bgl_box_in_radius(const bgl_scanner *sc,
                      double lat_min, double lat_max,
                      double lon_min, double lon_max)
{
    double clat;
    double clon;

    if (sc == NULL || !sc->cfg.partial_decode) {
        return 1;
    }
    /* Inside box? */
    if (sc->cfg.center_lat >= lat_min && sc->cfg.center_lat <= lat_max &&
        sc->cfg.center_lon >= lon_min && sc->cfg.center_lon <= lon_max) {
        return 1;
    }
    /* Clamp center point to box to measure shortest distance to box */
    clat = sc->cfg.center_lat;
    if (clat < lat_min) {
        clat = lat_min;
    } else if (clat > lat_max) {
        clat = lat_max;
    }
    clon = sc->cfg.center_lon;
    if (clon < lon_min) {
        clon = lon_min;
    } else if (clon > lon_max) {
        clon = lon_max;
    }
    return bgl_in_radius(sc, clat, clon);
}

void bgl_warn(bgl_scanner *sc, const char *fmt, ...)
{
    char    msg[256];
    va_list ap;

    if (sc == NULL) {
        return;
    }
    ++sc->stats.warnings;
    if (sc->cfg.logger == NULL || !dg_log_get_warning(sc->cfg.logger)) {
        return;
    }
    va_start(ap, fmt);
    vsprintf(msg, fmt, ap);
    va_end(ap);
    dg_log_warning(sc->cfg.logger, "%s", msg);
}

void bgl_note_sim(bgl_scanner *sc, bgl_sim_version ver)
{
    if (sc != NULL && (int)ver > (int)sc->stats.detected_sim) {
        sc->stats.detected_sim = ver;
    }
}

/* =========================================================================
 * Per-Scan Index Reset & Cross-Reference Insertion
 * ========================================================================= */

static int add_offset_to_map(htab *map, const char *key_str, size_t offset)
{
    dlist           *lst;
    bgl_offset_node *node;
    char            *key_dup;

    if (map == NULL || key_str == NULL || *key_str == '\0') {
        return 0;
    }

    lst = (dlist *)htab_search(map, key_str);
    if (lst == NULL) {
        lst = dlist_init();
        key_dup = dg_strdup(key_str);
        if (lst == NULL || key_dup == NULL) {
            dlist_kill(lst, dlist_freenode_cb, NULL);
            dg_strfree(key_dup);
            return BGL_ERR_NOMEM;
        }
        if (htab_insert(map, key_dup, lst, NULL) < 0) {
            dlist_kill(lst, dlist_freenode_cb, NULL);
            dg_strfree(key_dup);
            return BGL_ERR_NOMEM;
        }
    }

    node = (bgl_offset_node *)dlist_newnode(sizeof(*node));
    if (node == NULL) {
        return BGL_ERR_NOMEM;
    }
    node->offset = offset;
    dlist_push_back(lst, node);
    return BGL_OK;
}

int bgl_add_ils_offset(bgl_scanner *sc, const char *ident, size_t offset)
{
    return add_offset_to_map(sc->ils_map, ident, offset);
}

int bgl_add_twpt_offset(bgl_scanner *sc, const char *apt_icao, size_t offset)
{
    return add_offset_to_map(sc->twpt_map, apt_icao, offset);
}

int bgl_add_taxisign_ref(bgl_scanner *sc, size_t offset, double lat, double lon)
{
    bgl_taxisign_ref *ref;

    if (sc == NULL || sc->taxisigns == NULL) {
        return BGL_ERR_INVALID;
    }
    ref = (bgl_taxisign_ref *)dlist_newnode(sizeof(*ref));
    if (ref == NULL) {
        return BGL_ERR_NOMEM;
    }
    ref->offset   = offset;
    ref->lat      = lat;
    ref->lon      = lon;
    ref->consumed = 0;
    dlist_push_back(sc->taxisigns, ref);
    return BGL_OK;
}

static void scanner_reset_state(bgl_scanner *sc)
{
    memset(&sc->stats, 0, sizeof(sc->stats));

    parray_clear(sc->regions,   free_sbuf_item, NULL);
    parray_clear(sc->countries, free_sbuf_item, NULL);
    parray_clear(sc->states,    free_sbuf_item, NULL);
    parray_clear(sc->cities,    free_sbuf_item, NULL);
    parray_clear(sc->airports,  free_sbuf_item, NULL);

    htab_clear(sc->icao_map, free_raw_ptr, free_raw_ptr, NULL);
    htab_clear(sc->ils_map,  free_cstr_key, free_offset_dlist, NULL);
    htab_clear(sc->twpt_map, free_cstr_key, free_offset_dlist, NULL);
    dlist_clear(sc->taxisigns, dlist_freenode_cb, NULL);

    sbuf_clear(sc->tmp_name);
    sbuf_clear(sc->tmp_name2);
    sbuf_clear(sc->tmp_extra);
}

/* =========================================================================
 * Scanner Lifecycle API
 * ========================================================================= */

bgl_scanner BGL_API *bgl_scanner_init(const bgl_scan_config *cfg,
                                      const bgl_sax_callbacks *cb,
                                      void *user_ctx)
{
    bgl_scanner *sc;

    sc = (bgl_scanner *)calloc(1, sizeof(*sc));
    if (sc == NULL) {
        return NULL;
    }

    if (cfg != NULL) {
        sc->cfg = *cfg;
    }
    if (cb != NULL) {
        sc->cb = *cb;
    }
    sc->user_ctx = user_ctx;

    sc->regions   = parray_init(NULL, PARRAY_DUP_ACCEPT);
    sc->countries = parray_init(NULL, PARRAY_DUP_ACCEPT);
    sc->states    = parray_init(NULL, PARRAY_DUP_ACCEPT);
    sc->cities    = parray_init(NULL, PARRAY_DUP_ACCEPT);
    sc->airports  = parray_init(NULL, PARRAY_DUP_ACCEPT);
    sc->icao_map  = htab_init(256, u32_hash_fn, u32_cmp_fn);
    sc->ils_map   = htab_init(128, NULL, NULL);
    sc->twpt_map  = htab_init(128, NULL, NULL);
    sc->taxisigns = dlist_init();
    sc->tmp_name  = sbuf_init(128);
    sc->tmp_name2 = sbuf_init(128);
    sc->tmp_extra = sbuf_init(256);

    if (sc->regions == NULL || sc->countries == NULL || sc->states == NULL ||
        sc->cities == NULL || sc->airports == NULL || sc->icao_map == NULL ||
        sc->ils_map == NULL || sc->twpt_map == NULL || sc->taxisigns == NULL ||
        sc->tmp_name == NULL || sc->tmp_name2 == NULL || sc->tmp_extra == NULL) {
        bgl_scanner_kill(sc);
        return NULL;
    }

    return sc;
}

void BGL_API bgl_scanner_kill(bgl_scanner *sc)
{
    if (sc == NULL) {
        return;
    }
    parray_kill(sc->regions,   free_sbuf_item, NULL);
    parray_kill(sc->countries, free_sbuf_item, NULL);
    parray_kill(sc->states,    free_sbuf_item, NULL);
    parray_kill(sc->cities,    free_sbuf_item, NULL);
    parray_kill(sc->airports,  free_sbuf_item, NULL);
    htab_kill(sc->icao_map, free_raw_ptr, free_raw_ptr, NULL);
    htab_kill(sc->ils_map,  free_cstr_key, free_offset_dlist, NULL);
    htab_kill(sc->twpt_map, free_cstr_key, free_offset_dlist, NULL);
    dlist_kill(sc->taxisigns, dlist_freenode_cb, NULL);
    sbuf_kill(sc->tmp_name);
    sbuf_kill(sc->tmp_name2);
    sbuf_kill(sc->tmp_extra);
    free(sc);
}

void BGL_API bgl_scanner_set_callbacks(bgl_scanner *sc,
                                       const bgl_sax_callbacks *cb,
                                       void *user_ctx)
{
    if (sc == NULL) {
        return;
    }
    if (cb != NULL) {
        sc->cb = *cb;
    } else {
        memset(&sc->cb, 0, sizeof(sc->cb));
    }
    sc->user_ctx = user_ctx;
}

void BGL_API bgl_scanner_set_config(bgl_scanner *sc,
                                    const bgl_scan_config *cfg)
{
    if (sc == NULL) {
        return;
    }
    if (cfg != NULL) {
        sc->cfg = *cfg;
    } else {
        memset(&sc->cfg, 0, sizeof(sc->cfg));
    }
}

/* =========================================================================
 * BGL Header Validation & Section Dispatch Engine
 * ========================================================================= */

/* Sort sections descending by section type ID so NameList(0x27), Scenery(0x25),
 * Waypoint(0x22), and VOR/ILS(0x13) are always processed BEFORE Airport(0x03). */
static int cmp_section_desc(const void *a, const void *b, void *user_ctx)
{
    const bgl_section_info *sa = (const bgl_section_info *)a;
    const bgl_section_info *sb = (const bgl_section_info *)b;
    (void)user_ctx;
    if (sa->type > sb->type) {
        return -1;
    }
    return (sa->type < sb->type) ? 1 : 0;
}

static int parse_bgl_header(dg_filemap *fm, bgl_header *hdr)
{
    size_t i;
    dg_u16 resvd;

    if (dg_msize(fm) < BGL_HEADER_SIZE) {
        return BGL_ERR_FORMAT;
    }
    dg_mrewind(fm);
    if (dg_mget2(fm, &hdr->stamp) != 0 ||
        dg_mget4(fm, &hdr->header_size) != 0 ||
        dg_mget2(fm, &resvd) != 0 ||
        dg_mget4(fm, &hdr->compile_time.low) != 0 ||
        dg_mget4(fm, &hdr->compile_time.high) != 0 ||
        dg_mget4(fm, &hdr->magic) != 0 ||
        dg_mget4(fm, &hdr->section_count) != 0) {
        return BGL_ERR_TRUNCATED;
    }
    (void)resvd;

    for (i = 0; i < 8; ++i) {
        if (dg_mget4(fm, &hdr->qmid[i]) != 0) {
            return BGL_ERR_TRUNCATED;
        }
    }

    if (hdr->stamp != BGL_HEADER_STAMP || hdr->magic != BGL_HEADER_MAGIC) {
        return BGL_ERR_FORMAT;
    }
    return BGL_OK;
}

static int is_decoded_subsection_type(dg_u32 sec_type)
{
    switch (sec_type) {
        case BGL_SEC_AIRPORT:
        case BGL_SEC_VOR:
        case BGL_SEC_NDB:
        case BGL_SEC_MARKER:
        case BGL_SEC_WAYPOINT:
        case BGL_SEC_SCENERY_OBJ:
        case BGL_SEC_MODEL_DATA:
        case BGL_SEC_NAMELIST:
        case BGL_SEC_NAMELIST_FS24:
        case BGL_SEC_EXCLUSION:
        case BGL_SEC_TIMEZONE:
            return 1;
        default:
            return 0;
    }
}

static int dispatch_subsections(bgl_scanner *sc, dg_filemap *fm,
                                const bgl_section_info *sec)
{
    dg_u32 i;
    size_t pos = (size_t)sec->group_offset;
    size_t fsize = dg_msize(fm);

    if (sec->type == BGL_SEC_AIRPORT_SUMMARY_P3D) {
        bgl_note_sim(sc, BGL_SIM_P3DV5);
        return BGL_OK;
    }
    if (sec->type == BGL_SEC_MODEL_META_MSFS) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
        return BGL_OK;
    }
    /* Skip index sections (0x28..0x2C) and terrain/CVX/resample sections
     * (0x65..0x9F, which use 20-byte QMID2 subsection descriptors) cleanly. */
    if (!is_decoded_subsection_type(sec->type) ||
        (sec->flags & 0xFFFF0000UL) != 0UL) {
        return BGL_OK;
    }

    if (pos >= fsize) {
        bgl_warn(sc, "Section 0x%04lX group table offset 0x%lX exceeds file size %lu",
                 (unsigned long)sec->type, (unsigned long)pos, (unsigned long)fsize);
        return BGL_OK;
    }

    for (i = 0; i < sec->group_count; ++i) {
        bgl_subsection_info sub;
        int                 rc = BGL_OK;

        if (pos + BGL_SUBSECTION_HDR_SIZE > fsize) {
            bgl_warn(sc, "Truncated subsection header in section 0x%04lX at 0x%lX",
                     (unsigned long)sec->type, (unsigned long)pos);
            break;
        }
        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0) {
            break;
        }

        sub.section_type = sec->type;
        if (dg_mget4(fm, &sub.qmid_id) != 0 ||
            dg_mget4(fm, &sub.record_count) != 0 ||
            dg_mget4(fm, &sub.data_offset) != 0 ||
            dg_mget4(fm, &sub.data_size) != 0) {
            break;
        }
        pos += BGL_SUBSECTION_HDR_SIZE;

        if (sc->cb.on_subsection != NULL) {
            if (sc->cb.on_subsection(&sub, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        if (sub.data_size == 0 || sub.record_count == 0) {
            continue;
        }
        if ((size_t)sub.data_offset >= fsize ||
            (size_t)sub.data_offset + (size_t)sub.data_size > fsize) {
            bgl_warn(sc, "Subsection 0x%04lX data [0x%lX + %lu] out of bounds (file %lu)",
                     (unsigned long)sec->type, (unsigned long)sub.data_offset,
                     (unsigned long)sub.data_size, (unsigned long)fsize);
            continue;
        }

        switch (sec->type) {
            case BGL_SEC_AIRPORT:
                rc = bgl_decode_airport_chunk(sc, fm,
                                              (size_t)sub.data_offset,
                                              (size_t)sub.data_size);
                break;
            case BGL_SEC_VOR:
                rc = bgl_decode_vor_chunk(sc, fm,
                                          (size_t)sub.data_offset,
                                          (size_t)sub.data_size);
                break;
            case BGL_SEC_NDB:
                rc = bgl_decode_ndb_chunk(sc, fm,
                                          (size_t)sub.record_count,
                                          (size_t)sub.data_offset,
                                          (size_t)sub.data_size, 0);
                break;
            case BGL_SEC_MARKER:
                rc = bgl_decode_marker_chunk(sc, fm,
                                             (size_t)sub.record_count,
                                             (size_t)sub.data_offset,
                                             (size_t)sub.data_size);
                break;
            case BGL_SEC_WAYPOINT:
                rc = bgl_decode_waypoint_chunk(sc, fm,
                                               (size_t)sub.data_offset,
                                               (size_t)sub.data_size);
                break;
            case BGL_SEC_SCENERY_OBJ:
                rc = bgl_decode_scenery_chunk(sc, fm,
                                              (size_t)sub.data_offset,
                                              (size_t)sub.data_size, 1);
                break;
            case BGL_SEC_MODEL_DATA:
                rc = bgl_decode_model_chunk(sc, fm,
                                            (size_t)sub.record_count,
                                            (size_t)sub.data_offset,
                                            (size_t)sub.data_size);
                break;
            case BGL_SEC_NAMELIST:
                rc = bgl_decode_namelist_chunk(sc, fm,
                                               (size_t)sub.data_offset,
                                               (size_t)sub.data_size, 0);
                break;
            case BGL_SEC_NAMELIST_FS24:
                rc = bgl_decode_namelist_chunk(sc, fm,
                                               (size_t)sub.data_offset,
                                               (size_t)sub.data_size, 1);
                break;
            case BGL_SEC_EXCLUSION:
                rc = bgl_decode_exclusion_chunk(sc, fm,
                                                (size_t)sub.record_count,
                                                (size_t)sub.data_offset,
                                                (size_t)sub.data_size);
                break;
            case BGL_SEC_TIMEZONE:
                rc = bgl_decode_timezone_chunk(sc, fm,
                                               (size_t)sub.record_count,
                                               (size_t)sub.data_offset,
                                               (size_t)sub.data_size);
                break;
            default:
                /* Index sections (0x28, 0x29, 0x2A, 0x2C) need no direct emission */
                break;
        }

        if (rc != BGL_OK) {
            return rc;
        }
    }

    return BGL_OK;
}

static int scan_filemap(bgl_scanner *sc, dg_filemap *fm,
                        bgl_scan_stats *out_stats)
{
    bgl_header hdr;
    parray    *sections;
    size_t     i;
    size_t     sec_pos;
    size_t     fsize;
    int        rc;

    if (sc == NULL || fm == NULL) {
        return BGL_ERR_INVALID;
    }

    dg_mset_endian(fm, DG_FM_ENDIAN_LE);
    scanner_reset_state(sc);

    rc = parse_bgl_header(fm, &hdr);
    if (rc != BGL_OK) {
        if (sc->cfg.logger != NULL) {
            dg_log_error(sc->cfg.logger, 0,
                         "Input is not a valid FS2004/FSX/P3D/MSFS facility data BGL file");
        }
        return rc;
    }

    if (sc->cfg.logger != NULL) {
        dg_log_verbose(sc->cfg.logger,
                       "Valid BGL header: %lu section(s), file size %lu bytes",
                       (unsigned long)hdr.section_count,
                       (unsigned long)dg_msize(fm));
    }

    if (sc->cb.on_header != NULL) {
        if (sc->cb.on_header(&hdr, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    sections = parray_init(cmp_section_desc, PARRAY_DUP_ACCEPT);
    if (sections == NULL) {
        return BGL_ERR_NOMEM;
    }

    fsize = dg_msize(fm);
    sec_pos = BGL_HEADER_SIZE;
    for (i = 0; i < (size_t)hdr.section_count; ++i) {
        bgl_section_info *sec;

        if (sec_pos + BGL_SECTION_HDR_SIZE > fsize) {
            bgl_warn(sc, "Truncated section table at index %lu", (unsigned long)i);
            break;
        }
        if (dg_mseek(fm, (dg_s64)sec_pos, SEEK_SET) != 0) {
            break;
        }

        sec = (bgl_section_info *)malloc(sizeof(*sec));
        if (sec == NULL) {
            parray_kill(sections, free_raw_ptr, NULL);
            return BGL_ERR_NOMEM;
        }

        if (dg_mget4(fm, &sec->type) != 0 ||
            dg_mget4(fm, &sec->flags) != 0 ||
            dg_mget4(fm, &sec->group_count) != 0 ||
            dg_mget4(fm, &sec->group_offset) != 0 ||
            dg_mget4(fm, &sec->table_size) != 0) {
            free(sec);
            break;
        }
        sec_pos += BGL_SECTION_HDR_SIZE;

        if (parray_add(sections, sec, NULL) != PARRAY_OK) {
            free(sec);
            parray_kill(sections, free_raw_ptr, NULL);
            return BGL_ERR_NOMEM;
        }
    }

    /* Sort descending by section type ID using libdglib parray QuickSort */
    parray_sort(sections);
    sc->stats.sections_total = parray_count(sections);

    rc = BGL_OK;
    for (i = 0; i < parray_count(sections); ++i) {
        const bgl_section_info *sec = (const bgl_section_info *)parray_get(sections, i);
        int                     bit = bgl_section_bit_from_type(sec->type);

        /* Section exclusion check via libdglib bitset */
        if (bit >= 0 && sc->cfg.exclude_sections != NULL &&
            bitset_test(sc->cfg.exclude_sections, (size_t)bit)) {
            ++sc->stats.sections_skipped;
            if (sc->cfg.logger != NULL) {
                dg_log_verbose(sc->cfg.logger,
                               "Excluding section 0x%04lX (%s) per bitset filter",
                               (unsigned long)sec->type,
                               bgl_str_section_name((bgl_section_bit)bit));
            }
            continue;
        }

        if (sc->cfg.logger != NULL) {
            dg_log_debug(sc->cfg.logger,
                         "Scanning section 0x%04lX (%s): groups=%lu offset=0x%08lX size=0x%lX",
                         (unsigned long)sec->type,
                         (bit >= 0) ? bgl_str_section_name((bgl_section_bit)bit) : "aux",
                         (unsigned long)sec->group_count,
                         (unsigned long)sec->group_offset,
                         (unsigned long)sec->table_size);
        }

        if (sc->cb.on_section_start != NULL) {
            if (sc->cb.on_section_start(sec, sc->user_ctx) != 0) {
                rc = BGL_ERR_ABORTED;
                break;
            }
        }

        if (sec->type == BGL_SEC_GEOPOL || sec->type == BGL_SEC_BOUNDARY) {
            rc = bgl_decode_geopol_or_boundary(sc, fm, sec->type,
                                               sec->group_count,
                                               (size_t)sec->group_offset,
                                               (size_t)sec->table_size);
        } else {
            rc = dispatch_subsections(sc, fm, sec);
        }

        if (rc != BGL_OK) {
            break;
        }

        if (sc->cb.on_section_end != NULL) {
            if (sc->cb.on_section_end(sec, sc->user_ctx) != 0) {
                rc = BGL_ERR_ABORTED;
                break;
            }
        }
    }

    parray_kill(sections, free_raw_ptr, NULL);

    if (out_stats != NULL) {
        *out_stats = sc->stats;
    }
    return rc;
}

int BGL_API bgl_scanner_scan_file(bgl_scanner *sc, const char *path,
                                  bgl_scan_stats *out_stats)
{
    dg_filemap *fm;
    int         rc;

    if (sc == NULL || path == NULL || *path == '\0') {
        return BGL_ERR_INVALID;
    }
    fm = dg_mopen(path);
    if (fm == NULL) {
        if (sc->cfg.logger != NULL) {
            dg_log_error(sc->cfg.logger, (unsigned long)errno,
                         "Cannot open BGL file: %s", path);
        }
        return BGL_ERR_IO;
    }
    rc = scan_filemap(sc, fm, out_stats);
    dg_mclose(fm);
    return rc;
}

int BGL_API bgl_scanner_scan_file_w(bgl_scanner *sc, const wchar_t *wpath,
                                    bgl_scan_stats *out_stats)
{
    dg_filemap *fm;
    int         rc;

    if (sc == NULL || wpath == NULL || *wpath == L'\0') {
        return BGL_ERR_INVALID;
    }
    fm = dg_mopen_w(wpath);
    if (fm == NULL) {
        if (sc->cfg.logger != NULL) {
            sbuf_w *ws = sbuf_from_cstr_w(wpath);
            sbuf   *u8 = (ws != NULL) ? sbuf_to_utf8_w(ws) : NULL;
            dg_log_error(sc->cfg.logger, (unsigned long)errno,
                         "Cannot open BGL file: %s",
                         (u8 != NULL) ? sbuf_cstr(u8) : "<wide-path>");
            sbuf_kill(u8);
            sbuf_kill_w(ws);
        }
        return BGL_ERR_IO;
    }
    rc = scan_filemap(sc, fm, out_stats);
    dg_mclose(fm);
    return rc;
}

int BGL_API bgl_scanner_scan_mem(bgl_scanner *sc, const void *buf, size_t len,
                                 bgl_scan_stats *out_stats)
{
    dg_filemap *fm;
    int         rc;

    if (sc == NULL || (buf == NULL && len > 0)) {
        return BGL_ERR_INVALID;
    }
    fm = dg_mopen_mem(buf, len);
    if (fm == NULL) {
        return BGL_ERR_NOMEM;
    }
    rc = scan_filemap(sc, fm, out_stats);
    dg_mclose(fm);
    return rc;
}

const char BGL_API *bgl_strerror(int code)
{
    switch (code) {
        case BGL_OK:            return "Success";
        case BGL_ERR_INVALID:   return "Invalid argument";
        case BGL_ERR_IO:        return "File I/O error";
        case BGL_ERR_FORMAT:    return "Invalid FS2004/FSX/P3D/MSFS BGL file format";
        case BGL_ERR_NOMEM:     return "Out of memory";
        case BGL_ERR_TRUNCATED: return "Truncated or malformed BGL record";
        case BGL_ERR_ABORTED:   return "Scan aborted by callback";
        default:                return "Unknown error";
    }
}

/* =========================================================================
 * Shared Library Entry Point (initializes statically-linked libdglib)
 * ========================================================================= */
#if defined(BGLSCAN_BUILDING_DLL)
#  if defined(_WIN32) || defined(_WIN64)
#    ifndef WIN32_LEAN_AND_MEAN
#      define WIN32_LEAN_AND_MEAN
#    endif
#    include <windows.h>

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    (void)hinstDLL;
    switch (fdwReason) {
        case DLL_PROCESS_ATTACH:
            dg_alloc_init();
            break;
        case DLL_PROCESS_DETACH:
            if (lpvReserved == NULL) {
                dglib_shutdown();
            }
            break;
        default:
            break;
    }
    return TRUE;
}
#  elif defined(__GNUC__)
static void bglscan_so_alloc_init(void) __attribute__((constructor));
static void bglscan_so_alloc_init(void)
{
    dg_alloc_init();
}
#  endif
#endif /* BGLSCAN_BUILDING_DLL */
