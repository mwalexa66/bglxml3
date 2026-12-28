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
 * @file bgl_scan_apt.c
 * @brief BGL SAX decoders for Airports (FS9 0x0003 & FSX 0x003C) and every
 *        nested airport sub-record (Tower, DeleteAirport, Services, Com,
 *        Runway + ILS/GS/DME/VASI/Lights/Extensions, Start, Helipad, Aprons,
 *        ApronEdgeLights, Taxiways, Approaches/Transitions/Legs, Fences, Jetways).
 */

#include "bgl_scan_priv.h"
#include <math.h>

static void free_size_ptr(void *item, void *user_ctx)
{
    (void)user_ctx;
    free(item);
}

static int push_offset_parray(parray *arr, size_t val)
{
    size_t *p = (size_t *)malloc(sizeof(*p));
    if (p == NULL) {
        return BGL_ERR_NOMEM;
    }
    *p = val;
    if (parray_add(arr, p, NULL) != PARRAY_OK) {
        free(p);
        return BGL_ERR_NOMEM;
    }
    return BGL_OK;
}

/* =========================================================================
 * ILS Record Decoder (matched to Runway via sc->ils_map htab)
 * ========================================================================= */

static int decode_ils_at(bgl_scanner *sc, dg_filemap *fm, size_t offset)
{
    dg_u16  rec_id;
    dg_u32  rec_len;
    dg_u8   vtype;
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
    size_t  sub_pos;
    bgl_ils ils;

    if (offset + 40 > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0) {
        return BGL_OK;
    }
    if (rec_id != BGL_REC_VOR_ILS || rec_len < 40U ||
        offset + (size_t)rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    rec_end = offset + (size_t)rec_len;

    if (dg_mget1(fm, &vtype) != 0 ||
        dg_mget1(fm, &flags) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        bgl_mget_s32(fm, &alt_raw) != 0 ||
        bgl_mget_s32(fm, &freq_raw) != 0 ||
        dg_mgetfloat(fm, &range_f) != 0 ||
        dg_mgetfloat(fm, &magvar_f) != 0 ||
        dg_mget4(fm, &id_raw) != 0 ||
        dg_mget4(fm, &reg_raw) != 0) {
        return BGL_OK;
    }
    (void)vtype;
    (void)reg_raw;

    memset(&ils, 0, sizeof(ils));
    ils.file_offset = offset;
    ils.lat         = bgl_fslat_to_deg(lat_raw);
    ils.lon         = bgl_fslon_to_deg(lon_raw);
    ils.alt_m       = (double)alt_raw / 1000.0;
    ils.freq_mhz    = (double)freq_raw / 1000000.0;
    ils.range_m     = (double)range_f;
    ils.magvar      = bgl_magvar_deg((double)magvar_f);
    ils.back_course = (flags & BGL_VOR_FLAG_BACKCOURSE) ? 1 : 0;
    bgl_decode_icao(id_raw, ils.ident, sizeof(ils.ident));
    sbuf_clear(sc->tmp_name);

    sub_pos = offset + 40U;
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

        if (sub_id == BGL_REC_ILS_LOCALIZER && sub_len >= 16U) {
            dg_u8  end_byte;
            dg_u8  pad;
            float  hdg_f;
            float  wid_f;
            if (dg_mget1(fm, &end_byte) == 0 &&
                dg_mget1(fm, &pad) == 0 &&
                dg_mgetfloat(fm, &hdg_f) == 0 &&
                dg_mgetfloat(fm, &wid_f) == 0) {
                (void)pad;
                ils.is_secondary = ((end_byte >> 4) != 0U) ? 1 : 0;
                ils.heading      = (double)hdg_f;
                ils.width        = (double)wid_f;
            }
        } else if (sub_id == BGL_REC_ILS_GLIDESLOPE && sub_len >= 28U) {
            dg_u16 filler;
            long   glon;
            long   glat;
            long   galt;
            float  grng;
            float  gpitch;
            if (dg_mget2(fm, &filler) == 0 &&
                bgl_mget_s32(fm, &glon) == 0 &&
                bgl_mget_s32(fm, &glat) == 0 &&
                bgl_mget_s32(fm, &galt) == 0 &&
                dg_mgetfloat(fm, &grng) == 0 &&
                dg_mgetfloat(fm, &gpitch) == 0) {
                (void)filler;
                ils.has_gs     = 1;
                ils.gs.lon     = bgl_fslon_to_deg(glon);
                ils.gs.lat     = bgl_fslat_to_deg(glat);
                ils.gs.alt_m   = (double)galt / 1000.0;
                ils.gs.range_m = (double)grng;
                ils.gs.pitch   = (double)gpitch;
            }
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
                ils.has_dme     = 1;
                ils.dme.lon     = bgl_fslon_to_deg(dlon);
                ils.dme.lat     = bgl_fslat_to_deg(dlat);
                ils.dme.alt_m   = (double)dalt / 1000.0;
                ils.dme.range_m = (double)drng;
            }
        } else if (sub_id == BGL_REC_NAME) {
            bgl_read_fixed_sbuf(fm, (size_t)sub_len - 6U, sc->tmp_name);
        }

        sub_pos += (size_t)sub_len;
    }

    ils.name = sc->tmp_name;
    ++sc->stats.ils_count;
    if (sc->cb.on_ils != NULL) {
        if (sc->cb.on_ils(&ils, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int emit_matching_ils(bgl_scanner *sc, dg_filemap *fm,
                             dg_u32 packed_ils_id)
{
    char             ident[8];
    dlist           *lst;
    bgl_offset_node *node;

    if (packed_ils_id == 0U || sc->ils_map == NULL) {
        return BGL_OK;
    }
    bgl_decode_ils_ident(packed_ils_id, ident, sizeof(ident));
    if (ident[0] == '\0') {
        return BGL_OK;
    }
    lst = (dlist *)htab_search(sc->ils_map, ident);
    if (lst == NULL) {
        return BGL_OK;
    }
    for (node = (bgl_offset_node *)dlist_first(lst);
         node != NULL;
         node = (bgl_offset_node *)dlist_next(node)) {
        int rc = decode_ils_at(sc, fm, node->offset);
        if (rc != BGL_OK) {
            return rc;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * Runway & Sub-Records (0x0004)
 * ========================================================================= */

static int emit_runway_ext(bgl_scanner *sc, dg_filemap *fm, size_t offset)
{
    dg_u16         rec_id;
    dg_u32         rec_len;
    dg_u16         surf;
    float          len_f;
    float          wid_f = 0.0f;
    bgl_runway_ext ext;

    if (offset + 12U > dg_msize(fm) ||
        dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0 ||
        dg_mget2(fm, &surf) != 0 ||
        dg_mgetfloat(fm, &len_f) != 0) {
        return BGL_OK;
    }
    if (rec_len >= 16U && offset + 16U <= dg_msize(fm)) {
        dg_mgetfloat(fm, &wid_f);
    } else {
        wid_f = len_f;
    }

    ext.rec_id       = rec_id;
    ext.is_secondary = ((rec_id == BGL_REC_OFFSET_SEC) ||
                        (rec_id == BGL_REC_BLASTPAD_SEC) ||
                        (rec_id == BGL_REC_OVERRUN_SEC)) ? 1 : 0;
    ext.surface      = surf;
    ext.length_m     = (double)len_f;
    ext.width_m      = (double)wid_f;

    if (sc->cb.on_runway_ext != NULL) {
        if (sc->cb.on_runway_ext(&ext, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int emit_approach_lights(bgl_scanner *sc, dg_filemap *fm, size_t offset)
{
    dg_u16              rec_id;
    dg_u32              rec_len;
    dg_u8               flags;
    dg_u8               strobes;
    bgl_approach_lights al;

    if (offset + 8U > dg_msize(fm) ||
        dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0 ||
        dg_mget1(fm, &flags) != 0 ||
        dg_mget1(fm, &strobes) != 0) {
        return BGL_OK;
    }
    (void)rec_len;

    al.is_secondary = (rec_id == BGL_REC_APPLIGHTS_SEC ||
                       rec_id == BGL_REC_APPLIGHTS_SEC_MSFS) ? 1 : 0;
    al.system       = (dg_u8)(flags & BGL_APPLIGHT_SYSTEM_MASK);
    al.strobes      = strobes;
    al.reil         = (flags & BGL_APPLIGHT_REIL) ? 1 : 0;
    al.touchdown    = (flags & BGL_APPLIGHT_TOUCHDOWN) ? 1 : 0;
    al.end_lights   = (flags & BGL_APPLIGHT_ENDLIGHTS) ? 1 : 0;

    if (sc->cb.on_approach_lights != NULL) {
        if (sc->cb.on_approach_lights(&al, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int emit_vasi(bgl_scanner *sc, dg_filemap *fm, size_t offset)
{
    dg_u16   rec_id;
    dg_u32   rec_len;
    dg_u16   vtype;
    float    bx;
    float    bz;
    float    sp;
    float    pt;
    bgl_vasi vasi;

    if (offset + 24U > dg_msize(fm) ||
        dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget4(fm, &rec_len) != 0 ||
        dg_mget2(fm, &vtype) != 0 ||
        dg_mgetfloat(fm, &bx) != 0 ||
        dg_mgetfloat(fm, &bz) != 0 ||
        dg_mgetfloat(fm, &sp) != 0 ||
        dg_mgetfloat(fm, &pt) != 0) {
        return BGL_OK;
    }
    (void)rec_len;

    vasi.is_secondary  = (rec_id == BGL_REC_VASI_SEC_LEFT ||
                          rec_id == BGL_REC_VASI_SEC_RIGHT) ? 1 : 0;
    vasi.is_right_side = (rec_id == BGL_REC_VASI_PRIM_RIGHT ||
                          rec_id == BGL_REC_VASI_SEC_RIGHT) ? 1 : 0;
    vasi.vasi_type     = vtype;
    vasi.bias_x_m      = (double)bx;
    vasi.bias_z_m      = (double)bz;
    vasi.spacing_m     = (double)sp;
    vasi.pitch         = (double)pt;

    if (sc->cb.on_vasi != NULL) {
        if (sc->cb.on_vasi(&vasi, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_runway(bgl_scanner *sc, dg_filemap *fm,
                         dg_u16 rec_id, size_t offset, size_t rec_len)
{
    bgl_runway rwy;
    dg_u16     raw_surf;
    dg_u32     prim_ils;
    dg_u32     sec_ils;
    long       lon_raw;
    long       lat_raw;
    long       alt_raw;
    float      len_f;
    float      wid_f;
    float      hdg_f;
    float      pat_alt_f;
    int        is_p3d  = (rec_id == BGL_REC_RUNWAY_P3D) ? 1 : 0;
    int        is_msfs = (rec_id == BGL_REC_RUNWAY_MSFS) ? 1 : 0;
    size_t     hdr_sz  = is_msfs ? 96U : (is_p3d ? 68U : 52U);
    size_t     sub_pos;
    size_t     rec_end = offset + rec_len;
    parray    *thresholds = NULL;
    parray    *blastpads  = NULL;
    parray    *overruns   = NULL;
    parray    *applights  = NULL;
    parray    *vasis      = NULL;
    size_t     i;
    int        rc = BGL_OK;

    if (rec_len < hdr_sz || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }

    if (is_msfs) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
    } else if (is_p3d) {
        bgl_note_sim(sc, BGL_SIM_P3DV4);
    }

    memset(&rwy, 0, sizeof(rwy));
    rwy.file_offset = offset;

    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &raw_surf) != 0 ||
        dg_mget1(fm, &rwy.primary_number) != 0 ||
        dg_mget1(fm, &rwy.primary_designator) != 0 ||
        dg_mget1(fm, &rwy.secondary_number) != 0 ||
        dg_mget1(fm, &rwy.secondary_designator) != 0 ||
        dg_mget4(fm, &prim_ils) != 0 ||
        dg_mget4(fm, &sec_ils) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        bgl_mget_s32(fm, &alt_raw) != 0 ||
        dg_mgetfloat(fm, &len_f) != 0 ||
        dg_mgetfloat(fm, &wid_f) != 0 ||
        dg_mgetfloat(fm, &hdg_f) != 0 ||
        dg_mgetfloat(fm, &pat_alt_f) != 0 ||
        dg_mget2(fm, &rwy.markings) != 0 ||
        dg_mget1(fm, &rwy.lights) != 0 ||
        dg_mget1(fm, &rwy.pattern_flags) != 0) {
        return BGL_OK;
    }

    rwy.surface       = (dg_u16)(raw_surf & BGL_RWY_SURF_MASK);
    rwy.transparent   = (raw_surf & BGL_RWY_SURF_TRANSPARENT) ? 1 : 0;
    rwy.lon           = bgl_fslon_to_deg(lon_raw);
    rwy.lat           = bgl_fslat_to_deg(lat_raw);
    rwy.alt_m         = (double)alt_raw / 1000.0;
    rwy.length_m      = (double)len_f;
    rwy.width_m       = (double)wid_f;
    rwy.heading       = (double)hdg_f;
    rwy.pattern_alt_m = (double)pat_alt_f;

    if (is_p3d) {
        if (bgl_guid_read(fm, &rwy.material_set) == 0 &&
            !bgl_guid_is_nil(&rwy.material_set)) {
            rwy.has_material_set = 1;
        }
    } else if (is_msfs) {
        if (dg_mseek(fm, (dg_s64)(offset + 0x4CU), SEEK_SET) == 0 &&
            bgl_guid_read(fm, &rwy.material_set) == 0 &&
            !bgl_guid_is_nil(&rwy.material_set)) {
            rwy.has_material_set = 1;
        }
    }

    ++sc->stats.runways;
    if (sc->cb.on_runway_start != NULL) {
        if (sc->cb.on_runway_start(&rwy, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    /* Collect sub-records into pooled parrays to emit in strict BGLComp XSD order */
    thresholds = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    blastpads  = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    overruns   = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    applights  = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    vasis      = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    if (thresholds == NULL || blastpads == NULL || overruns == NULL ||
        applights == NULL || vasis == NULL) {
        rc = BGL_ERR_NOMEM;
        goto cleanup;
    }

    sub_pos = offset + hdr_sz;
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

        switch (sub_id) {
            case BGL_REC_OFFSET_PRIM:
            case BGL_REC_OFFSET_SEC:
                rc = push_offset_parray(thresholds, sub_pos);
                break;
            case BGL_REC_BLASTPAD_PRIM:
            case BGL_REC_BLASTPAD_SEC:
                rc = push_offset_parray(blastpads, sub_pos);
                break;
            case BGL_REC_OVERRUN_PRIM:
            case BGL_REC_OVERRUN_SEC:
                rc = push_offset_parray(overruns, sub_pos);
                break;
            case BGL_REC_APPLIGHTS_PRIM:
            case BGL_REC_APPLIGHTS_SEC:
            case BGL_REC_APPLIGHTS_PRIM_MSFS:
            case BGL_REC_APPLIGHTS_SEC_MSFS:
                rc = push_offset_parray(applights, sub_pos);
                break;
            case BGL_REC_VASI_PRIM_LEFT:
            case BGL_REC_VASI_PRIM_RIGHT:
            case BGL_REC_VASI_SEC_LEFT:
            case BGL_REC_VASI_SEC_RIGHT:
                rc = push_offset_parray(vasis, sub_pos);
                break;
            default:
                break;
        }
        if (rc != BGL_OK) {
            goto cleanup;
        }
        sub_pos += (size_t)sub_len;
    }

    for (i = 0; i < parray_count(thresholds); ++i) {
        rc = emit_runway_ext(sc, fm, *(const size_t *)parray_get(thresholds, i));
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }
    for (i = 0; i < parray_count(blastpads); ++i) {
        rc = emit_runway_ext(sc, fm, *(const size_t *)parray_get(blastpads, i));
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }
    for (i = 0; i < parray_count(overruns); ++i) {
        rc = emit_runway_ext(sc, fm, *(const size_t *)parray_get(overruns, i));
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }
    for (i = 0; i < parray_count(applights); ++i) {
        rc = emit_approach_lights(sc, fm, *(const size_t *)parray_get(applights, i));
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }
    for (i = 0; i < parray_count(vasis); ++i) {
        rc = emit_vasi(sc, fm, *(const size_t *)parray_get(vasis, i));
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }

    rc = emit_matching_ils(sc, fm, prim_ils);
    if (rc != BGL_OK) {
        goto cleanup;
    }
    if (sec_ils != prim_ils) {
        rc = emit_matching_ils(sc, fm, sec_ils);
        if (rc != BGL_OK) {
            goto cleanup;
        }
    }

    if (sc->cb.on_runway_end != NULL) {
        if (sc->cb.on_runway_end(&rwy, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }

cleanup:
    parray_kill(thresholds, free_size_ptr, NULL);
    parray_kill(blastpads,  free_size_ptr, NULL);
    parray_kill(overruns,   free_size_ptr, NULL);
    parray_kill(applights,  free_size_ptr, NULL);
    parray_kill(vasis,      free_size_ptr, NULL);
    return rc;
}

/* =========================================================================
 * DeleteAirport (0x0033), Com (0x0012), Start (0x0011), Helipad (0x0026)
 * ========================================================================= */

static int decode_delete_airport(bgl_scanner *sc, dg_filemap *fm,
                                 size_t offset, size_t rec_len, int is_fsx)
{
    bgl_delete_airport del;
    dg_u8              rwy_cnt = 0;
    dg_u8              start_cnt = 0;
    dg_u8              freq_cnt = 0;
    dg_u8              pad = 0;
    bgl_delete_runway *rwys = NULL;
    bgl_delete_start  *starts = NULL;
    bgl_delete_freq   *freqs = NULL;
    size_t             rec_end = offset + rec_len;
    size_t             pos;
    size_t             i;
    int                rc = BGL_OK;

    if (rec_len < 8U || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    memset(&del, 0, sizeof(del));
    del.file_offset = offset;
    del.is_fsx      = is_fsx;

    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &del.flags) != 0) {
        return BGL_OK;
    }

    if (rec_len >= 12U) {
        if (dg_mget1(fm, &rwy_cnt) != 0 ||
            dg_mget1(fm, &start_cnt) != 0 ||
            dg_mget1(fm, &freq_cnt) != 0 ||
            dg_mget1(fm, &pad) != 0) {
            return BGL_OK;
        }
        (void)pad;
        pos = offset + 12U;

        if (rwy_cnt > 0U && pos + ((size_t)rwy_cnt * 4U) <= rec_end) {
            rwys = (bgl_delete_runway *)calloc((size_t)rwy_cnt, sizeof(*rwys));
            if (rwys == NULL) {
                rc = BGL_ERR_NOMEM;
                goto cleanup;
            }
            for (i = 0; i < (size_t)rwy_cnt; ++i) {
                dg_u8 surf;
                dg_u8 snum;
                dg_u8 enum_v;
                dg_u8 desig;
                if (dg_mget1(fm, &surf) != 0 || dg_mget1(fm, &snum) != 0 ||
                    dg_mget1(fm, &enum_v) != 0 || dg_mget1(fm, &desig) != 0) {
                    break;
                }
                (void)enum_v;
                rwys[del.runway_count].surface    = surf;
                rwys[del.runway_count].number     = snum;
                rwys[del.runway_count].designator = (dg_u8)((desig >> 4) & 0x0FU);
                ++del.runway_count;
            }
            pos += (size_t)rwy_cnt * 4U;
        }

        if (start_cnt > 0U && pos + ((size_t)start_cnt * 4U) <= rec_end) {
            starts = (bgl_delete_start *)calloc((size_t)start_cnt, sizeof(*starts));
            if (starts == NULL) {
                rc = BGL_ERR_NOMEM;
                goto cleanup;
            }
            for (i = 0; i < (size_t)start_cnt; ++i) {
                dg_u8 num;
                dg_u8 desig;
                dg_u8 stype;
                dg_u8 spad;
                if (dg_mget1(fm, &num) != 0 || dg_mget1(fm, &desig) != 0 ||
                    dg_mget1(fm, &stype) != 0 || dg_mget1(fm, &spad) != 0) {
                    break;
                }
                (void)spad;
                starts[del.start_count].number     = num;
                starts[del.start_count].designator = desig;
                starts[del.start_count].start_type = stype;
                ++del.start_count;
            }
            pos += (size_t)start_cnt * 4U;
        }

        if (freq_cnt > 0U && pos + ((size_t)freq_cnt * 4U) <= rec_end) {
            freqs = (bgl_delete_freq *)calloc((size_t)freq_cnt, sizeof(*freqs));
            if (freqs == NULL) {
                rc = BGL_ERR_NOMEM;
                goto cleanup;
            }
            for (i = 0; i < (size_t)freq_cnt; ++i) {
                dg_u32 packed;
                if (dg_mget4(fm, &packed) != 0) {
                    break;
                }
                freqs[del.freq_count].com_type = (dg_u8)((packed >> 28) & 0x0FU);
                freqs[del.freq_count].freq_mhz = (double)(packed & 0x0FFFFFFFUL) / 1000000.0;
                ++del.freq_count;
            }
        }
    }

    del.runways = rwys;
    del.starts  = starts;
    del.freqs   = freqs;

    if (sc->cb.on_delete_airport != NULL) {
        if (sc->cb.on_delete_airport(&del, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }

cleanup:
    free(rwys);
    free(starts);
    free(freqs);
    return rc;
}

static int decode_com(bgl_scanner *sc, dg_filemap *fm,
                      size_t offset, size_t rec_len)
{
    bgl_com com;
    dg_u16  raw_type;
    long    freq_raw;

    if (rec_len < 12U || offset + rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &raw_type) != 0 ||
        bgl_mget_s32(fm, &freq_raw) != 0) {
        return BGL_OK;
    }

    com.file_offset = offset;
    /* P3Dv5 sets high byte (0x07) as COM flags; low byte is always the type */
    com.com_type    = (dg_u16)(raw_type & 0x00FFU);
    com.flags       = (dg_u8)((raw_type >> 8) & 0xFFU);
    com.freq_mhz    = (double)freq_raw / 1000000.0;
    sbuf_clear(sc->tmp_name);
    if (rec_len > 12U) {
        bgl_read_fixed_sbuf(fm, rec_len - 12U, sc->tmp_name);
    }
    com.name = sc->tmp_name;

    if (sc->cb.on_com != NULL) {
        if (sc->cb.on_com(&com, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_start(bgl_scanner *sc, dg_filemap *fm,
                        size_t offset, size_t rec_len)
{
    bgl_start st;
    dg_u8     b_num;
    dg_u8     b_flags;
    long      lon_raw;
    long      lat_raw;
    long      alt_raw;
    float     hdg_f;

    if (rec_len < 24U || offset + rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget1(fm, &b_num) != 0 ||
        dg_mget1(fm, &b_flags) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        bgl_mget_s32(fm, &alt_raw) != 0 ||
        dg_mgetfloat(fm, &hdg_f) != 0) {
        return BGL_OK;
    }

    st.file_offset = offset;
    st.number      = b_num;
    st.start_type  = (dg_u8)((b_flags >> 4) & 0x0FU);
    st.designator  = (dg_u8)(b_flags & 0x0FU);
    st.lon         = bgl_fslon_to_deg(lon_raw);
    st.lat         = bgl_fslat_to_deg(lat_raw);
    st.alt_m       = (double)alt_raw / 1000.0;
    st.heading     = (double)hdg_f;

    if (sc->cb.on_start != NULL) {
        if (sc->cb.on_start(&st, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_helipad(bgl_scanner *sc, dg_filemap *fm,
                          size_t offset, size_t rec_len)
{
    bgl_helipad heli;
    dg_u8       flags;
    dg_u32      rgba_pad;
    long        lon_raw;
    long        lat_raw;
    long        alt_raw;
    float       len_f;
    float       wid_f;
    float       hdg_f;

    if (rec_len < 36U || offset + rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget1(fm, &heli.surface) != 0 ||
        dg_mget1(fm, &flags) != 0 ||
        dg_mget4(fm, &rgba_pad) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        bgl_mget_s32(fm, &alt_raw) != 0 ||
        dg_mgetfloat(fm, &len_f) != 0 ||
        dg_mgetfloat(fm, &wid_f) != 0 ||
        dg_mgetfloat(fm, &hdg_f) != 0) {
        return BGL_OK;
    }
    (void)rgba_pad;

    heli.file_offset = offset;
    heli.closed      = (flags & BGL_HELI_CLOSED) ? 1 : 0;
    heli.transparent = (flags & BGL_HELI_TRANSPARENT) ? 1 : 0;
    heli.heli_type   = (dg_u8)(flags & BGL_HELI_TYPE_MASK);
    heli.lon         = bgl_fslon_to_deg(lon_raw);
    heli.lat         = bgl_fslat_to_deg(lat_raw);
    heli.alt_m       = (double)alt_raw / 1000.0;
    heli.length_m    = (double)len_f;
    heli.width_m     = (double)wid_f;
    heli.heading     = (double)hdg_f;

    if (sc->cb.on_helipad != NULL) {
        if (sc->cb.on_helipad(&heli, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * Aprons (0x0037 + paired 0x0030) & ApronEdgeLights (0x0031)
 * ========================================================================= */

static int decode_apron(bgl_scanner *sc, dg_filemap *fm,
                        dg_u16 rec_id, size_t offset, size_t rec_len,
                        size_t apt_end, size_t *out_extra_skip)
{
    bgl_apron   apron;
    dg_u8       surf;
    dg_u16      vcnt;
    dg_u8       draw_flags = BGL_APRON_DRAW_SURFACE | BGL_APRON_DRAW_DETAIL;
    size_t      vtx_off;
    int         is_p3dv5 = (rec_id == BGL_REC_APRON_P3DV5) ? 1 : 0;
    int         is_fs20  = (rec_id == BGL_REC_APRON_FS20) ? 1 : 0;
    int         is_fs24  = (rec_id == BGL_REC_APRON_FS24) ? 1 : 0;
    int         is_msfs  = (is_fs20 || is_fs24) ? 1 : 0;
    bgl_latlon *verts = NULL;
    size_t      parsed = 0;
    size_t      i;
    int         rc = BGL_OK;

    *out_extra_skip = 0U;
    memset(&apron, 0, sizeof(apron));

    if (is_msfs) {
        size_t vcnt_off = is_fs24 ? 48U : 44U;
        if (rec_len < vcnt_off + 4U || offset + rec_len > apt_end) {
            return BGL_OK;
        }
        bgl_note_sim(sc, is_fs24 ? BGL_SIM_MSFS2024 : BGL_SIM_MSFS2020);
        if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
            dg_mget1(fm, &draw_flags) != 0 ||
            dg_mget1(fm, &surf) != 0 ||
            dg_mseek(fm, (dg_s64)(offset + 12U), SEEK_SET) != 0 ||
            bgl_guid_read(fm, &apron.material_set) != 0 ||
            dg_mseek(fm, (dg_s64)(offset + vcnt_off), SEEK_SET) != 0 ||
            dg_mget2(fm, &vcnt) != 0) {
            return BGL_OK;
        }
        if (surf > 0x18U) {
            surf = 0x18U;
        }
        if (!bgl_guid_is_nil(&apron.material_set)) {
            apron.has_material_set = 1;
        }
        vtx_off = offset + vcnt_off + 4U;
    } else if (is_p3dv5) {
        dg_u8 pad_flags;
        long  alt_raw;

        if (rec_len < 30U || offset + rec_len > apt_end) {
            return BGL_OK;
        }
        bgl_note_sim(sc, BGL_SIM_P3DV5);
        if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
            dg_mget1(fm, &surf) != 0 ||
            dg_mget1(fm, &pad_flags) != 0 ||
            bgl_guid_read(fm, &apron.material_set) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            dg_mget2(fm, &vcnt) != 0) {
            return BGL_OK;
        }
        (void)pad_flags;
        apron.has_alt = 1;
        apron.alt_m   = (double)alt_raw / 1000.0;
        if (!bgl_guid_is_nil(&apron.material_set)) {
            apron.has_material_set = 1;
        }
        vtx_off = offset + 30U;
    } else {
        if (rec_len < 9U || offset + rec_len > apt_end) {
            return BGL_OK;
        }
        if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
            dg_mget1(fm, &surf) != 0 ||
            dg_mget2(fm, &vcnt) != 0) {
            return BGL_OK;
        }
        vtx_off = offset + 9U;
    }

    /* Check paired detail chunk immediately following:
     * 0x0030 (FS9/FSX), 0x0041 (P3Dv4), or 0x00B0 (P3Dv5) */
    if (!is_msfs && offset + rec_len + 8U <= apt_end) {
        dg_u16 next_id;
        dg_u32 next_len;
        if (dg_mseek(fm, (dg_s64)(offset + rec_len), SEEK_SET) == 0 &&
            dg_mget2(fm, &next_id) == 0 &&
            dg_mget4(fm, &next_len) == 0 &&
            (next_id == BGL_REC_APRON_DETAIL ||
             next_id == BGL_REC_APRON_DETAIL_P3DV4 ||
             next_id == BGL_REC_APRON_DETAIL_P3DV5) &&
            next_len >= 8U &&
            offset + rec_len + (size_t)next_len <= apt_end) {
            dg_u8 dummy;
            if (dg_mget1(fm, &dummy) == 0 && dg_mget1(fm, &draw_flags) == 0) {
                (void)dummy;
                if (next_id == BGL_REC_APRON_DETAIL_P3DV4) {
                    bgl_note_sim(sc, BGL_SIM_P3DV4);
                } else if (next_id == BGL_REC_APRON_DETAIL_P3DV5) {
                    bgl_note_sim(sc, BGL_SIM_P3DV5);
                }
                if ((next_id == BGL_REC_APRON_DETAIL_P3DV4 ||
                     next_id == BGL_REC_APRON_DETAIL_P3DV5) &&
                    !apron.has_material_set && next_len >= 24U) {
                    bgl_guid mat;
                    if (bgl_guid_read(fm, &mat) == 0 && !bgl_guid_is_nil(&mat)) {
                        apron.material_set     = mat;
                        apron.has_material_set = 1;
                    }
                }
                *out_extra_skip = (size_t)next_len;
            }
        }
    }

    if (vcnt > 0U && vtx_off + ((size_t)vcnt * 8U) <= offset + rec_len) {
        verts = (bgl_latlon *)malloc((size_t)vcnt * sizeof(*verts));
        if (verts == NULL) {
            return BGL_ERR_NOMEM;
        }
        if (dg_mseek(fm, (dg_s64)vtx_off, SEEK_SET) == 0) {
            for (i = 0; i < (size_t)vcnt; ++i) {
                long vlon;
                long vlat;
                if (bgl_mget_s32(fm, &vlon) != 0 || bgl_mget_s32(fm, &vlat) != 0) {
                    break;
                }
                verts[parsed].lon = bgl_fslon_to_deg(vlon);
                verts[parsed].lat = bgl_fslat_to_deg(vlat);
                ++parsed;
            }
        }
    }

    apron.file_offset  = offset;
    apron.surface      = surf;
    apron.draw_surface = (draw_flags & BGL_APRON_DRAW_SURFACE) ? 1 : 0;
    apron.draw_detail  = (draw_flags & BGL_APRON_DRAW_DETAIL) ? 1 : 0;
    apron.vertices     = verts;
    apron.vertex_count = parsed;

    if (sc->cb.on_apron != NULL) {
        if (sc->cb.on_apron(&apron, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }
    free(verts);
    return rc;
}

static int decode_apron_edge_lights(bgl_scanner *sc, dg_filemap *fm,
                                    size_t offset, size_t rec_len)
{
    dg_u16                unk1;
    dg_u16                vcnt;
    dg_u16                ecnt;
    size_t                rec_end = offset + rec_len;
    bgl_latlon           *raw_verts = NULL;
    bgl_latlon           *chain_pool = NULL;
    bgl_edge_light_chain *chains = NULL;
    size_t                chain_count = 0;
    size_t                pool_used = 0;
    size_t                i;
    int                   rc = BGL_OK;

    if (rec_len < 24U || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &unk1) != 0 ||
        dg_mget2(fm, &vcnt) != 0 ||
        dg_mget2(fm, &ecnt) != 0) {
        return BGL_OK;
    }
    (void)unk1;

    if (vcnt == 0U || ecnt == 0U ||
        offset + 24U + ((size_t)vcnt * 8U) + ((size_t)ecnt * 8U) > rec_end) {
        return BGL_OK;
    }

    raw_verts  = (bgl_latlon *)malloc((size_t)vcnt * sizeof(*raw_verts));
    chain_pool = (bgl_latlon *)malloc(((size_t)ecnt * 2U) * sizeof(*chain_pool));
    chains     = (bgl_edge_light_chain *)calloc((size_t)ecnt, sizeof(*chains));
    if (raw_verts == NULL || chain_pool == NULL || chains == NULL) {
        rc = BGL_ERR_NOMEM;
        goto cleanup;
    }

    if (dg_mseek(fm, (dg_s64)(offset + 24U), SEEK_SET) != 0) {
        goto cleanup;
    }
    for (i = 0; i < (size_t)vcnt; ++i) {
        long vlon;
        long vlat;
        if (bgl_mget_s32(fm, &vlon) != 0 || bgl_mget_s32(fm, &vlat) != 0) {
            goto cleanup;
        }
        raw_verts[i].lon = bgl_fslon_to_deg(vlon);
        raw_verts[i].lat = bgl_fslat_to_deg(vlat);
    }

    {
        dg_u16 last_end = 0xFFFFU;
        for (i = 0; i < (size_t)ecnt; ++i) {
            float  spacing;
            dg_u16 sidx;
            dg_u16 eidx;

            if (dg_mgetfloat(fm, &spacing) != 0 ||
                dg_mget2(fm, &sidx) != 0 ||
                dg_mget2(fm, &eidx) != 0) {
                break;
            }
            (void)spacing;
            if (sidx >= vcnt || eidx >= vcnt) {
                continue;
            }

            if (chain_count == 0 || sidx != last_end) {
                chains[chain_count].vertices     = &chain_pool[pool_used];
                chains[chain_count].vertex_count = 0;
                chain_pool[pool_used++]          = raw_verts[sidx];
                ++chains[chain_count].vertex_count;
                ++chain_count;
            }
            chain_pool[pool_used++] = raw_verts[eidx];
            ++chains[chain_count - 1].vertex_count;
            last_end = eidx;
        }
    }

    if (chain_count > 0 && sc->cb.on_apron_edge_lights != NULL) {
        bgl_apron_edge_lights ael;
        ael.file_offset = offset;
        ael.chains      = chains;
        ael.chain_count = chain_count;
        if (sc->cb.on_apron_edge_lights(&ael, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }

cleanup:
    free(raw_verts);
    free(chain_pool);
    free(chains);
    return rc;
}

/* =========================================================================
 * TaxiwayPoint (0x001A), TaxiwayParking (0x001B/0x003D), TaxiName (0x001D),
 * TaxiwayPath (0x001C)
 * ========================================================================= */

static int decode_taxiway_points(bgl_scanner *sc, dg_filemap *fm,
                                 dg_u16 rec_id, size_t offset, size_t rec_len)
{
    size_t pos = offset + 8U;
    size_t end = offset + rec_len;
    int    is_p3dv5 = (rec_id == BGL_REC_TAXIWAY_POINT_P3DV5) ? 1 : 0;
    size_t stride = is_p3dv5 ? 16U : 12U;
    dg_u32 idx = 0;

    if (rec_len < 8U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (is_p3dv5) {
        bgl_note_sim(sc, BGL_SIM_P3DV5);
    }

    while (pos + stride <= end) {
        bgl_taxiway_point pt;
        dg_u16            unk1;
        long              lon_raw;
        long              lat_raw;
        long              alt_raw = 0;

        memset(&pt, 0, sizeof(pt));
        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget1(fm, &pt.point_type) != 0 ||
            dg_mget1(fm, &pt.orientation) != 0 ||
            dg_mget2(fm, &unk1) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0) {
            break;
        }
        (void)unk1;

        if (is_p3dv5) {
            if (bgl_mget_s32(fm, &alt_raw) != 0) {
                break;
            }
            pt.has_alt = 1;
            pt.alt_m   = (double)alt_raw / 1000.0;
        }

        pt.index = idx++;
        pt.lon   = bgl_fslon_to_deg(lon_raw);
        pt.lat   = bgl_fslat_to_deg(lat_raw);

        if (sc->cb.on_taxiway_point != NULL) {
            if (sc->cb.on_taxiway_point(&pt, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
        pos += stride;
    }
    return BGL_OK;
}

static int decode_taxiway_parkings(bgl_scanner *sc, dg_filemap *fm,
                                   dg_u16 rec_id, size_t offset, size_t rec_len)
{
    dg_u16 count;
    size_t pos = offset + 8U;
    size_t end = offset + rec_len;
    int    is_p3dv5 = (rec_id == BGL_REC_TAXIWAY_PARK_P3DV5) ? 1 : 0;
    int    is_msfs  = (rec_id == BGL_REC_TAXIWAY_PARK_MSFS) ? 1 : 0;
    int    is_fsx   = (rec_id == BGL_REC_TAXIWAY_PARKING_FSX || is_p3dv5 || is_msfs) ? 1 : 0;
    size_t min_sz   = is_msfs ? 56U : (is_p3dv5 ? 40U : (is_fsx ? 36U : 20U));
    dg_u32 idx = 0;

    if (rec_len < 8U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (is_msfs) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
    } else if (is_p3dv5) {
        bgl_note_sim(sc, BGL_SIM_P3DV5);
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &count) != 0 || count == 0U) {
        return BGL_OK;
    }

    while (pos + min_sz <= end) {
        bgl_taxiway_parking pk;
        dg_u8               pb_name;
        dg_u16              num_type;
        dg_u8               code_cnt;
        float               rad_f;
        float               hdg_f;
        long                lon_raw;
        long                lat_raw;
        long                alt_raw = 0;
        dg_u8               c;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget1(fm, &pb_name) != 0 ||
            dg_mget2(fm, &num_type) != 0 ||
            dg_mget1(fm, &code_cnt) != 0 ||
            dg_mgetfloat(fm, &rad_f) != 0 ||
            dg_mgetfloat(fm, &hdg_f) != 0) {
            break;
        }

        memset(&pk, 0, sizeof(pk));
        pk.is_fsx = is_fsx;

        if (is_fsx) {
            int t;
            for (t = 0; t < 4; ++t) {
                float tf = 0.0f;
                if (dg_mgetfloat(fm, &tf) != 0) {
                    return BGL_OK;
                }
                pk.tee_offset[t] = (double)tf;
            }
        }

        if (bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0) {
            break;
        }
        if (is_p3dv5) {
            if (bgl_mget_s32(fm, &alt_raw) != 0) {
                break;
            }
            pk.has_alt = 1;
            pk.alt_m   = (double)alt_raw / 1000.0;
        } else if (is_msfs) {
            if (dg_mskip(fm, 20U) != 0) {
                break;
            }
        }

        pk.index     = idx++;
        pk.pushback  = (dg_u8)((pb_name & BGL_PARK_PUSHBACK_MASK) >> 6);
        pk.park_name = (dg_u8)(pb_name & BGL_PARK_NAME_MASK);
        pk.park_type = (dg_u8)(num_type & BGL_PARK_TYPE_MASK);
        pk.number    = (dg_u16)(num_type >> 4);
        pk.radius_m  = (double)rad_f;
        pk.heading   = (double)hdg_f;
        pk.lon       = bgl_fslon_to_deg(lon_raw);
        pk.lat       = bgl_fslat_to_deg(lat_raw);

        sbuf_clear(sc->tmp_extra);
        for (c = 0; c < code_cnt; ++c) {
            char code4[5];
            if (dg_mread_exact(fm, code4, 4) != 0) {
                break;
            }
            code4[4] = '\0';
            if (code4[0] != '\0') {
                if (!sbuf_is_empty(sc->tmp_extra)) {
                    sbuf_append_char(sc->tmp_extra, ',');
                }
                sbuf_append_cstr(sc->tmp_extra, code4);
            }
        }
        pk.airline_codes = sc->tmp_extra;
        pos = dg_mtell(fm);

        if (sc->cb.on_taxiway_parking != NULL) {
            if (sc->cb.on_taxiway_parking(&pk, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }

    return BGL_OK;
}

static int decode_taxi_names(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t rec_len)
{
    dg_u16 count;
    dg_u16 i;
    size_t pos = offset + 8U;
    size_t end = offset + rec_len;

    if (rec_len < 8U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &count) != 0) {
        return BGL_OK;
    }

    for (i = 0; i < count && pos + 8U <= end; ++i, pos += 8U) {
        bgl_taxi_name tn;
        tn.index = (dg_u32)i;
        if (dg_mread_exact(fm, tn.name, 8) != 0) {
            break;
        }
        tn.name[8] = '\0';

        if (sc->cb.on_taxi_name != NULL) {
            if (sc->cb.on_taxi_name(&tn, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }
    return BGL_OK;
}

static int decode_taxiway_paths(bgl_scanner *sc, dg_filemap *fm,
                                dg_u16 rec_id, size_t offset, size_t rec_len)
{
    dg_u16 count;
    dg_u16 i;
    size_t pos = offset + 8U;
    size_t end = offset + rec_len;
    int    is_p3dv4 = (rec_id == BGL_REC_TAXIWAY_PATH_P3DV4) ? 1 : 0;
    int    is_p3dv5 = (rec_id == BGL_REC_TAXIWAY_PATH_P3DV5) ? 1 : 0;
    int    is_msfs  = (rec_id == BGL_REC_TAXIWAY_PATH_MSFS) ? 1 : 0;
    size_t stride   = is_msfs ? 48U : (is_p3dv5 ? 40U : (is_p3dv4 ? 36U : 20U));

    if (rec_len < 8U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (is_msfs) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
    } else if (is_p3dv5) {
        bgl_note_sim(sc, BGL_SIM_P3DV5);
    } else if (is_p3dv4) {
        bgl_note_sim(sc, BGL_SIM_P3DV4);
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &count) != 0) {
        return BGL_OK;
    }

    for (i = 0; i < count && pos + stride <= end; ++i, pos += stride) {
        bgl_taxiway_path tp;
        dg_u16           start_raw;
        dg_u16           end_raw;
        dg_u8            draw_flags;
        dg_u8            num_raw;
        dg_u8            ctr_flags;
        dg_u8            surf;
        float            wid_f;
        long             weight;
        long             unk;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &start_raw) != 0 ||
            dg_mget2(fm, &end_raw) != 0 ||
            dg_mget1(fm, &draw_flags) != 0 ||
            dg_mget1(fm, &num_raw) != 0 ||
            dg_mget1(fm, &ctr_flags) != 0 ||
            dg_mget1(fm, &surf) != 0 ||
            dg_mgetfloat(fm, &wid_f) != 0 ||
            bgl_mget_s32(fm, &weight) != 0 ||
            bgl_mget_s32(fm, &unk) != 0) {
            break;
        }
        (void)unk;

        memset(&tp, 0, sizeof(tp));
        tp.start_idx      = start_raw;
        tp.end_idx        = (dg_u16)(end_raw & 0x0FFFU);
        tp.designator     = (dg_u8)((end_raw >> 12) & 0x0FU);
        tp.draw_surface   = (draw_flags & BGL_TPATH_DRAW_SURFACE) ? 1 : 0;
        tp.draw_detail    = (draw_flags & BGL_TPATH_DRAW_DETAIL) ? 1 : 0;
        tp.path_type      = (dg_u8)(draw_flags & BGL_TPATH_TYPE_MASK);
        tp.number_or_name = (dg_u16)num_raw;
        tp.surface        = (surf > 0x18U) ? 0x18U : surf;
        tp.width_m        = (double)wid_f;
        tp.weight_limit   = weight;

        if (is_msfs) {
            dg_u16 end_msfs = 0;
            if (dg_mseek(fm, (dg_s64)(pos + 24U), SEEK_SET) == 0 &&
                bgl_guid_read(fm, &tp.material_set) == 0 &&
                !bgl_guid_is_nil(&tp.material_set)) {
                tp.has_material_set = 1;
            }
            if (dg_mseek(fm, (dg_s64)(pos + 46U), SEEK_SET) == 0 &&
                dg_mget2(fm, &end_msfs) == 0) {
                tp.end_idx = end_msfs;
            }
        } else if (is_p3dv4 || is_p3dv5) {
            if (bgl_guid_read(fm, &tp.material_set) == 0 &&
                !bgl_guid_is_nil(&tp.material_set)) {
                tp.has_material_set = 1;
            }
        }
        if (is_p3dv5) {
            dg_u16 p3d_flags = 0;
            dg_u16 name16    = 0;
            if (dg_mget2(fm, &p3d_flags) == 0 &&
                dg_mget2(fm, &name16) == 0) {
                (void)p3d_flags;
                if (name16 != 0U) {
                    tp.number_or_name = name16;
                }
            }
        }

        tp.center_line         = (ctr_flags & BGL_TPATH_CENTERLINE) ? 1 : 0;
        tp.center_line_lighted = (ctr_flags & BGL_TPATH_CENTERLINE_LIGHT) ? 1 : 0;
        tp.left_edge_lighted   = (ctr_flags & BGL_TPATH_LEFT_LIGHTED) ? 1 : 0;
        tp.right_edge_lighted  = (ctr_flags & BGL_TPATH_RIGHT_LIGHTED) ? 1 : 0;

        /* Fixed 2007 bug: check SOLID_DASHED (both bits) BEFORE SOLID or DASHED */
        if ((ctr_flags & BGL_TPATH_LEFT_SOLID_DASH) == BGL_TPATH_LEFT_SOLID_DASH) {
            tp.left_edge = 3U;
        } else if (ctr_flags & BGL_TPATH_LEFT_SOLID) {
            tp.left_edge = 1U;
        } else if (ctr_flags & BGL_TPATH_LEFT_DASHED) {
            tp.left_edge = 2U;
        } else {
            tp.left_edge = 0U;
        }

        if ((ctr_flags & BGL_TPATH_RIGHT_SOLID_DASH) == BGL_TPATH_RIGHT_SOLID_DASH) {
            tp.right_edge = 3U;
        } else if (ctr_flags & BGL_TPATH_RIGHT_SOLID) {
            tp.right_edge = 1U;
        } else if (ctr_flags & BGL_TPATH_RIGHT_DASHED) {
            tp.right_edge = 2U;
        } else {
            tp.right_edge = 0U;
        }

        if (sc->cb.on_taxiway_path != NULL) {
            if (sc->cb.on_taxiway_path(&tp, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * MSFS Airport-Embedded PaintedLine (0x00CF) & TaxiwaySign (0x00D9)
 * ========================================================================= */

static int decode_painted_line(bgl_scanner *sc, dg_filemap *fm,
                               size_t offset, size_t rec_len)
{
    dg_u16           vcnt;
    size_t           rec_end = offset + rec_len;
    bgl_latlon      *verts = NULL;
    size_t           parsed = 0;
    size_t           i;
    bgl_painted_line line;
    int              rc = BGL_OK;

    if (rec_len < 28U || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    bgl_note_sim(sc, BGL_SIM_MSFS2020);
    if (dg_mseek(fm, (dg_s64)(offset + 8U), SEEK_SET) != 0 ||
        dg_mget2(fm, &vcnt) != 0) {
        return BGL_OK;
    }

    if (vcnt > 0U && offset + 28U + ((size_t)vcnt * 8U) <= rec_end) {
        verts = (bgl_latlon *)malloc((size_t)vcnt * sizeof(*verts));
        if (verts == NULL) {
            return BGL_ERR_NOMEM;
        }
        if (dg_mseek(fm, (dg_s64)(offset + 28U), SEEK_SET) == 0) {
            for (i = 0; i < (size_t)vcnt; ++i) {
                long vlon;
                long vlat;
                if (bgl_mget_s32(fm, &vlon) != 0 || bgl_mget_s32(fm, &vlat) != 0) {
                    break;
                }
                verts[parsed].lon = bgl_fslon_to_deg(vlon);
                verts[parsed].lat = bgl_fslat_to_deg(vlat);
                ++parsed;
            }
        }
    }

    line.file_offset  = offset;
    line.vertices     = verts;
    line.vertex_count = parsed;

    if (sc->cb.on_painted_line != NULL) {
        if (sc->cb.on_painted_line(&line, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }
    free(verts);
    return rc;
}

static int decode_taxisign_msfs(bgl_scanner *sc, dg_filemap *fm,
                                size_t offset, size_t rec_len)
{
    long             lon_raw;
    long             lat_raw;
    float            hdg_f;
    dg_u8            sz_code;
    dg_u8            just;
    size_t           rec_end = offset + rec_len;
    bgl_taxiway_sign ts;

    if (rec_len < 23U || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    bgl_note_sim(sc, BGL_SIM_MSFS2020);
    if (dg_mseek(fm, (dg_s64)(offset + 8U), SEEK_SET) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0 ||
        dg_mgetfloat(fm, &hdg_f) != 0 ||
        dg_mget1(fm, &sz_code) != 0 ||
        dg_mget1(fm, &just) != 0) {
        return BGL_OK;
    }

    sbuf_clear(sc->tmp_name);
    bgl_read_bounded_cstr(fm, rec_end, sc->tmp_name);

    memset(&ts, 0, sizeof(ts));
    ts.file_offset   = offset;
    ts.lon           = bgl_fslon_to_deg(lon_raw);
    ts.lat           = bgl_fslat_to_deg(lat_raw);
    ts.heading       = (double)hdg_f;
    ts.size_code     = sz_code;
    ts.justification = just;
    ts.label         = sc->tmp_name;

    if (sc->cb.on_taxiway_sign != NULL) {
        if (sc->cb.on_taxiway_sign(&ts, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * Approaches (0x0024/0x00FA), Transitions (0x002C/0x00F3), & Legs
 * ========================================================================= */

static int read_legs_array(dg_filemap *fm, size_t offset, size_t rec_len,
                           size_t stride, bgl_leg **out_legs, size_t *out_count)
{
    dg_u16   count;
    size_t   pos = offset + 8U;
    size_t   end = offset + rec_len;
    bgl_leg *legs;
    size_t   parsed = 0;
    dg_u16   i;

    *out_legs  = NULL;
    *out_count = 0;

    if (stride < 44U || rec_len < 8U || end > dg_msize(fm) ||
        dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &count) != 0 || count == 0U) {
        return BGL_OK;
    }

    legs = (bgl_leg *)calloc((size_t)count, sizeof(*legs));
    if (legs == NULL) {
        return BGL_ERR_NOMEM;
    }

    for (i = 0; i < count && pos + stride <= end; ++i, pos += stride) {
        bgl_leg *lg = &legs[parsed];
        dg_u32   fix_id;
        dg_u32   fix_reg;
        dg_u32   rec_id;
        dg_u32   rec_reg;
        float    theta;
        float    rho;
        float    course;
        float    dist;
        float    alt1;
        float    alt2;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget1(fm, &lg->leg_type) != 0 ||
            dg_mget1(fm, &lg->alt_descriptor) != 0 ||
            dg_mget1(fm, &lg->turn_direction) != 0 ||
            dg_mget1(fm, &lg->flags) != 0 ||
            dg_mget4(fm, &fix_id) != 0 ||
            dg_mget4(fm, &fix_reg) != 0 ||
            dg_mget4(fm, &rec_id) != 0 ||
            dg_mget4(fm, &rec_reg) != 0 ||
            dg_mgetfloat(fm, &theta) != 0 ||
            dg_mgetfloat(fm, &rho) != 0 ||
            dg_mgetfloat(fm, &course) != 0 ||
            dg_mgetfloat(fm, &dist) != 0 ||
            dg_mgetfloat(fm, &alt1) != 0 ||
            dg_mgetfloat(fm, &alt2) != 0) {
            break;
        }

        lg->fix_type = (dg_u8)(fix_id & 0x0FU);
        bgl_decode_icao(fix_id, lg->fix_ident, sizeof(lg->fix_ident));
        bgl_decode_region(fix_reg, lg->fix_region, sizeof(lg->fix_region));

        lg->rec_type = (dg_u8)(rec_id & 0x0FU);
        if ((rec_id & ~0x0FU) != 0U) {
            bgl_decode_icao(rec_id, lg->rec_ident, sizeof(lg->rec_ident));
        }
        bgl_decode_region(rec_reg, lg->rec_region, sizeof(lg->rec_region));

        lg->theta        = (double)theta;
        lg->rho          = (double)rho;
        lg->course       = (double)course;
        lg->time_or_dist = (double)dist;
        lg->altitude1_m  = (double)alt1;
        lg->altitude2_m  = (double)alt2;
        ++parsed;
    }

    *out_legs  = legs;
    *out_count = parsed;
    return BGL_OK;
}

static int decode_transition(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t rec_len)
{
    bgl_transition trans;
    dg_u8          leg_cnt;
    dg_u32         id_raw;
    dg_u32         reg_raw;
    float          alt_f;
    size_t         sub_pos;
    size_t         rec_end = offset + rec_len;
    bgl_leg       *legs = NULL;
    size_t         nlegs = 0;
    int            rc = BGL_OK;

    if (rec_len < 20U || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    memset(&trans, 0, sizeof(trans));

    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget1(fm, &trans.trans_type) != 0 ||
        dg_mget1(fm, &leg_cnt) != 0 ||
        dg_mget4(fm, &id_raw) != 0 ||
        dg_mget4(fm, &reg_raw) != 0 ||
        dg_mgetfloat(fm, &alt_f) != 0) {
        return BGL_OK;
    }
    (void)leg_cnt;

    trans.fix_type   = (dg_u8)(id_raw & 0x0FU);
    trans.altitude_m = (double)alt_f;
    bgl_decode_icao(id_raw, trans.fix_ident, sizeof(trans.fix_ident));
    bgl_decode_region(reg_raw, trans.fix_region, sizeof(trans.fix_region));

    sub_pos = offset + 20U;
    if (trans.trans_type == BGL_TRANS_TYPE_DME && rec_len >= 36U) {
        dg_u32 dme_id;
        dg_u32 dme_reg;
        dg_u32 radial;
        float  dme_dist;
        if (dg_mget4(fm, &dme_id) == 0 &&
            dg_mget4(fm, &dme_reg) == 0 &&
            dg_mget4(fm, &radial) == 0 &&
            dg_mgetfloat(fm, &dme_dist) == 0) {
            trans.dme_arc.present    = 1;
            trans.dme_arc.radial     = radial;
            trans.dme_arc.distance_m = (double)dme_dist;
            bgl_decode_icao(dme_id, trans.dme_arc.dme_ident, sizeof(trans.dme_arc.dme_ident));
            bgl_decode_region(dme_reg, trans.dme_arc.dme_region, sizeof(trans.dme_arc.dme_region));
        }
        sub_pos = offset + 36U;
    }

    while (sub_pos + 6U <= rec_end) {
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
        if ((sub_id == BGL_REC_TRANSITION_LEGS ||
             sub_id == BGL_REC_TRANS_LEGS_MSFS) && legs == NULL) {
            size_t lstride = (sub_id == BGL_REC_TRANS_LEGS_MSFS) ? 72U : 44U;
            rc = read_legs_array(fm, sub_pos, (size_t)sub_len, lstride, &legs, &nlegs);
            if (rc != BGL_OK) {
                return rc;
            }
        }
        sub_pos += (size_t)sub_len;
    }

    trans.legs      = legs;
    trans.leg_count = nlegs;
    if (sc->cb.on_transition != NULL) {
        if (sc->cb.on_transition(&trans, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }
    free(legs);
    return rc;
}

static int decode_approach(bgl_scanner *sc, dg_filemap *fm,
                           dg_u16 rec_id, size_t offset, size_t rec_len)
{
    bgl_approach appr;
    dg_u8        suffix;
    dg_u8        rwy_num;
    dg_u8        appr_desig;
    dg_u8        pad3[3];
    dg_u32       id_raw;
    dg_u32       reg_raw;
    float        alt_f;
    float        hdg_f;
    float        missed_f;
    dg_u8        hi_nib;
    int          is_msfs = (rec_id == BGL_REC_APPROACH_MSFS) ? 1 : 0;
    size_t       hdr_sz  = is_msfs ? 36U : 32U;
    size_t       sub_pos;
    size_t       rec_end = offset + rec_len;
    int          rc = BGL_OK;

    if (rec_len < hdr_sz || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (is_msfs) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget1(fm, &suffix) != 0 ||
        dg_mget1(fm, &rwy_num) != 0 ||
        dg_mget1(fm, &appr_desig) != 0 ||
        dg_mread_exact(fm, pad3, 3) != 0 ||
        dg_mget4(fm, &id_raw) != 0 ||
        dg_mget4(fm, &reg_raw) != 0 ||
        dg_mgetfloat(fm, &alt_f) != 0 ||
        dg_mgetfloat(fm, &hdg_f) != 0 ||
        dg_mgetfloat(fm, &missed_f) != 0) {
        return BGL_OK;
    }
    (void)pad3;

    memset(&appr, 0, sizeof(appr));
    appr.file_offset       = offset;
    appr.fix_type          = (dg_u8)(id_raw & 0x0FU);
    if (appr.fix_type < BGL_FIX_VOR || appr.fix_type > BGL_FIX_RUNWAY) {
        return BGL_OK;
    }
    appr.approach_type     = (dg_u8)(appr_desig & 0x0FU);
    hi_nib                 = (dg_u8)((appr_desig >> 4) & 0x0FU);
    appr.gps_overlay       = (hi_nib & BGL_APPR_GPS_OVERLAY) ? 1 : 0;
    appr.designator        = (dg_u8)(hi_nib & ~BGL_APPR_GPS_OVERLAY);
    appr.runway_number     = rwy_num;
    appr.suffix            = isalnum((int)suffix) ? (char)suffix : '\0';
    appr.altitude_m        = (double)alt_f;
    appr.heading           = (double)hdg_f;
    appr.missed_altitude_m = (double)missed_f;
    bgl_decode_icao(id_raw, appr.fix_ident, sizeof(appr.fix_ident));
    bgl_decode_region(reg_raw, appr.fix_region, sizeof(appr.fix_region));

    if (sc->cb.on_approach_start != NULL) {
        if (sc->cb.on_approach_start(&appr, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    /* Fixed 2007 bug: iterate through full rec_end (not rec_end - 32) */
    sub_pos = offset + hdr_sz;
    while (sub_pos + 6U <= rec_end) {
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

        if (sub_id == BGL_REC_TRANSITION || sub_id == BGL_REC_TRANSITION_MSFS) {
            rc = decode_transition(sc, fm, sub_pos, (size_t)sub_len);
        } else if (sub_id == BGL_REC_APPROACH_LEGS ||
                   sub_id == BGL_REC_MISSED_LEGS ||
                   sub_id == BGL_REC_APPROACH_LEGS_MSFS ||
                   sub_id == BGL_REC_MISSED_LEGS_MSFS) {
            bgl_leg          *legs = NULL;
            size_t            nlegs = 0;
            size_t            lstride = (sub_id == BGL_REC_APPROACH_LEGS_MSFS ||
                                         sub_id == BGL_REC_MISSED_LEGS_MSFS) ? 72U : 44U;
            bgl_leg_list_kind kind = (sub_id == BGL_REC_MISSED_LEGS ||
                                      sub_id == BGL_REC_MISSED_LEGS_MSFS)
                                     ? BGL_LEGS_MISSED : BGL_LEGS_APPROACH;
            rc = read_legs_array(fm, sub_pos, (size_t)sub_len, lstride, &legs, &nlegs);
            if (rc == BGL_OK && sc->cb.on_approach_legs != NULL) {
                if (sc->cb.on_approach_legs(kind, legs, nlegs, sc->user_ctx) != 0) {
                    rc = BGL_ERR_ABORTED;
                }
            }
            free(legs);
        }
        if (rc != BGL_OK) {
            return rc;
        }
        sub_pos += (size_t)sub_len;
    }

    if (sc->cb.on_approach_end != NULL) {
        if (sc->cb.on_approach_end(&appr, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * BlastFence (0x0038), BoundaryFence (0x0039), & Jetway (0x003A)
 * ========================================================================= */

static int decode_fence(bgl_scanner *sc, dg_filemap *fm,
                        dg_u16 rec_id, size_t offset, size_t rec_len)
{
    bgl_fence   fence;
    dg_u16      vcnt;
    bgl_latlon *verts = NULL;
    size_t      parsed = 0;
    size_t      i;
    int         rc = BGL_OK;

    /* Fixed 2007 layout: wId(2) + nLen(4) + wVertexCount(2) + InstanceId(16) + ProfileId(16) = 40 */
    if (rec_len < 40U || offset + rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    memset(&fence, 0, sizeof(fence));
    fence.file_offset       = offset;
    fence.is_boundary_fence = (rec_id == BGL_REC_BOUNDARY_FENCE) ? 1 : 0;

    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &vcnt) != 0 ||
        bgl_guid_read(fm, &fence.instance_id) != 0 ||
        bgl_guid_read(fm, &fence.profile_id) != 0) {
        return BGL_OK;
    }

    if (vcnt > 0U && offset + 40U + ((size_t)vcnt * 8U) <= offset + rec_len) {
        verts = (bgl_latlon *)malloc((size_t)vcnt * sizeof(*verts));
        if (verts == NULL) {
            return BGL_ERR_NOMEM;
        }
        for (i = 0; i < (size_t)vcnt; ++i) {
            long vlon;
            long vlat;
            if (bgl_mget_s32(fm, &vlon) != 0 || bgl_mget_s32(fm, &vlat) != 0) {
                break;
            }
            verts[parsed].lon = bgl_fslon_to_deg(vlon);
            verts[parsed].lat = bgl_fslat_to_deg(vlat);
            ++parsed;
        }
    }

    fence.vertices     = verts;
    fence.vertex_count = parsed;

    if (sc->cb.on_fence != NULL) {
        if (sc->cb.on_fence(&fence, sc->user_ctx) != 0) {
            rc = BGL_ERR_ABORTED;
        }
    }
    free(verts);
    return rc;
}

static int decode_jetway(bgl_scanner *sc, dg_filemap *fm,
                         dg_u16 rec_id, size_t offset, size_t rec_len)
{
    bgl_jetway jw;
    dg_u32     obj_size;
    int        is_msfs = (rec_id == BGL_REC_JETWAY_MSFS) ? 1 : 0;
    size_t     hdr_sz  = is_msfs ? 18U : 14U;
    size_t     rec_end = offset + rec_len;
    size_t     scn_len;
    int        rc;

    if (rec_len < hdr_sz || rec_end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (is_msfs) {
        bgl_note_sim(sc, BGL_SIM_MSFS2020);
    }
    if (dg_mseek(fm, (dg_s64)(offset + 6U), SEEK_SET) != 0 ||
        dg_mget2(fm, &jw.parking_number) != 0 ||
        dg_mget2(fm, &jw.gate_name) != 0) {
        return BGL_OK;
    }
    if (is_msfs && dg_mskip(fm, 4U) != 0) {
        return BGL_OK;
    }
    if (dg_mget4(fm, &obj_size) != 0) {
        return BGL_OK;
    }
    jw.file_offset = offset;

    if (sc->cb.on_jetway_start != NULL) {
        if (sc->cb.on_jetway_start(&jw, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }

    scn_len = (size_t)obj_size;
    if (offset + hdr_sz + scn_len > rec_end) {
        scn_len = rec_end - (offset + hdr_sz);
    }
    if (scn_len >= 28U) {
        rc = bgl_decode_scenery_chunk(sc, fm, offset + hdr_sz, scn_len, 0);
        if (rc != BGL_OK) {
            return rc;
        }
    }

    if (sc->cb.on_jetway_end != NULL) {
        if (sc->cb.on_jetway_end(&jw, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * Airport-Owned TaxiwaySigns & Terminal Waypoints
 * ========================================================================= */

static int emit_airport_taxisigns(bgl_scanner *sc, dg_filemap *fm,
                                  double apt_lat, double apt_lon)
{
    bgl_taxisign_ref *ref;

    for (ref = (bgl_taxisign_ref *)dlist_first(sc->taxisigns);
         ref != NULL;
         ref = (bgl_taxisign_ref *)dlist_next(ref)) {
        if (ref->consumed) {
            continue;
        }
        if (fabs(apt_lat - ref->lat) < 0.5 && fabs(apt_lon - ref->lon) < 0.5) {
            double dist = e6b_gcdist(apt_lat, apt_lon, ref->lat, ref->lon, NULL);
            if (dist >= 0.0 && dist < 8000.0) {
                int rc;
                ref->consumed = 1;
                rc = bgl_decode_taxisign_rec(sc, fm, ref->offset);
                if (rc != BGL_OK) {
                    return rc;
                }
            }
        }
    }
    return BGL_OK;
}

static int emit_airport_terminal_waypoints(bgl_scanner *sc, dg_filemap *fm,
                                           const char *apt_icao)
{
    dlist           *lst;
    bgl_offset_node *node;

    if (apt_icao == NULL || *apt_icao == '\0' || sc->twpt_map == NULL) {
        return BGL_OK;
    }
    lst = (dlist *)htab_search(sc->twpt_map, apt_icao);
    if (lst == NULL) {
        return BGL_OK;
    }
    for (node = (bgl_offset_node *)dlist_first(lst);
         node != NULL;
         node = (bgl_offset_node *)dlist_next(node)) {
        int rc = bgl_decode_single_waypoint(sc, fm, node->offset, 1);
        if (rc != BGL_OK) {
            return rc;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * Top-Level Airport Chunk Decoder (0x0003 FS9 & 0x003C FSX)
 * ========================================================================= */

int bgl_decode_airport_chunk(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;

    while (pos + 52U <= end) {
        dg_u16          rec_id;
        dg_u32          rec_len;
        long            lon_raw;
        long            lat_raw;
        long            alt_raw;
        long            twr_lon_raw;
        long            twr_lat_raw;
        long            twr_alt_raw;
        float           magvar_f;
        dg_u32          icao_raw;
        dg_u32          unk4;
        dg_u32          services;
        size_t          rec_end;
        size_t          sub_pos;
        int             is_fsx;
        int             has_early_del = 0;
        size_t          early_del_off = 0;
        size_t          early_del_len = 0;
        bgl_airport     apt;
        bgl_icao_entry *meta;
        int             rc = BGL_OK;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &rec_id) != 0 ||
            dg_mget4(fm, &rec_len) != 0) {
            break;
        }
        if ((rec_id != BGL_REC_AIRPORT_FS9 &&
             rec_id != BGL_REC_AIRPORT_FSX &&
             rec_id != BGL_REC_AIRPORT_P3DV5 &&
             rec_id != BGL_REC_AIRPORT_FS20 &&
             rec_id != BGL_REC_AIRPORT_FS24) ||
            rec_len < 52U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed Airport record at 0x%lX (id=0x%04X len=%lu)",
                     (unsigned long)pos, (unsigned int)rec_id, (unsigned long)rec_len);
            break;
        }
        is_fsx  = (rec_id != BGL_REC_AIRPORT_FS9) ? 1 : 0;
        rec_end = pos + (size_t)rec_len;
        if ((rec_id == BGL_REC_AIRPORT_FSX && rec_len < 56U) ||
            (rec_id == BGL_REC_AIRPORT_P3DV5 && rec_len < 60U) ||
            (rec_id == BGL_REC_AIRPORT_FS20 && rec_len < 68U) ||
            (rec_id == BGL_REC_AIRPORT_FS24 && rec_len < 92U)) {
            break;
        }

        if (dg_mseek(fm, (dg_s64)(pos + 12U), SEEK_SET) != 0 ||
            bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            bgl_mget_s32(fm, &twr_lon_raw) != 0 ||
            bgl_mget_s32(fm, &twr_lat_raw) != 0 ||
            bgl_mget_s32(fm, &twr_alt_raw) != 0 ||
            dg_mgetfloat(fm, &magvar_f) != 0 ||
            dg_mget4(fm, &icao_raw) != 0 ||
            dg_mget4(fm, &unk4) != 0 ||
            dg_mget4(fm, &services) != 0) {
            break;
        }
        (void)unk4;

        memset(&apt, 0, sizeof(apt));
        apt.file_offset   = pos;
        apt.is_fsx        = is_fsx;
        if (rec_id == BGL_REC_AIRPORT_FS24) {
            apt.sim_version = BGL_SIM_MSFS2024;
        } else if (rec_id == BGL_REC_AIRPORT_FS20) {
            apt.sim_version = BGL_SIM_MSFS2020;
        } else if (rec_id == BGL_REC_AIRPORT_P3DV5) {
            apt.sim_version = BGL_SIM_P3DV5;
        } else {
            apt.sim_version = is_fsx ? BGL_SIM_FSX : BGL_SIM_FS9;
        }
        bgl_note_sim(sc, apt.sim_version);
        apt.lon           = bgl_fslon_to_deg(lon_raw);
        apt.lat           = bgl_fslat_to_deg(lat_raw);
        apt.alt_m         = (double)alt_raw / 1000.0;
        apt.magvar        = bgl_magvar_deg((double)magvar_f);
        apt.services_mask = services;

        if (is_fsx) {
            dg_u8 ts_flag = 0;
            dg_u8 ts_byte = 0;
            dg_u16 ts_pad = 0;
            if (dg_mget1(fm, &ts_flag) == 0 &&
                dg_mget1(fm, &ts_byte) == 0 &&
                dg_mget2(fm, &ts_pad) == 0) {
                (void)ts_flag;
                (void)ts_pad;
                if (ts_byte > 0U) {
                    apt.traffic_scalar = (double)ts_byte / 256.0;
                }
            }
        }

        if (rec_id == BGL_REC_AIRPORT_FS24) {
            if (dg_mseek(fm, (dg_s64)(pos + 0x4CU), SEEK_SET) == 0) {
                dg_mget4(fm, &icao_raw);
            }
            bgl_decode_icao_fs24(icao_raw, apt.ident, sizeof(apt.ident));
        } else {
            bgl_decode_icao(icao_raw, apt.ident, sizeof(apt.ident));
        }

        if (!bgl_in_radius(sc, apt.lat, apt.lon)) {
            ++sc->stats.records_filtered;
            pos = rec_end;
            continue;
        }

        if (rec_id == BGL_REC_AIRPORT_FS24) {
            sub_pos = pos + 92U;
        } else if (rec_id == BGL_REC_AIRPORT_FS20) {
            sub_pos = pos + 68U;
        } else if (rec_id == BGL_REC_AIRPORT_P3DV5) {
            sub_pos = pos + 60U;
        } else {
            sub_pos = pos + (is_fsx ? 56U : 52U);
        }

        /* Optional early DeleteAirport (0x0033) immediately preceding Name (0x0019) */
        if (sub_pos + 6U <= rec_end) {
            dg_u16 peek_id;
            dg_u32 peek_len;
            if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) == 0 &&
                dg_mget2(fm, &peek_id) == 0 &&
                dg_mget4(fm, &peek_len) == 0 &&
                peek_id == BGL_REC_DELETE_AIRPORT &&
                peek_len >= 8U && sub_pos + (size_t)peek_len <= rec_end) {
                has_early_del = 1;
                early_del_off = sub_pos;
                early_del_len = (size_t)peek_len;
                sub_pos += (size_t)peek_len;
            }
        }

        /* Read Airport Name sub-record (0x0019) into dedicated slab-pooled sbuf
         * so apt.name remains valid through on_airport_end even when nested
         * COM/ILS/TaxiwaySign decoders reuse sc->tmp_name. */
        {
            sbuf *apt_name = sbuf_init(64);
            if (apt_name == NULL) {
                return BGL_ERR_NOMEM;
            }
            if (sub_pos + 6U <= rec_end) {
                dg_u16 name_id;
                dg_u32 name_len;
                if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) == 0 &&
                    dg_mget2(fm, &name_id) == 0 &&
                    dg_mget4(fm, &name_len) == 0 &&
                    name_id == BGL_REC_NAME &&
                    name_len >= 6U && sub_pos + (size_t)name_len <= rec_end) {
                    bgl_read_fixed_sbuf(fm, (size_t)name_len - 6U, apt_name);
                    sub_pos += (size_t)name_len;
                }
            }
            apt.name = apt_name;

        /* Enrich airport with NameList (0x0027) metadata in O(1) via htab */
        meta = (bgl_icao_entry *)htab_search(sc->icao_map, &icao_raw);
        if (meta != NULL) {
            if (meta->city_idx < parray_count(sc->cities)) {
                apt.city = (const sbuf *)parray_get(sc->cities, meta->city_idx);
            }
            if (meta->state_idx < parray_count(sc->states)) {
                apt.state = (const sbuf *)parray_get(sc->states, meta->state_idx);
            }
            if (meta->country_idx < parray_count(sc->countries)) {
                apt.country = (const sbuf *)parray_get(sc->countries, meta->country_idx);
            }
            if (meta->region_idx < parray_count(sc->regions)) {
                apt.region = (const sbuf *)parray_get(sc->regions, meta->region_idx);
            }
        }

        if (twr_lat_raw != 0x10000000L && twr_lon_raw != 0x18000000L &&
            (twr_lat_raw != 0L || twr_lon_raw != 0L)) {
            apt.has_tower   = 1;
            apt.tower_lat   = bgl_fslat_to_deg(twr_lat_raw);
            apt.tower_lon   = bgl_fslon_to_deg(twr_lon_raw);
            apt.tower_alt_m = (twr_alt_raw == 0L) ? apt.alt_m : ((double)twr_alt_raw / 1000.0);
        }

        ++sc->stats.airports;
        if (sc->cb.on_airport_start != NULL) {
            if (sc->cb.on_airport_start(&apt, sc->user_ctx) != 0) {
                sbuf_kill((sbuf *)apt.name);
                return BGL_ERR_ABORTED;
            }
        }

        /* Emit Tower + any immediately following 0x0066 Tower SceneryObjects */
        if (apt.has_tower) {
            bgl_tower twr;
            dg_u16    peek_id = 0;

            if (sub_pos + 6U <= rec_end &&
                dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) == 0) {
                dg_mget2(fm, &peek_id);
            }
            twr.lat                 = apt.tower_lat;
            twr.lon                 = apt.tower_lon;
            twr.alt_m               = apt.tower_alt_m;
            twr.has_scenery_objects = (peek_id == BGL_REC_TOWER_OBJ) ? 1 : 0;

            if (sc->cb.on_tower_start != NULL) {
                if (sc->cb.on_tower_start(&twr, sc->user_ctx) != 0) {
                    sbuf_kill((sbuf *)apt.name);
                    return BGL_ERR_ABORTED;
                }
            }
            while (sub_pos + 12U <= rec_end) {
                dg_u16 tid;
                dg_u32 tlen;
                if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) != 0 ||
                    dg_mget2(fm, &tid) != 0 ||
                    dg_mget4(fm, &tlen) != 0 ||
                    tid != BGL_REC_TOWER_OBJ) {
                    break;
                }
                if (tlen < 12U || sub_pos + (size_t)tlen > rec_end) {
                    break;
                }
                rc = bgl_decode_scenery_chunk(sc, fm, sub_pos + 10U,
                                              (size_t)tlen - 12U, 0);
                if (rc != BGL_OK) {
                    sbuf_kill((sbuf *)apt.name);
                    return rc;
                }
                sub_pos += (size_t)tlen;
            }
            if (sc->cb.on_tower_end != NULL) {
                if (sc->cb.on_tower_end(&twr, sc->user_ctx) != 0) {
                    sbuf_kill((sbuf *)apt.name);
                    return BGL_ERR_ABORTED;
                }
            }
        }

        /* Emit early DeleteAirport and Services */
        if (has_early_del) {
            rc = decode_delete_airport(sc, fm, early_del_off, early_del_len, is_fsx);
            if (rc != BGL_OK) {
                sbuf_kill((sbuf *)apt.name);
                return rc;
            }
        }
        if (apt.services_mask != 0U && sc->cb.on_services != NULL) {
            if (sc->cb.on_services(apt.services_mask, sc->user_ctx) != 0) {
                sbuf_kill((sbuf *)apt.name);
                return BGL_ERR_ABORTED;
            }
        }

        /* Walk all remaining airport sub-records */
        while (sub_pos + 6U <= rec_end) {
            dg_u16 sub_id;
            dg_u32 sub_len;
            size_t extra_skip = 0;

            if (dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) != 0 ||
                dg_mget2(fm, &sub_id) != 0 ||
                dg_mget4(fm, &sub_len) != 0) {
                break;
            }
            if (sub_len < 6U || sub_pos + (size_t)sub_len > rec_end) {
                bgl_warn(sc, "Malformed airport sub-record at 0x%lX (id=0x%04X len=%lu)",
                         (unsigned long)sub_pos, (unsigned int)sub_id,
                         (unsigned long)sub_len);
                break;
            }

            switch (sub_id) {
                case BGL_REC_RUNWAY:
                case BGL_REC_RUNWAY_P3D:
                case BGL_REC_RUNWAY_MSFS:
                    rc = decode_runway(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_START:
                    rc = decode_start(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_COM:
                    rc = decode_com(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_TAXIWAY_POINT:
                case BGL_REC_TAXIWAY_POINT_P3DV5:
                    rc = decode_taxiway_points(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_TAXIWAY_PARKING_FS9:
                case BGL_REC_TAXIWAY_PARKING_FSX:
                case BGL_REC_TAXIWAY_PARK_P3DV5:
                case BGL_REC_TAXIWAY_PARK_MSFS:
                    rc = decode_taxiway_parkings(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_TAXIWAY_PATH:
                case BGL_REC_TAXIWAY_PATH_P3DV4:
                case BGL_REC_TAXIWAY_PATH_P3DV5:
                case BGL_REC_TAXIWAY_PATH_MSFS:
                    rc = decode_taxiway_paths(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_TAXI_NAME:
                    rc = decode_taxi_names(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_APPROACH:
                case BGL_REC_APPROACH_MSFS:
                    rc = decode_approach(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_HELIPAD:
                    rc = decode_helipad(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_APRON_EDGE_LIGHTS:
                    rc = decode_apron_edge_lights(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_DELETE_AIRPORT:
                    rc = decode_delete_airport(sc, fm, sub_pos, (size_t)sub_len, is_fsx);
                    break;
                case BGL_REC_APRON:
                case BGL_REC_APRON_P3DV5:
                case BGL_REC_APRON_FS20:
                case BGL_REC_APRON_FS24:
                    rc = decode_apron(sc, fm, sub_id, sub_pos, (size_t)sub_len,
                                      rec_end, &extra_skip);
                    break;
                case BGL_REC_PAINTED_LINE_MSFS:
                    rc = decode_painted_line(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_TAXISIGN_MSFS:
                    rc = decode_taxisign_msfs(sc, fm, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_BLAST_FENCE:
                case BGL_REC_BOUNDARY_FENCE:
                    rc = decode_fence(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_JETWAY:
                case BGL_REC_JETWAY_MSFS:
                    rc = decode_jetway(sc, fm, sub_id, sub_pos, (size_t)sub_len);
                    break;
                case BGL_REC_SCENERY_OBJ_MSFS:
                    bgl_note_sim(sc, BGL_SIM_MSFS2020);
                    if (sub_len >= 42U) {
                        dg_u16 inner_len = 0U;
                        size_t avail = (size_t)sub_len - 14U;
                        if (dg_mseek(fm, (dg_s64)(sub_pos + 12U), SEEK_SET) == 0 &&
                            dg_mget2(fm, &inner_len) == 0) {
                            size_t chunk_len = (inner_len >= 28U && (size_t)inner_len <= avail)
                                               ? (size_t)inner_len : avail;
                            rc = bgl_decode_scenery_chunk(sc, fm, sub_pos + 14U, chunk_len, 0);
                        }
                    }
                    break;
                case BGL_REC_NDB:
                    rc = bgl_decode_ndb_chunk(sc, fm, 1U, sub_pos, (size_t)sub_len, 1);
                    break;
                case BGL_REC_APRON_DETAIL:
                case BGL_REC_APRON_DETAIL_P3DV4:
                case BGL_REC_APRON_DETAIL_P3DV5:
                case BGL_REC_APRON_MESH_FSX:
                case BGL_REC_TOWER_OBJ:
                    /* Compiled surface/mesh/auxiliary sub-chunks skipped cleanly */
                    rc = BGL_OK;
                    break;
                default:
                    if (sc->cb.on_unknown_record != NULL &&
                        dg_mseek(fm, (dg_s64)sub_pos, SEEK_SET) == 0) {
                        bgl_unknown_rec unk;
                        unk.file_offset = sub_pos;
                        unk.rec_id      = sub_id;
                        unk.bytes       = (const unsigned char *)dg_mview(fm, (size_t)sub_len);
                        unk.length      = (unk.bytes != NULL) ? (size_t)sub_len : 0U;
                        if (sc->cb.on_unknown_record(&unk, sc->user_ctx) != 0) {
                            rc = BGL_ERR_ABORTED;
                        }
                    }
                    break;
            }

            if (rc != BGL_OK) {
                sbuf_kill((sbuf *)apt.name);
                return rc;
            }
            sub_pos += (size_t)sub_len + extra_skip;
        }

        /* Emit airport-owned TaxiwaySigns and Terminal Waypoints */
        rc = emit_airport_taxisigns(sc, fm, apt.lat, apt.lon);
        if (rc != BGL_OK) {
            sbuf_kill((sbuf *)apt.name);
            return rc;
        }
        rc = emit_airport_terminal_waypoints(sc, fm, apt.ident);
        if (rc != BGL_OK) {
            sbuf_kill((sbuf *)apt.name);
            return rc;
        }

        if (sc->cb.on_airport_end != NULL) {
            if (sc->cb.on_airport_end(&apt, sc->user_ctx) != 0) {
                sbuf_kill((sbuf *)apt.name);
                return BGL_ERR_ABORTED;
            }
        }
        sbuf_kill((sbuf *)apt.name);
        } /* end apt_name scope */

        pos = rec_end;
    }

    return BGL_OK;
}
