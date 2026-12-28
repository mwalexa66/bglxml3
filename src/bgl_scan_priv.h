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
 * @file bgl_scan_priv.h
 * @brief Internal scanner state, bounds-checked dg_filemap readers, and
 *        cross-module decoder prototypes (private to libbglscan).
 */

#ifndef BGL_SCAN_PRIV_H
#define BGL_SCAN_PRIV_H

#include "bgl_scan.h"
#include "bgl_tables.h"

/* NameList ICAO lookup record stored in sc->icao_map (htab) */
typedef struct bgl_icao_entry {
    dg_u32 icao_id;
    dg_u16 region_idx;
    dg_u16 country_idx;
    dg_u16 state_idx;
    dg_u16 city_idx;
    dg_u16 airport_idx;
} bgl_icao_entry;

/* Deferred TaxiwaySign reference stored in sc->taxisigns (dlist) */
typedef struct bgl_taxisign_ref {
    size_t offset;
    double lat;
    double lon;
    int    consumed;
} bgl_taxisign_ref;

/* Offset node stored inside dlist buckets of ils_map and twpt_map */
typedef struct bgl_offset_node {
    size_t offset;
} bgl_offset_node;

/* Internal scanner state */
struct bgl_scanner {
    bgl_scan_config   cfg;
    bgl_sax_callbacks cb;
    void             *user_ctx;
    bgl_scan_stats    stats;

    /* Per-scan NameList tables (parray of sbuf*, plus htab of bgl_icao_entry*) */
    parray *regions;
    parray *countries;
    parray *states;
    parray *cities;
    parray *airports;
    htab   *icao_map;

    /* Per-scan deferred cross-references (htab -> dlist*, and dlist) */
    htab   *ils_map;     /* key: uppercase ILS ident char*, val: dlist* of bgl_offset_node */
    htab   *twpt_map;    /* key: owning airport ICAO char*, val: dlist* of bgl_offset_node */
    dlist  *taxisigns;   /* dlist of bgl_taxisign_ref */

    /* Reusable slab-pooled sbuf scratch buffers (zero per-record heap churn) */
    sbuf   *tmp_name;
    sbuf   *tmp_name2;
    sbuf   *tmp_extra;
};

/* =========================================================================
 * Portable C89 Signed Readers & sbuf String Helpers on dg_filemap
 * ========================================================================= */
int bgl_mget_s8(dg_filemap *fm, int *out);
int bgl_mget_s16(dg_filemap *fm, int *out);
int bgl_mget_s32(dg_filemap *fm, long *out);

int bgl_read_fixed_sbuf(dg_filemap *fm, size_t len, sbuf *dst);
int bgl_read_bounded_cstr(dg_filemap *fm, size_t limit_end, sbuf *dst);

/* Radius filter & warning helper */
int  bgl_in_radius(const bgl_scanner *sc, double lat, double lon);
int  bgl_box_in_radius(const bgl_scanner *sc,
                       double lat_min, double lat_max,
                       double lon_min, double lon_max);
void bgl_warn(bgl_scanner *sc, const char *fmt, ...);
void bgl_note_sim(bgl_scanner *sc, bgl_sim_version ver);

/* Deferred index helpers */
int bgl_add_ils_offset(bgl_scanner *sc, const char *ident, size_t offset);
int bgl_add_twpt_offset(bgl_scanner *sc, const char *apt_icao, size_t offset);
int bgl_add_taxisign_ref(bgl_scanner *sc, size_t offset, double lat, double lon);

/* =========================================================================
 * Section & Sub-Record Decoders (split by domain)
 * ========================================================================= */

/* bgl_scan_nav.c */
int bgl_decode_vor_chunk(bgl_scanner *sc, dg_filemap *fm,
                         size_t offset, size_t length);
int bgl_decode_ndb_chunk(bgl_scanner *sc, dg_filemap *fm,
                         size_t count, size_t offset, size_t length,
                         int is_terminal);
int bgl_decode_marker_chunk(bgl_scanner *sc, dg_filemap *fm,
                            size_t count, size_t offset, size_t length);
int bgl_decode_waypoint_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t offset, size_t length);
int bgl_decode_single_waypoint(bgl_scanner *sc, dg_filemap *fm,
                               size_t offset, int is_terminal);
int bgl_decode_geopol_or_boundary(bgl_scanner *sc, dg_filemap *fm,
                                  dg_u32 sec_type, dg_u32 group_count,
                                  size_t group_offset, size_t table_size);
int bgl_decode_exclusion_chunk(bgl_scanner *sc, dg_filemap *fm,
                               size_t count, size_t offset, size_t length);
int bgl_decode_timezone_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t count, size_t offset, size_t length);
int bgl_decode_namelist_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t offset, size_t length, int is_fs24);

/* bgl_scan_obj.c */
int bgl_decode_scenery_chunk(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t length,
                             int allow_defer_taxisign);
int bgl_decode_taxisign_rec(bgl_scanner *sc, dg_filemap *fm, size_t offset);
int bgl_decode_model_chunk(bgl_scanner *sc, dg_filemap *fm,
                           size_t count, size_t offset, size_t length);

/* bgl_scan_apt.c */
int bgl_decode_airport_chunk(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t length);

#endif /* BGL_SCAN_PRIV_H */
