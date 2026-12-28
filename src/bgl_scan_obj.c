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
 * @file bgl_scan_obj.c
 * @brief BGL SAX decoders for SceneryObject (LibraryObject, AttachedObject,
 *        Windsock, Effect, Trigger, GenericBuilding), TaxiwaySign, and ModelData.
 */

#include "bgl_scan_priv.h"
#include <math.h>

/* =========================================================================
 * SceneryObject Payload Decoders
 * ========================================================================= */

static void decode_beacon_code(dg_u8 bcode, bgl_attached_obj *att)
{
    switch (bcode) {
        case 0xF5U: att->beacon_civilian_or_mil = 0; att->beacon_base_type = 0; break;
        case 0xF6U: att->beacon_civilian_or_mil = 0; att->beacon_base_type = 2; break;
        case 0xF7U: att->beacon_civilian_or_mil = 0; att->beacon_base_type = 1; break;
        case 0xF8U: att->beacon_civilian_or_mil = 1; att->beacon_base_type = 0; break;
        case 0xF9U: att->beacon_civilian_or_mil = 1; att->beacon_base_type = 2; break;
        case 0xFAU: att->beacon_civilian_or_mil = 1; att->beacon_base_type = 1; break;
        default:    att->beacon_civilian_or_mil = 0; att->beacon_base_type = 0; break;
    }
}

static int decode_library_obj(bgl_scanner *sc, dg_filemap *fm,
                              size_t offset, size_t len, int is_fsx,
                              size_t chunk_end, size_t *io_rec_end)
{
    bgl_library_obj lib;
    float           scale_f;
    size_t          end = offset + len;

    if (len < 20U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        bgl_guid_read(fm, &lib.guid) != 0 ||
        dg_mgetfloat(fm, &scale_f) != 0) {
        return BGL_OK;
    }

    memset(&lib.attached, 0, sizeof(lib.attached));
    lib.is_fsx        = is_fsx;
    lib.scale         = (double)scale_f;
    lib.friendly_name = (sc->cfg.objlib != NULL)
                        ? bgl_objlib_lookup(sc->cfg.objlib, &lib.guid)
                        : NULL;

    /* Check for inline AttachedObject (0x1000 FS9 or 0x1002 embedded) */
    if (offset + 22 <= end) {
        dg_u16 att_id;
        if (dg_mseek(fm, (dg_s64)(offset + 20U), SEEK_SET) == 0 &&
            dg_mget2(fm, &att_id) == 0 &&
            (att_id == BGL_SCN_ATTACHED || att_id == BGL_SCN_ATTACHED_FSX)) {
            dg_u16 pitch_raw = 0;
            dg_u16 bank_raw  = 0;
            dg_u16 hdg_raw   = 0;
            size_t att_base  = offset + 20U;
            size_t name_off;
            size_t bcn_off;

            if (att_base + 16U <= end &&
                dg_mseek(fm, (dg_s64)(att_base + 10U), SEEK_SET) == 0) {
                dg_mget2(fm, &pitch_raw);
                dg_mget2(fm, &bank_raw);
                dg_mget2(fm, &hdg_raw);
            }

            if (att_id == BGL_SCN_ATTACHED_FSX) {
                att_base += 20U; /* Skip FSX InstanceId + 4B header */
            }
            bcn_off  = att_base + 28U;
            name_off = att_base + 32U;

            sbuf_clear(sc->tmp_name);
            if (name_off < end &&
                dg_mseek(fm, (dg_s64)name_off, SEEK_SET) == 0) {
                bgl_read_bounded_cstr(fm, end, sc->tmp_name);
            }

            lib.attached.present          = 1;
            lib.attached.attachpoint_name = sc->tmp_name;
            lib.attached.pitch            = ((double)pitch_raw * 360.0) / 65536.0;
            lib.attached.bank             = ((double)bank_raw  * 360.0) / 65536.0;
            lib.attached.heading          = ((double)hdg_raw   * 360.0) / 65536.0;
            lib.attached.has_beacon       = 1;

            if (bcn_off < end && dg_mseek(fm, (dg_s64)bcn_off, SEEK_SET) == 0) {
                dg_u8 bcode = 0;
                dg_mget1(fm, &bcode);
                decode_beacon_code(bcode, &lib.attached);
            }
        }
    }

    /* Check for FSX/P3D sibling bracketed AttachedObject:
     * 0x1002 (len=4) + 0x0011 (AttachedObject) + 0x1003 (len=4) */
    if (!lib.attached.present && io_rec_end != NULL && *io_rec_end + 8U <= chunk_end) {
        size_t p = *io_rec_end;
        dg_u16 brk_id = 0;
        dg_u16 brk_len = 0;

        if (dg_mseek(fm, (dg_s64)p, SEEK_SET) == 0 &&
            dg_mget2(fm, &brk_id) == 0 &&
            dg_mget2(fm, &brk_len) == 0 &&
            brk_id == BGL_SCN_ATTACHED_FSX && brk_len == 4U) {
            p += 4U;
            while (p + 4U <= chunk_end) {
                dg_u16 sub_id = 0;
                dg_u16 sub_len = 0;
                if (dg_mseek(fm, (dg_s64)p, SEEK_SET) != 0 ||
                    dg_mget2(fm, &sub_id) != 0 ||
                    dg_mget2(fm, &sub_len) != 0 ||
                    sub_len < 4U || p + (size_t)sub_len > chunk_end) {
                    break;
                }
                if (sub_id == BGL_SCN_ATTACHED_END_FSX) {
                    p += (size_t)sub_len;
                    break;
                }
                if (sub_id == BGL_SCN_ATTACHED_OBJ_FSX && sub_len >= 48U) {
                    dg_u32 name_rel = 0;
                    dg_u16 pitch_raw = 0;
                    dg_u16 bank_raw  = 0;
                    dg_u16 hdg_raw   = 0;
                    dg_u8  bcode     = 0;
                    size_t sub_end   = p + (size_t)sub_len;

                    if (dg_mget4(fm, &name_rel) == 0) {
                        if (dg_mseek(fm, (dg_s64)(p + 20U), SEEK_SET) == 0) {
                            dg_mget2(fm, &pitch_raw);
                            dg_mget2(fm, &bank_raw);
                            dg_mget2(fm, &hdg_raw);
                        }
                        if (dg_mseek(fm, (dg_s64)(p + 44U), SEEK_SET) == 0) {
                            dg_mget1(fm, &bcode);
                        }
                        sbuf_clear(sc->tmp_name);
                        if (name_rel >= 48U && p + (size_t)name_rel < sub_end &&
                            dg_mseek(fm, (dg_s64)(p + (size_t)name_rel), SEEK_SET) == 0) {
                            bgl_read_bounded_cstr(fm, sub_end, sc->tmp_name);
                        }
                        lib.attached.present          = 1;
                        lib.attached.attachpoint_name = sc->tmp_name;
                        lib.attached.pitch            = ((double)pitch_raw * 360.0) / 65536.0;
                        lib.attached.bank             = ((double)bank_raw  * 360.0) / 65536.0;
                        lib.attached.heading          = ((double)hdg_raw   * 360.0) / 65536.0;
                        if (bcode >= 0xF5U && bcode <= 0xFAU) {
                            lib.attached.has_beacon = 1;
                            decode_beacon_code(bcode, &lib.attached);
                        }
                    }
                }
                p += (size_t)sub_len;
            }
            *io_rec_end = p;
        }
    }

    if (sc->cb.on_library_obj != NULL) {
        if (sc->cb.on_library_obj(&lib, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_windsock(bgl_scanner *sc, dg_filemap *fm,
                           size_t offset, size_t len)
{
    bgl_windsock ws;
    float        pole_h;
    float        sock_l;
    dg_u16       lighted;

    if (len < 18U || offset + 18U > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mgetfloat(fm, &pole_h) != 0 ||
        dg_mgetfloat(fm, &sock_l) != 0 ||
        dg_mget1(fm, &ws.pole_color.b) != 0 ||
        dg_mget1(fm, &ws.pole_color.g) != 0 ||
        dg_mget1(fm, &ws.pole_color.r) != 0 ||
        dg_mget1(fm, &ws.pole_color.a) != 0 ||
        dg_mget1(fm, &ws.sock_color.b) != 0 ||
        dg_mget1(fm, &ws.sock_color.g) != 0 ||
        dg_mget1(fm, &ws.sock_color.r) != 0 ||
        dg_mget1(fm, &ws.sock_color.a) != 0 ||
        dg_mget2(fm, &lighted) != 0) {
        return BGL_OK;
    }

    ws.pole_height = (double)pole_h;
    ws.sock_length = (double)sock_l;
    ws.lighted     = (lighted != 0U) ? 1 : 0;

    if (sc->cb.on_windsock != NULL) {
        if (sc->cb.on_windsock(&ws, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_effect(bgl_scanner *sc, dg_filemap *fm,
                         size_t offset, size_t len)
{
    bgl_effect fx;
    size_t     end = offset + len;

    if (len < 80U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0) {
        return BGL_OK;
    }

    sbuf_clear(sc->tmp_name);
    sbuf_clear(sc->tmp_extra);
    if (bgl_read_fixed_sbuf(fm, 80U, sc->tmp_name) != 0) {
        return BGL_OK;
    }
    if (offset + 80U < end) {
        bgl_read_bounded_cstr(fm, end, sc->tmp_extra);
    }

    fx.effect_name   = sc->tmp_name;
    fx.effect_params = sc->tmp_extra;

    if (sc->cb.on_effect != NULL) {
        if (sc->cb.on_effect(&fx, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_trigger(bgl_scanner *sc, dg_filemap *fm,
                          size_t offset, size_t len)
{
    bgl_trigger         trig;
    dg_u16              trig_id;
    float               height_f;
    long                vcnt = 0;
    size_t              voff;
    size_t              end = offset + len;
    bgl_trigger_vertex *verts = NULL;
    size_t              parsed = 0;
    int                 cb_rc = 0;

    if (len < 14U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &trig_id) != 0 ||
        dg_mgetfloat(fm, &height_f) != 0) {
        return BGL_OK;
    }

    memset(&trig, 0, sizeof(trig));
    trig.trigger_type   = trig_id;
    trig.trigger_height = (double)height_f;

    if (trig_id == BGL_TRIGGER_REFUEL_REPAIR) {
        if (dg_mget4(fm, &trig.fuel_mask) != 0 ||
            bgl_mget_s32(fm, &vcnt) != 0) {
            return BGL_OK;
        }
        voff = offset + 14U;
    } else {
        float hdg_f;
        float scl_f;
        if (len < 20U ||
            dg_mget2(fm, &trig.weather_type) != 0 ||
            dg_mgetfloat(fm, &hdg_f) != 0 ||
            dg_mgetfloat(fm, &scl_f) != 0 ||
            bgl_mget_s32(fm, &vcnt) != 0) {
            return BGL_OK;
        }
        trig.weather_heading = (double)hdg_f;
        trig.weather_scalar  = (double)scl_f;
        voff = offset + 20U;
    }

    if (vcnt > 0 && voff < end) {
        size_t max_v = (end - voff) / 8U;
        size_t want  = ((size_t)vcnt < max_v) ? (size_t)vcnt : max_v;
        size_t i;

        if (want > 0) {
            verts = (bgl_trigger_vertex *)malloc(want * sizeof(*verts));
            if (verts == NULL) {
                return BGL_ERR_NOMEM;
            }
            if (dg_mseek(fm, (dg_s64)voff, SEEK_SET) == 0) {
                for (i = 0; i < want; ++i) {
                    float bx;
                    float bz;
                    if (dg_mgetfloat(fm, &bx) != 0 || dg_mgetfloat(fm, &bz) != 0) {
                        break;
                    }
                    verts[parsed].bias_x = (double)bx;
                    verts[parsed].bias_z = (double)bz;
                    ++parsed;
                }
            }
        }
    }

    trig.vertices     = verts;
    trig.vertex_count = parsed;

    if (sc->cb.on_trigger != NULL) {
        cb_rc = sc->cb.on_trigger(&trig, sc->user_ctx);
    }
    free(verts);
    return (cb_rc != 0) ? BGL_ERR_ABORTED : BGL_OK;
}

static int decode_building(bgl_scanner *sc, dg_filemap *fm,
                           size_t offset, size_t len)
{
    bgl_building b;
    float        scale_f;
    dg_u16       unk1;
    dg_u16       chunk_len;
    dg_u16       subtype;
    dg_u16       unk5;

    if (len < 10U || offset + len > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mgetfloat(fm, &scale_f) != 0 ||
        dg_mget2(fm, &unk1) != 0 ||
        dg_mget2(fm, &chunk_len) != 0 ||
        dg_mget2(fm, &subtype) != 0) {
        return BGL_OK;
    }
    (void)unk1;
    (void)chunk_len;

    memset(&b, 0, sizeof(b));
    b.scale   = (double)scale_f;
    b.subtype = subtype;

    switch (subtype) {
        case BGL_BLDG_FLAT_ROOF:
            if (len < 10U + 38U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_z) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_z) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_z) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        case BGL_BLDG_PEAKED_ROOF:
            if (len < 10U + 42U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_z) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_z) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_z) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &b.size_roof_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_y) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        case BGL_BLDG_RIDGE_ROOF:
            if (len < 10U + 46U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_z) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_z) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_z) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &b.size_roof_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_gable_y) != 0 ||
                dg_mget2(fm, &b.gable_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_gable_z) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        case BGL_BLDG_SLANT_ROOF:
            if (len < 10U + 52U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_z) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_z) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_z) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &b.size_roof_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_gable_y) != 0 ||
                dg_mget2(fm, &b.gable_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_gable_z) != 0 ||
                dg_mget2(fm, &b.face_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_face_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_face_y) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        case BGL_BLDG_PYRAMIDAL:
            if (len < 10U + 42U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.size_top_x) != 0 ||
                dg_mget2(fm, &b.size_top_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_z) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_z) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_z) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        case BGL_BLDG_MULTISIDED:
            if (len < 10U + 36U) {
                return BGL_OK;
            }
            if (dg_mget2(fm, &b.sides_count) != 0 ||
                dg_mget2(fm, &b.size_x) != 0 ||
                dg_mget2(fm, &b.size_z) != 0 ||
                dg_mget2(fm, &b.bottom_texture) != 0 ||
                dg_mget2(fm, &b.size_bottom_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_bottom_x) != 0 ||
                dg_mget2(fm, &b.window_texture) != 0 ||
                dg_mget2(fm, &b.size_window_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_window_y) != 0 ||
                dg_mget2(fm, &b.top_texture) != 0 ||
                dg_mget2(fm, &b.size_top_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_top_x) != 0 ||
                dg_mget2(fm, &b.roof_texture) != 0 ||
                dg_mget2(fm, &b.size_roof_y) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_x) != 0 ||
                dg_mget2(fm, &b.tex_idx_roof_z) != 0 ||
                dg_mget2(fm, &unk5) != 0) {
                return BGL_OK;
            }
            break;

        default:
            return BGL_OK;
    }
    (void)unk5;

    if (sc->cb.on_building != NULL) {
        if (sc->cb.on_building(&b, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

static int decode_sim_obj(bgl_scanner *sc, dg_filemap *fm,
                          size_t offset, size_t len)
{
    bgl_sim_obj sim;
    float       scale_f;
    dg_u32      title_len;
    dg_u16      pad;
    size_t      end = offset + len;

    if (len < 10U || end > dg_msize(fm)) {
        return BGL_OK;
    }
    bgl_note_sim(sc, BGL_SIM_MSFS2020);
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mgetfloat(fm, &scale_f) != 0 ||
        dg_mget4(fm, &title_len) != 0 ||
        dg_mget2(fm, &pad) != 0) {
        return BGL_OK;
    }
    (void)title_len;
    (void)pad;

    sbuf_clear(sc->tmp_name);
    if (offset + 10U < end) {
        bgl_read_bounded_cstr(fm, end, sc->tmp_name);
    }

    sim.scale           = (double)scale_f;
    sim.container_title = sc->tmp_name;

    if (sc->cb.on_sim_object != NULL) {
        if (sc->cb.on_sim_object(&sim, sc->user_ctx) != 0) {
            return BGL_ERR_ABORTED;
        }
    }
    return BGL_OK;
}

/* =========================================================================
 * SceneryObject Section (0x0025) & Embedded Tower/Jetway Scenery Objects
 * ========================================================================= */

int bgl_decode_scenery_chunk(bgl_scanner *sc, dg_filemap *fm,
                             size_t offset, size_t length,
                             int allow_defer_taxisign)
{
    size_t pos = offset;
    size_t end = offset + length;

    while (pos + 4 <= end) {
        dg_u16          obj_id;
        dg_u16          rec_len;
        long            lon_raw;
        long            lat_raw;
        long            alt_raw;
        dg_u16          alt_agl;
        dg_u16          pitch_raw;
        dg_u16          bank_raw;
        dg_u16          hdg_raw;
        dg_u32          cplx;
        size_t          rec_end;
        size_t          pay_off;
        size_t          pay_len;
        bgl_scenery_obj obj;
        int             rc = BGL_OK;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mget2(fm, &obj_id) != 0 ||
            dg_mget2(fm, &rec_len) != 0) {
            break;
        }
        /* Skip standalone FSX/P3D AttachedObject delimiter/auxiliary blocks */
        if ((obj_id == BGL_SCN_ATTACHED_FSX ||
             obj_id == BGL_SCN_ATTACHED_END_FSX ||
             obj_id == BGL_SCN_ATTACHED_OBJ_FSX) &&
            rec_len >= 4U && pos + (size_t)rec_len <= end) {
            pos += (size_t)rec_len;
            continue;
        }
        if (rec_len < 28U || pos + (size_t)rec_len > end) {
            bgl_warn(sc, "Malformed SceneryObject at 0x%lX (id=0x%04X len=%u)",
                     (unsigned long)pos, (unsigned int)obj_id, (unsigned int)rec_len);
            break;
        }
        rec_end = pos + (size_t)rec_len;

        if (bgl_mget_s32(fm, &lon_raw) != 0 ||
            bgl_mget_s32(fm, &lat_raw) != 0 ||
            bgl_mget_s32(fm, &alt_raw) != 0 ||
            dg_mget2(fm, &alt_agl) != 0 ||
            dg_mget2(fm, &pitch_raw) != 0 ||
            dg_mget2(fm, &bank_raw) != 0 ||
            dg_mget2(fm, &hdg_raw) != 0 ||
            dg_mget4(fm, &cplx) != 0) {
            break;
        }

        if (obj_id == BGL_SCN_TAXISIGN ||
            obj_id == BGL_SCN_TAXISIGN_FSX ||
            obj_id == BGL_SCN_TAXISIGN_P3DV5) {
            if (obj_id == BGL_SCN_TAXISIGN_P3DV5) {
                bgl_note_sim(sc, BGL_SIM_P3DV5);
            } else if (obj_id == BGL_SCN_TAXISIGN_FSX) {
                bgl_note_sim(sc, BGL_SIM_FSX);
            }
            if (allow_defer_taxisign) {
                rc = bgl_add_taxisign_ref(sc, pos,
                                          bgl_fslat_to_deg(lat_raw),
                                          bgl_fslon_to_deg(lon_raw));
                if (rc != BGL_OK) {
                    return rc;
                }
            } else {
                rc = bgl_decode_taxisign_rec(sc, fm, pos);
                if (rc != BGL_OK) {
                    return rc;
                }
            }
            pos = rec_end;
            continue;
        }

        memset(&obj, 0, sizeof(obj));
        obj.file_offset = pos;
        obj.obj_id      = obj_id;
        obj.is_fsx      = (obj_id >= BGL_SCN_FSX_BASE) ? 1 : 0;
        bgl_note_sim(sc, obj.is_fsx ? BGL_SIM_FSX : BGL_SIM_FS9);
        obj.lat         = bgl_fslat_to_deg(lat_raw);
        obj.lon         = bgl_fslon_to_deg(lon_raw);
        obj.alt_m       = (double)alt_raw / 1000.0;
        obj.alt_is_agl  = (alt_agl != 0U) ? 1 : 0;
        obj.pitch       = ((double)pitch_raw * 360.0) / 65536.0;
        obj.bank        = ((double)bank_raw  * 360.0) / 65536.0;
        obj.heading     = ((double)hdg_raw   * 360.0) / 65536.0;
        obj.complexity  = (cplx <= 5U) ? cplx : 0U;

        pay_off = pos + 28U;
        if (obj.is_fsx) {
            if (pay_off + 16U > rec_end) {
                pos = rec_end;
                continue;
            }
            if (bgl_guid_read(fm, &obj.instance_id) == 0 &&
                !bgl_guid_is_nil(&obj.instance_id)) {
                obj.has_instance_id = 1;
            }
            pay_off += 16U;
        }
        pay_len = (rec_end >= pay_off) ? (rec_end - pay_off) : 0U;

        /* MSFS 2024 prepends a 28-byte IEEE-754 double (lat, lon, alt) + u32
         * high-precision coordinate block before the payload (0x000B & 0x001D). */
        if ((obj_id == BGL_SCN_LIBRARY_OBJ_FSX && pay_len >= 48U) ||
            (obj_id == BGL_SCN_SIMOBJ_MSFS && pay_len >= 38U)) {
            double dlat = 0.0;
            double dlon = 0.0;
            double dalt = 0.0;
            dg_u32 dext = 0U;
            if (dg_mseek(fm, (dg_s64)pay_off, SEEK_SET) == 0 &&
                dg_mgetdouble(fm, &dlat) == 0 &&
                dg_mgetdouble(fm, &dlon) == 0 &&
                dg_mgetdouble(fm, &dalt) == 0 &&
                dg_mget4(fm, &dext) == 0 &&
                dlat >= -90.0 && dlat <= 90.0 &&
                dlon >= -180.0 && dlon <= 180.0 &&
                fabs(dlat - obj.lat) < 0.05 &&
                fabs(dlon - obj.lon) < 0.05) {
                (void)dext;
                obj.lat   = dlat;
                obj.lon   = dlon;
                obj.alt_m = dalt;
                bgl_note_sim(sc, BGL_SIM_MSFS2024);
                pay_off += 28U;
                pay_len -= 28U;
            }
        }

        if (allow_defer_taxisign && !bgl_in_radius(sc, obj.lat, obj.lon)) {
            ++sc->stats.records_filtered;
            pos = rec_end;
            continue;
        }

        ++sc->stats.scenery_objects;
        if (sc->cb.on_scenery_obj_start != NULL) {
            if (sc->cb.on_scenery_obj_start(&obj, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        switch (obj_id) {
            case BGL_SCN_LIBRARY_OBJ:
            case BGL_SCN_LIBRARY_OBJ_FSX:
                rc = decode_library_obj(sc, fm, pay_off, pay_len,
                                        obj.is_fsx, end, &rec_end);
                break;
            case BGL_SCN_WINDSOCK:
            case BGL_SCN_WINDSOCK_FSX:
                rc = decode_windsock(sc, fm, pay_off, pay_len);
                break;
            case BGL_SCN_EFFECT:
            case BGL_SCN_EFFECT_FSX:
                rc = decode_effect(sc, fm, pay_off, pay_len);
                break;
            case BGL_SCN_TRIGGER:
            case BGL_SCN_TRIGGER_FSX:
                rc = decode_trigger(sc, fm, pay_off, pay_len);
                break;
            case BGL_SCN_BUILDING:
            case BGL_SCN_BUILDING_FSX:
                rc = decode_building(sc, fm, pay_off, pay_len);
                break;
            case BGL_SCN_SIMOBJ_MSFS:
                rc = decode_sim_obj(sc, fm, pay_off, pay_len);
                break;
            default:
                if (sc->cb.on_unknown_record != NULL && pay_len > 0U &&
                    dg_mseek(fm, (dg_s64)pay_off, SEEK_SET) == 0) {
                    bgl_unknown_rec unk;
                    unk.file_offset = pos;
                    unk.rec_id      = obj_id;
                    unk.bytes       = (const unsigned char *)dg_mview(fm, pay_len);
                    unk.length      = (unk.bytes != NULL) ? pay_len : 0U;
                    if (sc->cb.on_unknown_record(&unk, sc->user_ctx) != 0) {
                        return BGL_ERR_ABORTED;
                    }
                }
                break;
        }
        if (rc != BGL_OK) {
            return rc;
        }

        if (sc->cb.on_scenery_obj_end != NULL) {
            if (sc->cb.on_scenery_obj_end(&obj, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        pos = rec_end;
    }

    return BGL_OK;
}

/* =========================================================================
 * TaxiwaySign Record Decoder (0x0005 FS9 / 0x000E FSX / 0x0013 P3Dv5)
 * ========================================================================= */

int bgl_decode_taxisign_rec(bgl_scanner *sc, dg_filemap *fm, size_t offset)
{
    dg_u16 rec_id;
    dg_u16 rec_len;
    long   lon_raw;
    long   lat_raw;
    double base_lat;
    double base_lon;
    size_t rec_end;
    size_t hdr_base;
    int    is_p3dv5;
    size_t min_entry;
    long   sign_count;
    long   j;
    size_t pos;

    if (offset + 32 > dg_msize(fm)) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)offset, SEEK_SET) != 0 ||
        dg_mget2(fm, &rec_id) != 0 ||
        dg_mget2(fm, &rec_len) != 0 ||
        bgl_mget_s32(fm, &lon_raw) != 0 ||
        bgl_mget_s32(fm, &lat_raw) != 0) {
        return BGL_OK;
    }
    if (rec_len < 32U || offset + (size_t)rec_len > dg_msize(fm)) {
        return BGL_OK;
    }
    rec_end   = offset + (size_t)rec_len;
    base_lon  = bgl_fslon_to_deg(lon_raw);
    base_lat  = bgl_fslat_to_deg(lat_raw);
    is_p3dv5  = (rec_id == BGL_SCN_TAXISIGN_P3DV5) ? 1 : 0;
    min_entry = is_p3dv5 ? 23U : 13U;

    hdr_base = offset + ((rec_id == BGL_SCN_TAXISIGN_FSX || is_p3dv5) ? 16U : 0U);
    if (hdr_base + 32U > rec_end) {
        return BGL_OK;
    }
    if (dg_mseek(fm, (dg_s64)(hdr_base + 28U), SEEK_SET) != 0 ||
        bgl_mget_s32(fm, &sign_count) != 0 || sign_count <= 0) {
        return BGL_OK;
    }

    pos = hdr_base + 32U;
    for (j = 0; j < sign_count && pos + min_entry <= rec_end; ++j) {
        float            fx;
        float            fy;
        float            fz = 0.0f;
        dg_u32           alt_flags = 0;
        dg_u16           hdg_raw;
        dg_u16           hdg_pad = 0;
        dg_u8            sz_code;
        dg_u8            just;
        bgl_taxiway_sign ts;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            dg_mgetfloat(fm, &fx) != 0 ||
            dg_mgetfloat(fm, &fy) != 0) {
            break;
        }
        if (is_p3dv5) {
            if (dg_mgetfloat(fm, &fz) != 0 ||
                dg_mget4(fm, &alt_flags) != 0 ||
                dg_mget2(fm, &hdg_raw) != 0 ||
                dg_mget2(fm, &hdg_pad) != 0 ||
                dg_mget1(fm, &sz_code) != 0 ||
                dg_mget1(fm, &just) != 0) {
                break;
            }
            (void)alt_flags;
            (void)hdg_pad;
        } else {
            if (dg_mget2(fm, &hdg_raw) != 0 ||
                dg_mget1(fm, &sz_code) != 0 ||
                dg_mget1(fm, &just) != 0) {
                break;
            }
        }

        sbuf_clear(sc->tmp_name);
        if (bgl_read_bounded_cstr(fm, rec_end, sc->tmp_name) != 0) {
            break;
        }

        memset(&ts, 0, sizeof(ts));
        ts.file_offset   = pos;
        bgl_cartesian_offset(base_lat, base_lon, (double)fx, (double)fy,
                             &ts.lat, &ts.lon);
        if (is_p3dv5) {
            ts.has_alt = 1;
            ts.alt_m   = (double)fz;
        }
        ts.heading       = ((double)hdg_raw * 360.0) / 65535.0;
        ts.size_code     = sz_code;
        ts.justification = just;
        ts.label         = sc->tmp_name;

        if (sc->cb.on_taxiway_sign != NULL) {
            if (sc->cb.on_taxiway_sign(&ts, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }

        pos = dg_mtell(fm);
        /* Taxiway sign entries are padded to an even byte offset from record start */
        if (((pos - offset) & 1U) != 0U) {
            ++pos;
        }
    }

    return BGL_OK;
}

/* =========================================================================
 * ModelData Section (0x002B)
 * ========================================================================= */

int bgl_decode_model_chunk(bgl_scanner *sc, dg_filemap *fm,
                           size_t count, size_t offset, size_t length)
{
    size_t pos = offset;
    size_t end = offset + length;
    size_t i;

    for (i = 0; i < count && pos + 24 <= end; ++i, pos += 24U) {
        bgl_model_data mdl;
        dg_u32         rel_off;
        dg_u32         mdl_len;
        size_t         abs_off;

        if (dg_mseek(fm, (dg_s64)pos, SEEK_SET) != 0 ||
            bgl_guid_read(fm, &mdl.guid) != 0 ||
            dg_mget4(fm, &rel_off) != 0 ||
            dg_mget4(fm, &mdl_len) != 0) {
            break;
        }

        abs_off = offset + (size_t)rel_off;
        if (abs_off + (size_t)mdl_len > dg_msize(fm)) {
            bgl_warn(sc, "ModelData entry %lu out of bounds (off=0x%lX len=%lu)",
                     (unsigned long)i, (unsigned long)abs_off, (unsigned long)mdl_len);
            continue;
        }

        mdl.file_offset   = abs_off;
        mdl.friendly_name = (sc->cfg.objlib != NULL)
                            ? bgl_objlib_lookup(sc->cfg.objlib, &mdl.guid)
                            : NULL;
        mdl.mdl_bytes     = dg_mdata(fm) + abs_off;
        mdl.mdl_size      = (size_t)mdl_len;
        mdl.is_gltf       = (mdl.mdl_size >= 12U &&
                             memcmp(mdl.mdl_bytes, "RIFF", 4) == 0 &&
                             memcmp(mdl.mdl_bytes + 8, "GLTF", 4) == 0) ? 1 : 0;
        if (mdl.is_gltf) {
            bgl_note_sim(sc, BGL_SIM_MSFS2020);
        }

        ++sc->stats.models;
        if (sc->cb.on_model_data != NULL) {
            if (sc->cb.on_model_data(&mdl, sc->user_ctx) != 0) {
                return BGL_ERR_ABORTED;
            }
        }
    }

    return BGL_OK;
}
