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
 * @file bgl_scan_nav.c
 * @brief BGL SAX decoders for VOR/ILS, NDB, Marker, Waypoint/Routes, Boundary,
 *        Geopol, ExclusionRectangle, TimeZone (FS9 & FSX), and NameList.
 */

#include "bgl_scan_priv.h"

/* =========================================================================
 * Hash Helpers for Geopol/Boundary Offset Deduplication (replaces HashTab)
 * ========================================================================= */

static size_t offset_hash_fn(const void *key, void *user_ctx)
{
    const size_t *v = (const size_t *)key;
    (void)user_ctx;
    return (size_t)dg_fnv1a_64(v, sizeof(*v));
}

static int offset_cmp_fn(const void *a, const void *b, void *user_ctx)
{
    const size_t *va = (const size_t *)a;
    const size_t *vb = (const size_t *)b;
    (void)user_ctx;
    if (*va < *vb) {
        return -1;
    }
    return (*va > *vb) ? 1 : 0;
}

static void offset_free_key(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    free(ptr);
}

/* =========================================================================
 * VOR / ILS Section (0x0013)
 * ========================================================================= */

int bgl_decode_vor_chunk(bgl_scanner *sc, dg_filemap *fm,
                         size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;

    while (pos + 6 <= end) {
        dg_u16  rec_id;
        dg_u32  rec_len;
        dg_u8   vor_type;
        dg_u8   flags;
        long    lon_raw;
        long    lat_raw;
        long    alt_raw;
        long    freq_raw;
        float   range_f;
        float   magvar_f;
        dg_u32  id_raw;
        dg_u32  reg_raw;
        size_t  rec_end;
        double  lat;
        double  lon;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0) {
            break;
        }
        if (dg_mget2(fm, &rec_id) != 0 ||
            dg_mget4(fm, &rec_len) != 0) {
            break;
        }
        /* MSFS DeleteNavigation (0x00DB) records appear inline in VOR chunks */
        if (rec_id == BGL_REC_DELETE_NAV_MSFS && rec_len >= 6U &&
            pos + (size_t)rec_len <= end) {
            bgl_note_sim(sc, BGL_SIM_MSFS2020);
            pos += (size_t)rec_len;
            continue;
        }
        if (rec_id != BGL_REC_VOR_ILS || rec_len < 40U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed VOR/ILS record at 0x%lX (id=0x%04X len=%lu)",
                     (unsigned long)pos, (unsigned int)rec_id, (unsigned long)rec_len);
            break;
        }
        rec_end = pos + (size_t)rec_len;

        if (dg_mget1(fm, &vor_type) != 0 ||
            dg_mget1(fm, &flags) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            bgl_mget_s32(fm, &freq_raw) != 0 ||
            dg_mgetfloat(fm, &range_f) != 0 ||
            dg_mgetfloat(fm, &magvar_f) != 0 ||
            dg_mget4(fm, &id_raw) != 0 ||
            dg_mget4(fm, &reg_raw) != 0) {
            break;
        }

        lat = bgl_fslat_to_deg(lat_raw);
        lon = bgl_fslon_to_deg(lon_raw);

        if (!bgl_in_radius(sc, lat, lon)) {
            ++sc->stats.records_filtered;
            pos = rec_end;
            continue;
        }

        if (vor_type == BGL_VOR_TYPE_ILS) {
            char ils_ident[8];
            int  rc;

            bgl_decode_icao(id_raw, ils_ident, sizeof(ils_ident));
            rc = bgl_add_ils_offset(sc, ils_ident, pos);
            if (rc != BGL_OK) {
                return rc;
            }
            pos = rec_end;
            continue;
        }

        /* Standalone VOR / VOR-DME / DME-only */
        {
            bgl_vor vor;
            size_t  sub_pos = pos + 40;

            memset(&vor, 0, sizeof(vor));
            vor.file_offset = pos;
            vor.vor_type    = vor_type;
            vor.flags       = flags;
            vor.lat         = lat;
            vor.lon         = lon;
            vor.alt_m       = (double)alt_raw / 1000.0;
            vor.freq_mhz    = (double)freq_raw / 1000000.0;
            vor.range_m     = (double)range_f;
            vor.magvar      = bgl_magvar_deg((double)magvar_f);
            bgl_decode_icao(id_raw, vor.ident, sizeof(vor.ident));
            bgl_decode_region(reg_raw, vor.region, sizeof(vor.region));
            sbuf_clear(sc->tmp_name);

            while (sub_pos + 6 <= rec_end) {
                dg_u16 sub_id;
                dg_u32 sub_len;

                if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) != 0 ||
                    dg_mget2(fm, &sub_id) != 0 ||
                    dg_mget4(fm, &sub_len) != 0) {
                    break;
                }
                if (sub_len < 6U || sub_pos + (size_t)sub_len > rec_end) {
                    break;
                }

                if (sub_id == BGL_REC_NAME) {
                    bgl_read_fixed_sbuf(fm, (size_t)sub_len - 6U, sc->tmp_name);
                } else if (sub_id == BGL_REC_DME && sub_len >= 24U) {
                    dg_u16 filler;
                    long   dlon;
                    long   dlat;
                    long   dalt;
                    float  drng;
                    if (dg_mget2(fm, &filler) == 0 &&
                        bgl_mget_s32(fm, &dlon) == 0 &&
                        bgl_mget_s32(fm, &dlat) == 0 &&
                        bgl_mget_s32(fm, &dalt) == 0 &&
                        dg_mgetfloat(fm, &drng) == 0) {
                        (void)filler;
                        vor.has_dme     = 1;
                        vor.dme.lon     = bgl_fslon_to_deg(dlon);
                        vor.dme.lat     = bgl_fslat_to_deg(dlat);
                        vor.dme.alt_m   = (double)dalt / 1000.0;
                        vor.dme.range_m = (double)drng;
                    }
                }
                sub_pos += (size_t)sub_len;
            }

            vor.name     = sc->tmp_name;
            vor.dme_only = (vor.has_dme && ((flags & BGL_VOR_FLAG_HAS_VOR) == 0U)) ? 1 : 0;
            ++sc->stats.vors;

            if (sc->cb.on_vor != NULL) {
                if (sc->cb.on_vor(&vor, sc->user_ctx) != 0) {
                    return BGL_ERR_ABORTED;
                }
            }
        }

        pos = rec_end;
    }

    return BGL_OK;
}

/* =========================================================================
 * NDB Section (0x0017)
 * ========================================================================= */

int bgl_decode_ndb_chunk(bgl_scanner *sc, dg_filemap *fm,
                         size_t count, size_t offset, size_t length,
                         int is_terminal)
{
    size_t pos = offset;
    size_t end = offset + length;
    size_t i;

    for (i = 0; i < count && pos + 40 <= end; ++i) {
        dg_u16  rec_id;
        dg_u32  rec_len;
        dg_u16  ndb_type;
        long    freq_raw;
        long    lon_raw;
        long    lat_raw;
        long    alt_raw;
        float   range_f;
        float   magvar_f;
        dg_u32  id_raw;
        dg_u32  reg_raw;
        size_t  rec_end;
        bgl_ndb ndb;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &rec_id) != 0 ||
            dg_mget4(fm, &rec_len) != 0) {
            break;
        }
        if (rec_id != BGL_REC_NDB || rec_len < 40U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed NDB record at 0x%lX (id=0x%04X len=%lu)",
                     (unsigned long)pos, (unsigned int)rec_id, (unsigned long)rec_len);
            break;
        }
        rec_end = pos + (size_t)rec_len;

        if (dg_mget2(fm, &ndb_type) != 0 ||
            bgl_mget_s32(fm, &freq_raw) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            dg_mgetfloat(fm, &range_f) != 0 ||
            dg_mgetfloat(fm, &magvar_f) != 0 ||
            dg_mget4(fm, &id_raw) != 0 ||
            dg_mget4(fm, &reg_raw) != 0) {
            break;
        }

        memset(&ndb, 0, sizeof(ndb));
        ndb.file_offset = pos;
        ndb.ndb_type    = ndb_type;
        ndb.is_terminal = is_terminal;
        ndb.lat         = bgl_fslat_to_deg(lat_raw);
        ndb.lon         = bgl_fslon_to_deg(lon_raw);

        if (!is_terminal && !bgl_in_radius(sc, ndb.lat, ndb.lon)) {
            ++sc->stats.records_filtered;
            pos = rec_end;
            continue;
        }

        ndb.alt_m    = (double)alt_raw / 1000.0;
        ndb.freq_khz = (double)freq_raw / 1000.0;
        ndb.range_m  = (double)range_f;
        ndb.magvar   = bgl_magvar_deg((double)magvar_f);
        bgl_decode_icao(id_raw, ndb.ident, sizeof(ndb.ident));
        bgl_decode_region(reg_raw, ndb.region, sizeof(ndb.region));

        sbuf_clear(sc->tmp_name);
        if (pos + 46 <= rec_end) {
            dg_u16 name_id;
            dg_u32 name_len;
            if (dg_mget2(fm, &name_id) == 0 &&
                dg_mget4(fm, &name_len) == 0 &&
                name_id == BGL_REC_NAME &&
                name_len >= 6U &&
                pos + 40 + (size_t)name_len <= rec_end) {
                bgl_read_fixed_sbuf(fm, (size_t)name_len - 6U, sc->tmp_name);
            }
        }
        ndb.name = sc->tmp_name;

        ++sc->stats.ndbs;
        if (sc->cb.on_ndb != NULL) {
            if (sc->cb.on_ndb(&ndb, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        pos = rec_end;
    }

    return BGL_OK;
}

/* =========================================================================
 * Marker Beacon Section (0x0018)
 * ========================================================================= */

int bgl_decode_marker_chunk(bgl_scanner *sc, dg_filemap *fm,
                            size_t count, size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;
    size_t i;

    for (i = 0; i < count && pos + 28 <= end; ++i) {
        dg_u16     rec_id;
        dg_u16     rec_len;
        dg_u8      resvd;
        dg_u16     hdg_raw;
        dg_u8      mkb_type;
        long       lon_raw;
        long       lat_raw;
        long       alt_raw;
        dg_u32     id_raw;
        dg_u32     reg_raw;
        bgl_marker mkb;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &rec_id) != 0 ||
            dg_mget2(fm, &rec_len) != 0) {
            break;
        }
        if (rec_id != BGL_REC_MARKER || rec_len < 28U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed Marker record at 0x%lX (id=0x%04X len=%u)",
                     (unsigned long)pos, (unsigned int)rec_id, (unsigned int)rec_len);
            break;
        }

        if (dg_mget1(fm, &resvd) != 0 ||
            dg_mget2(fm, &hdg_raw) != 0 ||
            dg_mget1(fm, &mkb_type) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            dg_mget4(fm, &id_raw) != 0 ||
            dg_mget4(fm, &reg_raw) != 0) {
            break;
        }
        (void)resvd;

        memset(&mkb, 0, sizeof(mkb));
        mkb.file_offset = pos;
        mkb.marker_type = mkb_type;
        mkb.lat         = bgl_fslat_to_deg(lat_raw);
        mkb.lon         = bgl_fslon_to_deg(lon_raw);

        if (!bgl_in_radius(sc, mkb.lat, mkb.lon)) {
            ++sc->stats.records_filtered;
            pos += (size_t)rec_len;
            continue;
        }

        mkb.alt_m   = (double)alt_raw / 1000.0;
        mkb.heading = ((double)hdg_raw * 360.0) / 65280.0;
        bgl_decode_icao(id_raw, mkb.ident, sizeof(mkb.ident));
        bgl_decode_region((reg_raw == 0U) ? 2U : reg_raw, mkb.region, sizeof(mkb.region));

        ++sc->stats.markers;
        if (sc->cb.on_marker != NULL) {
            if (sc->cb.on_marker(&mkb, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        pos += (size_t)rec_len;
    }

    return BGL_OK;
}

/* =========================================================================
 * Waypoint & Route Section (0x0022)
 * ========================================================================= */

int bgl_decode_single_waypoint(bgl_scanner *sc, dg_filemap *fm,
                               size_t offset, int is_terminal)
{
    dg_u16       rec_id;
    dg_u32       rec_len;
    dg_u8        wpt_type;
    dg_u8        route_count;
    long         lon_raw;
    long         lat_raw;
    float        magvar_f;
    dg_u32       id_raw;
    dg_u32       reg_raw;
    size_t       rec_end;
    bgl_waypoint wpt;
    bgl_route   *routes = NULL;
    size_t       parsed_routes = 0;

    if (offset + 28 > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0) {
        return BGL_OK;
    }
    if (rec_id != BGL_REC_WAYPOINT || rec_len < 28U || offset + (size_t)rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    rec_end = offset + (size_t)rec_len;

    if (dg_mget1(fm, &wpt_type) != 0 ||
        dg_mget1(fm, &route_count) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        dg_mgetfloat(fm, &magvar_f) != 0 ||
        dg_mget4(fm, &id_raw) != 0 ||
        dg_mget4(fm, &reg_raw) != 0) {
        return BGL_OK;
    }

    memset(&wpt, 0, sizeof(wpt));
    wpt.file_offset = offset;
    wpt.wpt_type    = wpt_type;
    wpt.is_terminal = is_terminal;
    wpt.lat         = bgl_fslat_to_deg(lat_raw);
    wpt.lon         = bgl_fslon_to_deg(lon_raw);
    wpt.magvar      = bgl_magvar_deg((double)magvar_f);
    bgl_decode_icao(id_raw, wpt.ident, sizeof(wpt.ident));
    bgl_decode_region(reg_raw, wpt.region, sizeof(wpt.region));

    /* Each route segment is exactly 33 bytes (1 + 8 + 4 + 4 + 4 + 4 + 4 + 4);
     * the waypoint record itself is padded to a 4-byte boundary at the tail. */
    if (!is_terminal && route_count > 0U && offset + 28 + 33 <= rec_end) {
        size_t r;
        size_t rpos = offset + 28;

        routes = (bgl_route *)calloc((size_t)route_count, sizeof(*routes));
        if (routes == NULL) {
            return BGL_ERR_NOMEM;
        }
        for (r = 0; r < (size_t)route_count && rpos + 33 <= rec_end; ++r, rpos += 33) {
            dg_u8   rtype;
            char    rname[8];
            dg_u32  next_id;
            dg_u32  next_reg;
            float   next_alt;
            dg_u32  prev_id;
            dg_u32  prev_reg;
            float   prev_alt;
            bgl_route *rt = &routes[parsed_routes];

            if (dg_mseek(fm, (dg_s64)rpos, SEEK_SET) != 0 ||
                dg_mget1(fm, &rtype) != 0 ||
                dg_mread_exact(fm, rname, 8) != 0 ||
                dg_mget4(fm, &next_id) != 0 ||
                dg_mget4(fm, &next_reg) != 0 ||
                dg_mgetfloat(fm, &next_alt) != 0 ||
                dg_mget4(fm, &prev_id) != 0 ||
                dg_mget4(fm, &prev_reg) != 0 ||
                dg_mgetfloat(fm, &prev_alt) != 0) {
                break;
            }

            rt->route_type = rtype;
            memcpy(rt->name, rname, 8);
            rt->name[8] = '\0';

            if (prev_id != 0U) {
                rt->has_prev   = 1;
                rt->prev_alt_m = (double)prev_alt;
                bgl_decode_icao(prev_id, rt->prev_ident, sizeof(rt->prev_ident));
                bgl_decode_region(prev_reg, rt->prev_region, sizeof(rt->prev_region));
            }
            if (next_id != 0U) {
                rt->has_next   = 1;
                rt->next_alt_m = (double)next_alt;
                bgl_decode_icao(next_id, rt->next_ident, sizeof(rt->next_ident));
                bgl_decode_region(next_reg, rt->next_region, sizeof(rt->next_region));
            }
            ++parsed_routes;
        }
    }

    wpt.routes      = routes;
    wpt.route_count = parsed_routes;

    ++sc->stats.waypoints;
    if (sc->cb.on_waypoint != NULL) {
        int cb_rc = sc->cb.on_waypoint(&wpt, sc->user_ctx);
        free(routes);
        return (cb_rc != 0) ? BGL_ERR_ABORTED : BGL_OK;
    }

    free(routes);
    return BGL_OK;
}

int bgl_decode_waypoint_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;

    while (pos + 6 <= end) {
        dg_u16 rec_id;
        dg_u32 rec_len;
        long   lon_raw;
        long   lat_raw;
        dg_u32 id_raw;
        dg_u32 reg_raw;
        size_t rec_end;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &rec_id) != 0 ||
            dg_mget4(fm, &rec_len) != 0) {
            break;
        }
        /* MSFS DeleteNavigation (0x00DB) records appear inline in Waypoint chunks */
        if (rec_id == BGL_REC_DELETE_NAV_MSFS && rec_len >= 6U &&
            pos + (size_t)rec_len <= end) {
            bgl_note_sim(sc, BGL_SIM_MSFS2020);
            pos += (size_t)rec_len;
            continue;
        }
        if (rec_id != BGL_REC_WAYPOINT || rec_len < 28U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed Waypoint record at 0x%lX (id=0x%04X len=%lu)",
                     (unsigned long)pos, (unsigned int)rec_id, (unsigned long)rec_len);
            break;
        }
        rec_end = pos + (size_t)rec_len;

        if (dg_mseek(fm, (dg_s64)(pos + 8), SEEK_SET) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            dg_mseek(fm, (dg_s64)(pos + 20), SEEK_SET) != 0 ||
            dg_mget4(fm, &id_raw) != 0 ||
            dg_mget4(fm, &reg_raw) != 0) {
            break;
        }

        /* Terminal waypoints belong inside their owning Airport element */
        if ((id_raw & 0x0FU) == BGL_FIX_TERMINAL_WAYPOINT) {
            char apt_icao[8];
            int  rc;

            bgl_decode_ils_ident(reg_raw >> 11, apt_icao, sizeof(apt_icao));
            if (apt_icao[0] != '\0') {
                rc = bgl_add_twpt_offset(sc, apt_icao, pos);
                if (rc != BGL_OK) {
                    return rc;
                }
            }
            pos = rec_end;
            continue;
        }

        if (!bgl_in_radius(sc, bgl_fslat_to_deg(lat_raw), bgl_fslon_to_deg(lon_raw))) {
            ++sc->stats.records_filtered;
            pos = rec_end;
            continue;
        }

        {
            int rc = bgl_decode_single_waypoint(sc, fm, pos, 0);
            if (rc != BGL_OK) {
                return rc;
            }
        }

        pos = rec_end;
    }

    return BGL_OK;
}

/* =========================================================================
 * Geopol (0x0023) & Airspace Boundary (0x0020)
 * ========================================================================= */

static int decode_geopol_entry(bgl_scanner *sc, dg_filemap *fm,
                               size_t start, size_t len)
{
    dg_u16     rec_id;
    dg_u32     rec_len;
    dg_u16     flags_cnt;
    long       min_lon;
    long       min_lat;
    long       max_lon;
    long       max_lat;
    size_t     vpos;
    size_t     vend;
    bgl_geopol gp;

    if (len < 24U || start + len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)start, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0 ||
        dg_mget2(fm, &flags_cnt) != 0 ||
        bgl_mget_s32(fm, &min_lon) != 0 ||
        bgl_mget_s32(fm, &min_lat) != 0 ||
        bgl_mget_s32(fm, &max_lon) != 0 ||
        bgl_mget_s32(fm, &max_lat) != 0) {
        return BGL_OK;
    }
    (void)rec_id;
    (void)rec_len;

    memset(&gp, 0, sizeof(gp));
    gp.file_offset  = start;
    gp.is_boundary  = (flags_cnt & BGL_GEOPOL_BOUNDARY) ? 1 : 0;
    gp.min_lon      = bgl_fslon_to_deg(min_lon);
    gp.min_lat      = bgl_fslat_to_deg(min_lat);
    gp.max_lon      = bgl_fslon_to_deg(max_lon);
    gp.max_lat      = bgl_fslat_to_deg(max_lat);
    gp.vertex_count = (len - 24U) / 8U;

    if (!bgl_box_in_radius(sc, gp.min_lat, gp.max_lat, gp.min_lon, gp.max_lon)) {
        ++sc->stats.records_filtered;
        return BGL_OK;
    }

    ++sc->stats.geopols;
    if (sc->cb.on_geopol_start != NULL) {
        if (sc->cb.on_geopol_start(&gp, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    vpos = start + 24U;
    vend = start + len;
    if (sc->cb.on_geopol_vertex != NULL) {
        while (vpos + 8 <= vend) {
            long vlon;
            long vlat;
            if (bgl_mget_s32(fm, &vlon) != 0 || bgl_mget_s32(fm, &vlat) != 0) {
                break;
            }
            if (sc->cb.on_geopol_vertex(bgl_fslat_to_deg(vlat),
                                        bgl_fslon_to_deg(vlon),
                                        sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
            vpos += 8U;
        }
    }

    if (sc->cb.on_geopol_end != NULL) {
        if (sc->cb.on_geopol_end(&gp, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_boundary_entry(bgl_scanner *sc, dg_filemap *fm,
                                 size_t start, size_t len)
{
    dg_u16       rec_id;
    dg_u32       rec_len;
    dg_u8        bdry_kind;
    dg_u8        alt_kind;
    long         min_lon;
    long         min_lat;
    long         min_alt;
    long         max_lon;
    long         max_lat;
    long         max_alt;
    size_t       rec_end;
    size_t       sub_pos;
    size_t       geom_offset = 0;
    bgl_boundary bdry;

    if (len < 32U || start + len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)start, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0 ||
        dg_mget1(fm, &bdry_kind) != 0 ||
        dg_mget1(fm, &alt_kind) != 0 ||
        bgl_mget_s32(fm, &min_lon) != 0 ||
        bgl_mget_s32(fm, &min_lat) != 0 ||
        bgl_mget_s32(fm, &min_alt) != 0 ||
        bgl_mget_s32(fm, &max_lon) != 0 ||
        bgl_mget_s32(fm, &max_lat) != 0 ||
        bgl_mget_s32(fm, &max_alt) != 0) {
        return BGL_OK;
    }
    (void)rec_id;

    if (rec_len < 32U || start + (size_t)rec_len > dg_msize(fm)) {
        rec_end = start + len;
    } else {
        rec_end = start + (size_t)rec_len;
    }

    memset(&bdry, 0, sizeof(bdry));
    bdry.file_offset   = start;
    bdry.boundary_type = bdry_kind;
    bdry.min_alt_type  = (dg_u8)(alt_kind & 0x0FU);
    bdry.max_alt_type  = (dg_u8)((alt_kind >> 4) & 0x0FU);
    bdry.min_alt_m     = (double)min_alt / 1000.0;
    bdry.max_alt_m     = (double)max_alt / 1000.0;
    bdry.min_lon       = bgl_fslon_to_deg(min_lon);
    bdry.min_lat       = bgl_fslat_to_deg(min_lat);
    bdry.max_lon       = bgl_fslon_to_deg(max_lon);
    bdry.max_lat       = bgl_fslat_to_deg(max_lat);

    if (!bgl_box_in_radius(sc, bdry.min_lat, bdry.max_lat,
                           bdry.min_lon, bdry.max_lon)) {
        ++sc->stats.records_filtered;
        return BGL_OK;
    }

    sbuf_clear(sc->tmp_name);
    sbuf_clear(sc->tmp_name2);

    /* Walk sub-records (0x19 name, 0x12 COM frequency, 0x21 geometry) in any order */
    sub_pos = start + 32U;
    while (sub_pos + 6 <= rec_end) {
        dg_u16 sub_id;
        dg_u32 sub_len;

        if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &sub_id) != 0 ||
            dg_mget4(fm, &sub_len) != 0) {
            break;
        }
        if (sub_len < 6U || sub_pos + (size_t)sub_len > rec_end) {
            break;
        }

        if (sub_id == BGL_REC_NAME) {
            bgl_read_fixed_sbuf(fm, (size_t)sub_len - 6U, sc->tmp_name);
        } else if (sub_id == BGL_REC_COM && sub_len >= 12U) {
            dg_u16 ctype;
            long   cfreq;
            if (dg_mget2(fm, &ctype) == 0 && bgl_mget_s32(fm, &cfreq) == 0) {
                bdry.has_com      = 1;
                bdry.com_type     = ctype;
                bdry.com_freq_mhz = (double)cfreq / 1000000.0;
                bgl_read_fixed_sbuf(fm, (size_t)sub_len - 12U, sc->tmp_name2);
            }
        } else if (sub_id == BGL_REC_BOUNDARY_GEOM && geom_offset == 0) {
            geom_offset = sub_pos;
        }
        sub_pos += (size_t)sub_len;
    }

    bdry.name     = sc->tmp_name;
    bdry.com_name = sc->tmp_name2;

    ++sc->stats.boundaries;
    if (sc->cb.on_boundary_start != NULL) {
        if (sc->cb.on_boundary_start(&bdry, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    /* Emit all 0x21 geometry blocks */
    sub_pos = (geom_offset != 0) ? geom_offset : rec_end;
    while (sub_pos + 6 <= rec_end) {
        dg_u16 sub_id;
        dg_u32 sub_len;

        if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &sub_id) != 0 ||
            dg_mget4(fm, &sub_len) != 0) {
            break;
        }
        if (sub_len < 6U || sub_pos + (size_t)sub_len > rec_end) {
            break;
        }

        if (sub_id == BGL_REC_BOUNDARY_GEOM && sub_len >= 8U &&
            sc->cb.on_boundary_elem != NULL) {
            dg_u16 count;
            dg_u16 k;
            size_t epos = sub_pos + 8U;
            size_t eend = sub_pos + (size_t)sub_len;

            if (dg_mget2(fm, &count) == 0) {
                for (k = 0; k < count && epos + 10 <= eend; ++k, epos += 10U) {
                    dg_u8             eid;
                    dg_u8             eidx;
                    bgl_boundary_elem elem;

                    if (dg_mseek(fm, (dg_s64)epos, SEEK_SET) != 0 ||
                        dg_mget1(fm, &eid) != 0 ||
                        dg_mget1(fm, &eidx) != 0) {
                        break;
                    }
                    memset(&elem, 0, sizeof(elem));
                    elem.kind  = (bgl_boundary_elem_kind)eid;
                    elem.index = eidx;

                    if (eid == BGL_BDRY_CIRCLE) {
                        float rad_f;
                        if (dg_mseek(fm, (dg_s64)(epos + 6U), SEEK_SET) != 0 ||
                            dg_mgetfloat(fm, &rad_f) != 0) {
                            break;
                        }
                        elem.radius_m = (double)rad_f;
                    } else if (eid >= BGL_BDRY_START && eid <= BGL_BDRY_ARC_CCW) {
                        long elat;
                        long elon;
                        if (bgl_mget_s32(fm, &elat) != 0 ||
                            bgl_mget_s32(fm, &elon) != 0) {
                            break;
                        }
                        elem.lat = bgl_fslat_to_deg(elat);
                        elem.lon = bgl_fslon_to_deg(elon);
                    } else {
                        continue;
                    }

                    if (sc->cb.on_boundary_elem(&bdry, &elem, sc->user_ctx) != 0) {
                        return BGL_ERR_ABORTED;
                    }
                }
            }
        }
        sub_pos += (size_t)sub_len;
    }

    if (sc->cb.on_boundary_end != NULL) {
        if (sc->cb.on_boundary_end(&bdry, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

int bgl_decode_geopol_or_boundary(bgl_scanner *sc, dg_filemap *fm,
                                  dg_u32 sec_type, dg_u32 group_count,
                                  size_t group_offset, size_t table_size)
{
    size_t fsize = dg_msize(fm);
    size_t tab_start;
    size_t tab_end;
    size_t est_entries;
    htab  *seen;
    size_t pos;
    int    rc = BGL_OK;

    if (group_offset >= fsize || group_offset + table_size > fsize) {
        bgl_warn(sc, "Geopol/Boundary table out of bounds at 0x%lX",
                 (unsigned long)group_offset);
        return BGL_OK;
    }
    tab_start = group_offset + ((size_t)group_count * BGL_SUBSECTION_HDR_SIZE);
    tab_end   = group_offset + table_size;
    if (tab_start >= tab_end) {
        return BGL_OK;
    }

    est_entries = (tab_end - tab_start) / 8U;
    if (est_entries < 64U) {
        est_entries = 64U;
    }
    seen = htab_init(est_entries, offset_hash_fn, offset_cmp_fn);
    if (seen == NULL) {
        return BGL_ERR_NOMEM;
    }

    for (pos = tab_start; pos + 8 <= tab_end; pos += 8U) {
        dg_u32  rec_off;
        dg_u32  rec_sz;
        size_t  key_val;
        size_t *key_ptr;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget4(fm, &rec_off) != 0 ||
            dg_mget4(fm, &rec_sz) != 0) {
            break;
        }

        key_val = (size_t)rec_off;
        if (htab_contains(seen, &key_val)) {
            continue;
        }
        key_ptr = (size_t *)malloc(sizeof(*key_ptr));
        if (key_ptr == NULL) {
            rc = BGL_ERR_NOMEM;
            break;
        }
        *key_ptr = key_val;
        if (htab_insert(seen, key_ptr, key_ptr, NULL) < 0) {
            free(key_ptr);
            rc = BGL_ERR_NOMEM;
            break;
        }

        if (sec_type == BGL_SEC_GEOPOL) {
            rc = decode_geopol_entry(sc, fm, (size_t)rec_off, (size_t)rec_sz);
        } else {
            rc = decode_boundary_entry(sc, fm, (size_t)rec_off, (size_t)rec_sz);
        }
        if (rc != BGL_OK) {
            break;
        }
    }

    htab_kill(seen, offset_free_key, NULL, NULL);
    return rc;
}

/* =========================================================================
 * ExclusionRectangle Section (0x002E)
 * Fixed from 2007 version: iterates ALL records in the subsection (20 bytes each).
 * ========================================================================= */

int bgl_decode_exclusion_chunk(bgl_scanner *sc, dg_filemap *fm,
                               size_t count, size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;
    size_t i;

    for (i = 0; i < count && pos + 20 <= end; ++i, pos += 20U) {
        dg_u16        flags;
        dg_u16        filler;
        long          lon_min;
        long          lat_max;
        long          lon_max;
        long          lat_min;
        bgl_exclusion exc;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &flags) != 0 ||
            dg_mget2(fm, &filler) != 0 ||
            bgl_mget_s32(fm, &lon_min) != 0 ||
            bgl_mget_s32(fm, &lat_max) != 0 ||
            bgl_mget_s32(fm, &lon_max) != 0 ||
            bgl_mget_s32(fm, &lat_min) != 0) {
            break;
        }
        (void)filler;

        if ((flags & (0x0FF8U | BGL_EXC_MSFS_ALL)) == 0U) {
            continue;
        }
        if ((flags & BGL_EXC_MSFS_ALL) != 0U) {
            bgl_note_sim(sc, BGL_SIM_MSFS2020);
        }

        memset(&exc, 0, sizeof(exc));
        exc.file_offset = pos;
        exc.flags       = flags;
        exc.lon_min     = bgl_fslon_to_deg(lon_min);
        exc.lat_max     = bgl_fslat_to_deg(lat_max);
        exc.lon_max     = bgl_fslon_to_deg(lon_max);
        exc.lat_min     = bgl_fslat_to_deg(lat_min);

        if (!bgl_box_in_radius(sc, exc.lat_min, exc.lat_max,
                               exc.lon_min, exc.lon_max)) {
            ++sc->stats.records_filtered;
            continue;
        }

        ++sc->stats.exclusions;
        if (sc->cb.on_exclusion != NULL) {
            if (sc->cb.on_exclusion(&exc, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }

    return BGL_OK;
}

/* =========================================================================
 * TimeZone Section (0x002F) - Completed for FSX (24-byte) & FS9 (20-byte)
 *
 * Binary record layout verified against FSX BglComp output (timezone.BGL &
 * AF2_LEIB.BGL):
 *   +0x00 (4B s32) : longitudeMinimum (packed)
 *   +0x04 (4B s32) : latitudeMaximum  (packed)
 *   +0x08 (4B s32) : longitudeMaximum (packed)
 *   +0x0C (4B s32) : latitudeMinimum  (packed)
 *   +0x10 (2B s16) : timedeviation (minutes from GMT, -1440..+1440)
 *   +0x12 (1B u8)  : priority (0..255)
 *   FSX 24-byte record:
 *   +0x13 (1B s8)  : daylightSavingsTimeShift (minutes, -120..+120)
 *   +0x14 (4B u32) : packed DST rules:
 *                      bits  0.. 8 (9b): daylightSavingsStartDayOfYearBase (1..366)
 *                      bits  9..11 (3b): daylightSavingsStartDayOfWeek (0=ANY..7=SAT)
 *                      bits 12..20 (9b): daylightSavingsEndDayOfYearBase (1..366)
 *                      bits 21..23 (3b): daylightSavingsEndDayOfWeek (0=ANY..7=SAT)
 *   FS9 20-byte record:
 *   +0x13 (1B u8)  : legacy daylightSavings flag/region preset
 * ========================================================================= */

int bgl_decode_timezone_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t count, size_t offset, size_t length)
{
    size_t rec_size;
    size_t pos = offset;
    size_t end = offset + length;
    size_t i;

    if (count == 0 || length < 20U) {
        return BGL_OK;
    }

    rec_size = length / count;
    if (rec_size >= 24U) {
        rec_size = 24U;
    } else if (rec_size >= 20U) {
        rec_size = 20U;
    } else {
        bgl_warn(sc, "Unexpected TimeZone record size %lu at 0x%lX",
                 (unsigned long)rec_size, (unsigned long)offset);
        return BGL_OK;
    }

    for (i = 0; i < count && pos + rec_size <= end; ++i, pos += rec_size) {
        long         lon_min;
        long         lat_max;
        long         lon_max;
        long         lat_min;
        int          td_min;
        dg_u8        priority;
        bgl_timezone tz;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            bgl_mget_s32(fm, &lon_min) != 0 ||
            bgl_mget_s32(fm, &lat_max) != 0 ||
            bgl_mget_s32(fm, &lon_max) != 0 ||
            bgl_mget_s32(fm, &lat_min) != 0 ||
            bgl_mget_s16(fm, &td_min) != 0 ||
            dg_mget1(fm, &priority) != 0) {
            break;
        }

        memset(&tz, 0, sizeof(tz));
        tz.file_offset    = pos;
        tz.lon_min        = bgl_fslon_to_deg(lon_min);
        tz.lat_max        = bgl_fslat_to_deg(lat_max);
        tz.lon_max        = bgl_fslon_to_deg(lon_max);
        tz.lat_min        = bgl_fslat_to_deg(lat_min);
        tz.time_deviation = td_min;
        tz.priority       = priority;

        if (rec_size == 24U) {
            int    dst_shift;
            dg_u32 packed;

            if (bgl_mget_s8(fm, &dst_shift) != 0 ||
                dg_mget4(fm, &packed) != 0) {
                break;
            }
            tz.is_fsx         = 1;
            tz.dst_time_shift = dst_shift;
            tz.dst_start_doy  = (dg_u16)(packed & 0x1FFUL);
            tz.dst_start_dow  = (dg_u8)((packed >> 9) & 0x07UL);
            tz.dst_end_doy    = (dg_u16)((packed >> 12) & 0x1FFUL);
            tz.dst_end_dow    = (dg_u8)((packed >> 21) & 0x07UL);
        } else {
            dg_u8 dst_reg;
            if (dg_mget1(fm, &dst_reg) != 0) {
                break;
            }
            tz.is_fsx     = 0;
            tz.dst_region = dst_reg;
        }

        if (!bgl_box_in_radius(sc, tz.lat_min, tz.lat_max,
                               tz.lon_min, tz.lon_max)) {
            ++sc->stats.records_filtered;
            continue;
        }

        ++sc->stats.timezones;
        if (sc->cb.on_timezone != NULL) {
            if (sc->cb.on_timezone(&tz, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }

    return BGL_OK;
}

/* =========================================================================
 * NameList Section (0x0027) -> parray of sbuf* + htab of bgl_icao_entry*
 * ========================================================================= */

static int read_namelist_strings(dg_filemap *fm, size_t base,
                                 long rel_ptr, dg_u16 count,
                                 size_t limit_end, parray *out_arr)
{
    size_t str_base;
    dg_u16 i;

    if (count == 0U || rel_ptr < 0) {
        return BGL_OK;
    }

    str_base = base + (size_t)rel_ptr + ((size_t)count * 4U);
    if (str_base >= limit_end) {
        return BGL_OK;
    }

    if (dg_mseek(fm, (dg_s64)str_base, SEEK_SET) != 0) {
        return BGL_OK;
    }

    for (i = 0; i < count; ++i) {
        sbuf *entry = sbuf_init(64);
        if (entry == NULL) {
            return BGL_ERR_NOMEM;
        }
        if (bgl_read_bounded_cstr(fm, limit_end, entry) != 0) {
            sbuf_kill(entry);
            break;
        }
        if (parray_add(out_arr, entry, NULL) != PARRAY_OK) {
            sbuf_kill(entry);
            return BGL_ERR_NOMEM;
        }
    }

    return BGL_OK;
}

int bgl_decode_namelist_chunk(bgl_scanner *sc, dg_filemap *fm,
                              size_t offset, size_t length, int is_fs24)
{
    dg_u16 rec_id;
    dg_u16 unk1;
    dg_u16 unk2;
    dg_u16 reg_cnt;
    dg_u16 ctry_cnt;
    dg_u16 state_cnt;
    dg_u16 city_cnt;
    dg_u16 apt_cnt;
    dg_u16 icao_cnt;
    long   reg_ptr;
    long   ctry_ptr;
    long   state_ptr;
    long   city_ptr;
    long   apt_ptr;
    long   icao_ptr;
    size_t end = offset + length;
    size_t icao_stride = is_fs24 ? 28U : 20U;
    dg_u16 i;
    int    rc;

    if (is_fs24) {
        bgl_note_sim(sc, BGL_SIM_MSFS2024);
    }
    if (length < 42U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget2(fm, &unk1) != 0 ||
        dg_mget2(fm, &unk2) != 0 ||
        dg_mget2(fm, &reg_cnt) != 0 ||
        dg_mget2(fm, &ctry_cnt) != 0 ||
        dg_mget2(fm, &state_cnt) != 0 ||
        dg_mget2(fm, &city_cnt) != 0 ||
        dg_mget2(fm, &apt_cnt) != 0 ||
        dg_mget2(fm, &icao_cnt) != 0 ||
        bgl_mget_s32(fm, &reg_ptr) != 0 ||
        bgl_mget_s32(fm, &ctry_ptr) != 0 ||
        bgl_mget_s32(fm, &state_ptr) != 0 ||
        bgl_mget_s32(fm, &city_ptr) != 0 ||
        bgl_mget_s32(fm, &apt_ptr) != 0 ||
        bgl_mget_s32(fm, &icao_ptr) != 0) {
        return BGL_OK;
    }
    (void)rec_id;
    (void)unk1;
    (void)unk2;

    if ((rc = read_namelist_strings(fm, offset, reg_ptr,   reg_cnt,   end, sc->regions))   != BGL_OK ||
        (rc = read_namelist_strings(fm, offset, ctry_ptr,  ctry_cnt,  end, sc->countries)) != BGL_OK ||
        (rc = read_namelist_strings(fm, offset, state_ptr, state_cnt, end, sc->states))    != BGL_OK ||
        (rc = read_namelist_strings(fm, offset, city_ptr,  city_cnt,  end, sc->cities))    != BGL_OK ||
        (rc = read_namelist_strings(fm, offset, apt_ptr,   apt_cnt,   end, sc->airports))  != BGL_OK) {
        return rc;
    }

    if (icao_cnt > 0U && icao_ptr >= 0) {
        size_t pos = offset + (size_t)icao_ptr;
        for (i = 0; i < icao_cnt && pos + icao_stride <= end; ++i, pos += icao_stride) {
            dg_u8           b0;
            dg_u8           b1;
            dg_u8           b2;
            dg_u8           b3;
            dg_u16          city_i;
            dg_u16          apt_i;
            dg_u32          icao_id;
            dg_u32         *key_ptr;
            bgl_icao_entry *ent;

            if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
                dg_mget1(fm, &b0) != 0 ||
                dg_mget1(fm, &b1) != 0 ||
                dg_mget1(fm, &b2) != 0 ||
                dg_mget1(fm, &b3) != 0 ||
                dg_mget2(fm, &city_i) != 0 ||
                dg_mget2(fm, &apt_i) != 0 ||
                dg_mget4(fm, &icao_id) != 0) {
                break;
            }

            if (htab_contains(sc->icao_map, &icao_id)) {
                continue;
            }
            key_ptr = (dg_u32 *)malloc(sizeof(*key_ptr));
            ent     = (bgl_icao_entry *)malloc(sizeof(*ent));
            if (key_ptr == NULL || ent == NULL) {
                free(key_ptr);
                free(ent);
                return BGL_ERR_NOMEM;
            }

            *key_ptr         = icao_id;
            ent->icao_id     = icao_id;
            ent->region_idx  = (dg_u16)b0;
            ent->country_idx = (dg_u16)b1;
            ent->state_idx   = (dg_u16)((((unsigned int)(b3 & 0x0FU)) << 4) |
                                        ((unsigned int)(b2 >> 4)));
            ent->city_idx    = city_i;
            ent->airport_idx = apt_i;

            if (htab_insert(sc->icao_map, key_ptr, ent, NULL) < 0) {
                free(key_ptr);
                free(ent);
                return BGL_ERR_NOMEM;
            }
        }
    }

    return BGL_OK;
}
