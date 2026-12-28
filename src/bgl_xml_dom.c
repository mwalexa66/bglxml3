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
 * @file bgl_xml_dom.c
 * @brief SAX consumer populating a libdglib XML DOM (@c dom_tree / @c xml_node)
 *        and serializing BGLComp-compliant XML via slab-pooled @c sbuf.
 */

#include "bgl_xml_dom.h"
#include "bgl_tables.h"
#include "bgl_coord.h"
#include <math.h>

#define BGL_XML_MAX_PROLOG 8
#define BGL_XML_MAX_DEPTH  16

struct bgl_xml_doc {
    bgl_xml_options opts;
    xml_node       *prolog[BGL_XML_MAX_PROLOG];
    size_t          prolog_count;
    dom_tree       *tree;
    xml_node       *stack[BGL_XML_MAX_DEPTH];
    size_t          depth;
    xml_node       *cur_aprons;    /* Grouped <Aprons> child under current <Airport> */
    xml_node       *cur_painted;   /* Grouped <PaintedElements> child under current <Airport> */
    double          cur_apt_alt_m; /* Reference altitude of current <Airport> */
};

static int allow_p3dv4_attrs(const bgl_xml_doc *doc)
{
    return (doc->opts.target_format == BGL_SIM_AUTO ||
            doc->opts.target_format >= BGL_SIM_P3DV4);
}

static int allow_p3dv5_attrs(const bgl_xml_doc *doc)
{
    return (doc->opts.target_format == BGL_SIM_AUTO ||
            doc->opts.target_format >= BGL_SIM_P3DV5);
}

static void set_attr_guid(bgl_xml_doc *doc, xml_node *elem,
                          const char *name, const bgl_guid *guid)
{
    char gbuf[48];
    bgl_guid_format_fsx(guid, gbuf, sizeof(gbuf));
    xml_set_attr(doc->tree, elem, name, gbuf);
}

/* =========================================================================
 * Internal DOM Construction Helpers
 * ========================================================================= */

static xml_node *cur_parent(const bgl_xml_doc *doc)
{
    if (doc == NULL || doc->depth == 0) {
        return NULL;
    }
    return doc->stack[doc->depth - 1U];
}

static xml_node *add_elem(bgl_xml_doc *doc, const char *tag)
{
    xml_node *parent = cur_parent(doc);
    xml_node *node;

    if (parent == NULL) {
        return NULL;
    }
    node = xml_new_element(tag);
    if (node == NULL) {
        return NULL;
    }
    if (dom_append_child(doc->tree, parent, node) == NULL) {
        xml_freenode(node);
        return NULL;
    }
    return node;
}

static xml_node *push_elem(bgl_xml_doc *doc, const char *tag)
{
    xml_node *node;

    if (doc->depth >= BGL_XML_MAX_DEPTH) {
        return NULL;
    }
    node = add_elem(doc, tag);
    if (node == NULL) {
        return NULL;
    }
    doc->stack[doc->depth++] = node;
    return node;
}

static void pop_elem(bgl_xml_doc *doc)
{
    if (doc != NULL && doc->depth > 1U) {
        --doc->depth;
        doc->stack[doc->depth] = NULL;
    }
}

static int add_comment(bgl_xml_doc *doc, const char *text)
{
    xml_node *parent = cur_parent(doc);
    xml_node *node;

    if (parent == NULL || text == NULL) {
        return 0;
    }
    node = xml_new_comment(text);
    if (node == NULL) {
        return -1;
    }
    if (dom_append_child(doc->tree, parent, node) == NULL) {
        xml_freenode(node);
        return -1;
    }
    return 0;
}

static void add_offset_comment(bgl_xml_doc *doc, const char *kind, size_t off)
{
    char buf[96];

    if (doc->opts.terse) {
        return;
    }
    sprintf(buf, " %s, offset 0x%08lX (%lu) ",
            kind, (unsigned long)off, (unsigned long)off);
    add_comment(doc, buf);
}

static void set_attr_dbl(bgl_xml_doc *doc, xml_node *elem,
                         const char *name, const char *fmt, double val)
{
    char buf[64];
    sprintf(buf, fmt, val);
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_long(bgl_xml_doc *doc, xml_node *elem,
                          const char *name, long val)
{
    char buf[32];
    sprintf(buf, "%ld", val);
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_ulong(bgl_xml_doc *doc, xml_node *elem,
                           const char *name, unsigned long val)
{
    char buf[32];
    sprintf(buf, "%lu", val);
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_coord(bgl_xml_doc *doc, xml_node *elem,
                           const char *name, double deg)
{
    char buf[48];
    bgl_format_coord(deg, doc->opts.latlon_dms, buf, sizeof(buf));
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_alt(bgl_xml_doc *doc, xml_node *elem,
                         const char *name, double alt_m)
{
    char buf[48];
    bgl_format_alt(alt_m, doc->opts.alt_feet, buf, sizeof(buf));
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_dim(bgl_xml_doc *doc, xml_node *elem,
                         const char *name, double dim_m)
{
    char buf[48];
    bgl_format_dim(dim_m, doc->opts.alt_feet, buf, sizeof(buf));
    xml_set_attr(doc->tree, elem, name, buf);
}

static void set_attr_range(bgl_xml_doc *doc, xml_node *elem,
                           const char *name, double rng_m)
{
    char buf[48];
    bgl_format_range(rng_m, doc->opts.range_nm, buf, sizeof(buf));
    xml_set_attr(doc->tree, elem, name, buf);
}

/* =========================================================================
 * ModelData Binary Extraction Helper (Narrow & Wide)
 * ========================================================================= */

static void write_model_file(bgl_xml_doc *doc, const char *base_name,
                             int is_gltf,
                             const unsigned char *bytes, size_t len)
{
    FILE *fp = NULL;
    const char *ext = is_gltf ? ".gltf.bin" : ".mdl";

    if (!doc->opts.extract_models || bytes == NULL || len == 0) {
        return;
    }

#if defined(_WIN32) || defined(_WIN64)
    if (doc->opts.model_dir_w != NULL) {
        sbuf_w *fname_w;
        sbuf_w *full_w;
        size_t  need;

        fname_w = sbuf_from_utf8_w(base_name);
        if (fname_w == NULL) {
            return;
        }
        sbuf_append_cstr_w(fname_w, is_gltf ? L".gltf.bin" : L".mdl");

        need = dg_path_combine_buf_w(doc->opts.model_dir_w,
                                     sbuf_cstr_w(fname_w), 0, NULL, 0);
        full_w = sbuf_init_w(need + 1U);
        if (full_w != NULL) {
            dg_path_combine_buf_w(doc->opts.model_dir_w,
                                  sbuf_cstr_w(fname_w), 0,
                                  sbuf_data_w(full_w), need + 1U);
            fp = _wfopen(sbuf_cstr_w(full_w), L"wb");
            if (fp != NULL) {
                fwrite(bytes, 1, len, fp);
                fclose(fp);
            } else if (doc->opts.logger != NULL) {
                dg_log_warning(doc->opts.logger, "Could not write model %s%s",
                               base_name, ext);
            }
            sbuf_kill_w(full_w);
        }
        sbuf_kill_w(fname_w);
        return;
    }
#endif

    {
        sbuf  *fname = sbuf_from_cstr(base_name);
        sbuf  *full  = NULL;
        size_t need;

        if (fname == NULL) {
            return;
        }
        sbuf_append_cstr(fname, ext);
        if (doc->opts.model_dir != NULL && doc->opts.model_dir[0] != '\0') {
            need = dg_path_combine_buf(doc->opts.model_dir,
                                       sbuf_cstr(fname), 0, NULL, 0);
            full = sbuf_init(need + 1U);
            if (full != NULL) {
                dg_path_combine_buf(doc->opts.model_dir,
                                    sbuf_cstr(fname), 0,
                                    sbuf_data(full), need + 1U);
            }
        } else {
            full = sbuf_clone(fname);
        }

        if (full != NULL) {
            fp = fopen(sbuf_cstr(full), "wb");
            if (fp != NULL) {
                fwrite(bytes, 1, len, fp);
                fclose(fp);
            } else if (doc->opts.logger != NULL) {
                dg_log_warning(doc->opts.logger, "Could not write model: %s",
                               sbuf_cstr(full));
            }
            sbuf_kill(full);
        }
        sbuf_kill(fname);
    }
}

/* =========================================================================
 * SAX Callbacks Populating the libdglib XML DOM
 * ========================================================================= */

static int cb_section_start(const bgl_section_info *sec, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         buf[192];

    if (doc->opts.terse) {
        return 0;
    }
    sprintf(buf,
            " Section type: 0x%08lX, offset: 0x%08lX, groups: %lu, table: 0x%08lX ",
            (unsigned long)sec->type, (unsigned long)sec->group_offset,
            (unsigned long)sec->group_count, (unsigned long)sec->table_size);
    add_comment(doc, buf);
    return 0;
}

static int cb_subsection(const bgl_subsection_info *sub, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         buf[160];

    if (doc->opts.terse) {
        return 0;
    }
    sprintf(buf,
            " LatInfo: 0x%08lX, offset: 0x%08lX, length: 0x%08lX, count: %lu ",
            (unsigned long)sub->qmid_id, (unsigned long)sub->data_offset,
            (unsigned long)sub->data_size, (unsigned long)sub->record_count);
    add_comment(doc, buf);
    return 0;
}

static int cb_vor(const bgl_vor *vor, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "VOR", vor->file_offset);
    el = push_elem(doc, "Vor");
    if (el == NULL) {
        return -1;
    }

    set_attr_coord(doc, el, "lat", vor->lat);
    set_attr_coord(doc, el, "lon", vor->lon);
    set_attr_alt(doc, el, "alt", vor->alt_m);
    xml_set_attr(doc->tree, el, "type", bgl_str_vor_type(vor->vor_type));
    set_attr_dbl(doc, el, "frequency", "%.3f", vor->freq_mhz);
    set_attr_dbl(doc, el, "magvar", "%.2f", vor->magvar);
    set_attr_range(doc, el, "range", vor->range_m);
    xml_set_attr(doc->tree, el, "region", vor->region);
    xml_set_attr(doc->tree, el, "ident", vor->ident);
    xml_set_attr(doc->tree, el, "name", (vor->name != NULL) ? sbuf_cstr(vor->name) : "");
    xml_set_attr(doc->tree, el, "dme", bgl_str_bool(vor->has_dme));
    xml_set_attr(doc->tree, el, "dmeOnly", bgl_str_bool(vor->dme_only));

    if (vor->has_dme) {
        xml_node *dme = add_elem(doc, "Dme");
        if (dme != NULL) {
            set_attr_coord(doc, dme, "lat", vor->dme.lat);
            set_attr_coord(doc, dme, "lon", vor->dme.lon);
            set_attr_alt(doc, dme, "alt", vor->dme.alt_m);
            set_attr_range(doc, dme, "range", vor->dme.range_m);
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_ndb(const bgl_ndb *ndb, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "NDB", ndb->file_offset);
    el = add_elem(doc, "Ndb");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type", bgl_str_ndb_type(ndb->ndb_type));
    xml_set_attr(doc->tree, el, "name", (ndb->name != NULL) ? sbuf_cstr(ndb->name) : "");
    set_attr_coord(doc, el, "lat", ndb->lat);
    set_attr_coord(doc, el, "lon", ndb->lon);
    set_attr_alt(doc, el, "alt", ndb->alt_m);
    set_attr_dbl(doc, el, "frequency", "%.2f", ndb->freq_khz);
    set_attr_range(doc, el, "range", ndb->range_m);
    set_attr_dbl(doc, el, "magvar", "%.2f", ndb->magvar);
    xml_set_attr(doc->tree, el, "region", ndb->region);
    xml_set_attr(doc->tree, el, "ident", ndb->ident);
    return 0;
}

static int cb_marker(const bgl_marker *mkb, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "Marker", mkb->file_offset);
    el = add_elem(doc, "Marker");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type", bgl_str_marker_type(mkb->marker_type));
    set_attr_coord(doc, el, "lat", mkb->lat);
    set_attr_coord(doc, el, "lon", mkb->lon);
    set_attr_alt(doc, el, "alt", mkb->alt_m);
    set_attr_dbl(doc, el, "heading", "%.2f", mkb->heading);
    xml_set_attr(doc->tree, el, "region", mkb->region);
    xml_set_attr(doc->tree, el, "ident", mkb->ident);
    return 0;
}

static int cb_waypoint(const bgl_waypoint *wpt, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    size_t       i;

    add_offset_comment(doc, "Waypoint", wpt->file_offset);
    el = push_elem(doc, "Waypoint");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", wpt->lat);
    set_attr_coord(doc, el, "lon", wpt->lon);
    xml_set_attr(doc->tree, el, "waypointType", bgl_str_wpt_type(wpt->wpt_type));
    set_attr_dbl(doc, el, "magvar", "%.2f", wpt->magvar);
    xml_set_attr(doc->tree, el, "waypointRegion", wpt->region);
    xml_set_attr(doc->tree, el, "waypointIdent", wpt->ident);

    for (i = 0; i < wpt->route_count; ++i) {
        const bgl_route *rt = &wpt->routes[i];
        xml_node        *rel = push_elem(doc, "Route");
        if (rel == NULL) {
            pop_elem(doc);
            return -1;
        }
        xml_set_attr(doc->tree, rel, "routeType", bgl_str_route_type(rt->route_type));
        xml_set_attr(doc->tree, rel, "name", rt->name);

        if (rt->has_prev) {
            xml_node *p = add_elem(doc, "Previous");
            if (p != NULL) {
                xml_set_attr(doc->tree, p, "waypointType", "UNNAMED");
                xml_set_attr(doc->tree, p, "waypointRegion", rt->prev_region);
                xml_set_attr(doc->tree, p, "waypointIdent", rt->prev_ident);
                set_attr_dbl(doc, p, "altitudeMinimum", "%.3f", rt->prev_alt_m);
            }
        }
        if (rt->has_next) {
            xml_node *n = add_elem(doc, "Next");
            if (n != NULL) {
                xml_set_attr(doc->tree, n, "waypointType", "UNNAMED");
                xml_set_attr(doc->tree, n, "waypointRegion", rt->next_region);
                xml_set_attr(doc->tree, n, "waypointIdent", rt->next_ident);
                set_attr_dbl(doc, n, "altitudeMinimum", "%.3f", rt->next_alt_m);
            }
        }
        pop_elem(doc);
    }

    pop_elem(doc);
    return 0;
}

static int cb_boundary_start(const bgl_boundary *bdry, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "Boundary", bdry->file_offset);
    if (bdry->has_com) {
        char buf[160];
        sprintf(buf, " Center %s, Freq: %.3f ",
                (bdry->com_name != NULL) ? sbuf_cstr(bdry->com_name) : "",
                bdry->com_freq_mhz);
        add_comment(doc, buf);
    }

    el = push_elem(doc, "Boundary");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type", bgl_str_boundary_type(bdry->boundary_type));
    if (bdry->name != NULL && !sbuf_is_empty(bdry->name)) {
        xml_set_attr(doc->tree, el, "name", sbuf_cstr(bdry->name));
    }
    return 0;
}

static void set_bdry_alt_attrs(bgl_xml_doc *doc, xml_node *el,
                               const bgl_boundary *bdry)
{
    xml_set_attr(doc->tree, el, "minimumAltitudeType",
                 bgl_str_boundary_alt_type(bdry->min_alt_type));
    xml_set_attr(doc->tree, el, "maximumAltitudeType",
                 bgl_str_boundary_alt_type(bdry->max_alt_type));
    set_attr_alt(doc, el, "altitudeMinimum", bdry->min_alt_m);
    set_attr_alt(doc, el, "altitudeMaximum", bdry->max_alt_m);
}

static int cb_boundary_elem(const bgl_boundary *bdry,
                            const bgl_boundary_elem *elem, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    switch (elem->kind) {
        case BGL_BDRY_START:
            el = add_elem(doc, "BoundaryStart");
            if (el != NULL) {
                set_bdry_alt_attrs(doc, el, bdry);
                set_attr_coord(doc, el, "lat", elem->lat);
                set_attr_coord(doc, el, "lon", elem->lon);
            }
            break;
        case BGL_BDRY_LINE:
            el = add_elem(doc, "Line");
            if (el != NULL) {
                set_attr_coord(doc, el, "lat", elem->lat);
                set_attr_coord(doc, el, "lon", elem->lon);
            }
            break;
        case BGL_BDRY_ORIGIN:
            el = add_elem(doc, "Origin");
            if (el != NULL) {
                set_attr_coord(doc, el, "lat", elem->lat);
                set_attr_coord(doc, el, "lon", elem->lon);
            }
            break;
        case BGL_BDRY_ARC_CW:
        case BGL_BDRY_ARC_CCW:
            el = add_elem(doc, "Arc");
            if (el != NULL) {
                xml_set_attr(doc->tree, el, "type",
                             (elem->kind == BGL_BDRY_ARC_CW) ? "CLOCKWISE" : "COUNTER_CLOCKWISE");
                set_attr_ulong(doc, el, "index", (unsigned long)elem->index);
                set_attr_coord(doc, el, "lat", elem->lat);
                set_attr_coord(doc, el, "lon", elem->lon);
            }
            break;
        case BGL_BDRY_CIRCLE:
            el = add_elem(doc, "Circle");
            if (el != NULL) {
                set_bdry_alt_attrs(doc, el, bdry);
                set_attr_ulong(doc, el, "index", (unsigned long)elem->index);
                set_attr_range(doc, el, "radius", elem->radius_m);
            }
            break;
        default:
            break;
    }
    return 0;
}

static int cb_boundary_end(const bgl_boundary *bdry, void *ctx)
{
    (void)bdry;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_geopol_start(const bgl_geopol *gp, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "Geopol", gp->file_offset);
    if (!doc->opts.terse) {
        char buf[160];
        sprintf(buf, " Bounds: lon [%.4f .. %.4f], lat [%.4f .. %.4f] ",
                gp->min_lon, gp->max_lon, gp->min_lat, gp->max_lat);
        add_comment(doc, buf);
    }

    el = push_elem(doc, "Geopol");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type", gp->is_boundary ? "BOUNDARY" : "COASTLINE");
    return 0;
}

static int cb_geopol_vertex(double lat, double lon, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "Vertex");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", lat);
    set_attr_coord(doc, el, "lon", lon);
    return 0;
}

static int cb_geopol_end(const bgl_geopol *gp, void *ctx)
{
    (void)gp;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_exclusion(const bgl_exclusion *exc, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "ExclusionRectangle", exc->file_offset);
    el = add_elem(doc, "ExclusionRectangle");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "latitudeMinimum", exc->lat_min);
    set_attr_coord(doc, el, "latitudeMaximum", exc->lat_max);
    set_attr_coord(doc, el, "longitudeMinimum", exc->lon_min);
    set_attr_coord(doc, el, "longitudeMaximum", exc->lon_max);

    if ((exc->flags & 0x00FFU) == BGL_EXC_ALL ||
        (exc->flags & BGL_EXC_MSFS_ALL) != 0U) {
        xml_set_attr(doc->tree, el, "excludeAllObjects", "TRUE");
    } else {
        xml_set_attr(doc->tree, el, "excludeAllObjects", "FALSE");
        xml_set_attr(doc->tree, el, "excludeBeaconObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_BEACON) != 0U));
        xml_set_attr(doc->tree, el, "excludeEffectObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_EFFECT) != 0U));
        xml_set_attr(doc->tree, el, "excludeGenericBuildingObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_BUILDING) != 0U));
        xml_set_attr(doc->tree, el, "excludeLibraryObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_LIBOBJ) != 0U));
        xml_set_attr(doc->tree, el, "excludeTaxiwaySignObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_TAXIWAY_SIGN) != 0U));
        xml_set_attr(doc->tree, el, "excludeTriggerObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_TRIGGER) != 0U));
        xml_set_attr(doc->tree, el, "excludeWindSockObjects",
                     bgl_str_bool((exc->flags & BGL_EXC_WINDSOCK) != 0U));
        if ((exc->flags & BGL_EXC_EXTRUSION_BRIDGE) != 0U) {
            xml_set_attr(doc->tree, el, "excludeExtrusionBridgeObjects", "TRUE");
        }
    }
    return 0;
}

static int cb_timezone(const bgl_timezone *tz, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "TimeZone", tz->file_offset);
    el = add_elem(doc, "TimeZone");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "latitudeMinimum", tz->lat_min);
    set_attr_coord(doc, el, "latitudeMaximum", tz->lat_max);
    set_attr_coord(doc, el, "longitudeMinimum", tz->lon_min);
    set_attr_coord(doc, el, "longitudeMaximum", tz->lon_max);
    set_attr_long(doc, el, "timedeviation", (long)tz->time_deviation);
    set_attr_ulong(doc, el, "priority", (unsigned long)tz->priority);

    if (tz->is_fsx) {
        if (tz->dst_start_doy >= 1U && tz->dst_start_doy <= 366U &&
            tz->dst_end_doy >= 1U && tz->dst_end_doy <= 366U) {
            set_attr_long(doc, el, "daylightSavingsTimeShift",
                          (long)tz->dst_time_shift);
            set_attr_ulong(doc, el, "daylightSavingsStartDayOfYearBase",
                           (unsigned long)tz->dst_start_doy);
            xml_set_attr(doc->tree, el, "daylightSavingsStartDayOfWeek",
                         bgl_str_day_of_week(tz->dst_start_dow));
            set_attr_ulong(doc, el, "daylightSavingsEndDayOfYearBase",
                           (unsigned long)tz->dst_end_doy);
            xml_set_attr(doc->tree, el, "daylightSavingsEndDayOfWeek",
                         bgl_str_day_of_week(tz->dst_end_dow));
        } else {
            xml_set_attr(doc->tree, el, "daylightSavings", "NONE");
        }
    } else {
        xml_set_attr(doc->tree, el, "daylightSavings",
                     bgl_str_dst_region(tz->dst_region));
    }
    return 0;
}

static int cb_model_data(const bgl_model_data *mdl, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         guid_fsx[48];
    char         guid_fs9[40];
    char         cmt[96];
    const char  *base_name;
    sbuf        *src_file;
    xml_node    *el;

    bgl_guid_format_fsx(&mdl->guid, guid_fsx, sizeof(guid_fsx));
    bgl_guid_format_fs9(&mdl->guid, guid_fs9, sizeof(guid_fs9));
    base_name = (mdl->friendly_name != NULL && !sbuf_is_empty(mdl->friendly_name))
                ? sbuf_cstr(mdl->friendly_name) : guid_fs9;

    sprintf(cmt, mdl->is_gltf ? " guid=\"%s\" (MSFS glTF) " : " guid=\"%s\" ", guid_fsx);
    add_comment(doc, cmt);

    src_file = sbuf_from_cstr(base_name);
    if (src_file == NULL) {
        return -1;
    }
    sbuf_append_cstr(src_file, mdl->is_gltf ? ".gltf.bin" : ".mdl");

    el = add_elem(doc, "ModelData");
    if (el != NULL) {
        xml_set_attr(doc->tree, el, "sourceFile", sbuf_cstr(src_file));
    }
    sbuf_kill(src_file);

    write_model_file(doc, base_name, mdl->is_gltf, mdl->mdl_bytes, mdl->mdl_size);
    return 0;
}

/* =========================================================================
 * SceneryObject Callbacks
 * ========================================================================= */

static int cb_scenery_obj_start(const bgl_scenery_obj *obj, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "SceneryObject", obj->file_offset);
    el = push_elem(doc, "SceneryObject");
    if (el == NULL) {
        return -1;
    }
    if (obj->has_instance_id) {
        char inst[48];
        bgl_guid_format_fsx(&obj->instance_id, inst, sizeof(inst));
        xml_set_attr(doc->tree, el, "instanceId", inst);
    }
    set_attr_coord(doc, el, "lat", obj->lat);
    set_attr_coord(doc, el, "lon", obj->lon);
    set_attr_alt(doc, el, "alt", obj->alt_m);
    xml_set_attr(doc->tree, el, "altitudeIsAgl", bgl_str_bool(obj->alt_is_agl));
    set_attr_dbl(doc, el, "pitch", "%.2f", obj->pitch);
    set_attr_dbl(doc, el, "bank", "%.2f", obj->bank);
    set_attr_dbl(doc, el, "heading", "%.2f", obj->heading);
    xml_set_attr(doc->tree, el, "imageComplexity", bgl_str_complexity(obj->complexity));
    return 0;
}

static int cb_library_obj(const bgl_library_obj *lib, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         guid_str[48];
    xml_node    *el;

    if (lib->friendly_name != NULL && !sbuf_is_empty(lib->friendly_name)) {
        sbuf *cmt = sbuf_from_cstr(" Object: ");
        if (cmt != NULL) {
            sbuf_append_sbuf(cmt, lib->friendly_name);
            sbuf_append_char(cmt, ' ');
            add_comment(doc, sbuf_cstr(cmt));
            sbuf_kill(cmt);
        }
    }

    if (lib->is_fsx) {
        bgl_guid_format_fsx(&lib->guid, guid_str, sizeof(guid_str));
    } else {
        bgl_guid_format_fs9(&lib->guid, guid_str, sizeof(guid_str));
    }

    el = add_elem(doc, "LibraryObject");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "name", guid_str);
    set_attr_dbl(doc, el, "scale", "%.2f", lib->scale);

    if (lib->attached.present) {
        xml_node *att = push_elem(doc, "AttachedObject");
        if (att != NULL) {
            xml_set_attr(doc->tree, att, "attachpointName",
                         (lib->attached.attachpoint_name != NULL)
                         ? sbuf_cstr(lib->attached.attachpoint_name) : "");
            set_attr_dbl(doc, att, "pitch", "%.2f", lib->attached.pitch);
            set_attr_dbl(doc, att, "bank", "%.2f", lib->attached.bank);
            set_attr_dbl(doc, att, "heading", "%.2f", lib->attached.heading);
            if (lib->attached.has_beacon) {
                xml_node *bcn = add_elem(doc, "Beacon");
                if (bcn != NULL) {
                    xml_set_attr(doc->tree, bcn, "type",
                                 bgl_str_beacon_type(lib->attached.beacon_civilian_or_mil));
                    xml_set_attr(doc->tree, bcn, "baseType",
                                 bgl_str_beacon_base(lib->attached.beacon_base_type));
                }
            }
            pop_elem(doc);
        }
    }
    return 0;
}

static int cb_windsock(const bgl_windsock *ws, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    xml_node    *pc;
    xml_node    *sc;

    el = push_elem(doc, "Windsock");
    if (el == NULL) {
        return -1;
    }
    set_attr_dbl(doc, el, "poleHeight", "%.2f", ws->pole_height);
    set_attr_dbl(doc, el, "sockLength", "%.2f", ws->sock_length);
    xml_set_attr(doc->tree, el, "lighted", bgl_str_bool(ws->lighted));

    pc = add_elem(doc, "PoleColor");
    if (pc != NULL) {
        set_attr_ulong(doc, pc, "red",   (unsigned long)ws->pole_color.r);
        set_attr_ulong(doc, pc, "blue",  (unsigned long)ws->pole_color.b);
        set_attr_ulong(doc, pc, "green", (unsigned long)ws->pole_color.g);
    }
    sc = add_elem(doc, "SockColor");
    if (sc != NULL) {
        set_attr_ulong(doc, sc, "red",   (unsigned long)ws->sock_color.r);
        set_attr_ulong(doc, sc, "blue",  (unsigned long)ws->sock_color.b);
        set_attr_ulong(doc, sc, "green", (unsigned long)ws->sock_color.g);
    }
    pop_elem(doc);
    return 0;
}

static int cb_effect(const bgl_effect *fx, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "Effect");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "effectName",
                 (fx->effect_name != NULL) ? sbuf_cstr(fx->effect_name) : "");
    if (fx->effect_params != NULL && !sbuf_is_empty(fx->effect_params)) {
        xml_set_attr(doc->tree, el, "effectParams", sbuf_cstr(fx->effect_params));
    }
    return 0;
}

static void add_fuel_children(bgl_xml_doc *doc, dg_u32 fuel_mask)
{
    size_t i;
    size_t n = bgl_fuel_type_count();

    for (i = 0; i < n; ++i) {
        const char *avail = bgl_fuel_availability(fuel_mask, i);
        if (avail != NULL) {
            xml_node *f = add_elem(doc, "Fuel");
            if (f != NULL) {
                xml_set_attr(doc->tree, f, "type", bgl_fuel_type_name(i));
                xml_set_attr(doc->tree, f, "availability", avail);
            }
        }
    }
}

static int cb_trigger(const bgl_trigger *trig, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    size_t       i;

    el = push_elem(doc, "Trigger");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type",
                 (trig->trigger_type == BGL_TRIGGER_REFUEL_REPAIR)
                 ? "REFUEL_REPAIR" : "WEATHER");
    set_attr_dbl(doc, el, "triggerHeight", "%.2f", trig->trigger_height);

    if (trig->trigger_type == BGL_TRIGGER_REFUEL_REPAIR) {
        add_fuel_children(doc, trig->fuel_mask);
    } else {
        xml_node *wd = add_elem(doc, "TriggerWeatherData");
        if (wd != NULL) {
            xml_set_attr(doc->tree, wd, "type",
                         bgl_str_weather_type(trig->weather_type));
            set_attr_dbl(doc, wd, "heading", "%.2f", trig->weather_heading);
            set_attr_dbl(doc, wd, "scalar", "%.2f", trig->weather_scalar);
        }
    }

    for (i = 0; i < trig->vertex_count; ++i) {
        xml_node *v = add_elem(doc, "Vertex");
        if (v != NULL) {
            set_attr_dbl(doc, v, "biasX", "%.2f", trig->vertices[i].bias_x);
            set_attr_dbl(doc, v, "biasZ", "%.2f", trig->vertices[i].bias_z);
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_building(const bgl_building *b, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    xml_node    *sub = NULL;

    el = push_elem(doc, "GenericBuilding");
    if (el == NULL) {
        return -1;
    }
    set_attr_dbl(doc, el, "scale", "%.2f", b->scale);
    set_attr_ulong(doc, el, "bottomTexture", (unsigned long)b->bottom_texture);
    set_attr_ulong(doc, el, "roofTexture",   (unsigned long)b->roof_texture);
    set_attr_ulong(doc, el, "topTexture",    (unsigned long)b->top_texture);
    set_attr_ulong(doc, el, "windowTexture", (unsigned long)b->window_texture);

    if (b->subtype == BGL_BLDG_FLAT_ROOF || b->subtype == BGL_BLDG_PEAKED_ROOF ||
        b->subtype == BGL_BLDG_RIDGE_ROOF || b->subtype == BGL_BLDG_SLANT_ROOF) {
        const char *rtype = "FLAT";
        if (b->subtype == BGL_BLDG_PEAKED_ROOF) {
            rtype = "PEAKED";
        } else if (b->subtype == BGL_BLDG_RIDGE_ROOF) {
            rtype = "RIDGE";
        } else if (b->subtype == BGL_BLDG_SLANT_ROOF) {
            rtype = "SLANT";
        }

        sub = add_elem(doc, "RectangularBuilding");
        if (sub != NULL) {
            xml_set_attr(doc->tree, sub, "roofType", rtype);
            set_attr_ulong(doc, sub, "sizeX",               (unsigned long)b->size_x);
            set_attr_ulong(doc, sub, "sizeZ",               (unsigned long)b->size_z);
            set_attr_ulong(doc, sub, "sizeBottomY",         (unsigned long)b->size_bottom_y);
            set_attr_ulong(doc, sub, "textureIndexBottomX", (unsigned long)b->tex_idx_bottom_x);
            set_attr_ulong(doc, sub, "textureIndexBottomZ", (unsigned long)b->tex_idx_bottom_z);
            set_attr_ulong(doc, sub, "sizeWindowY",         (unsigned long)b->size_window_y);
            set_attr_ulong(doc, sub, "textureIndexWindowX", (unsigned long)b->tex_idx_window_x);
            set_attr_ulong(doc, sub, "textureIndexWindowY", (unsigned long)b->tex_idx_window_y);
            set_attr_ulong(doc, sub, "textureIndexWindowZ", (unsigned long)b->tex_idx_window_z);
            set_attr_ulong(doc, sub, "sizeTopY",            (unsigned long)b->size_top_y);
            set_attr_ulong(doc, sub, "textureIndexTopX",    (unsigned long)b->tex_idx_top_x);
            set_attr_ulong(doc, sub, "textureIndexTopZ",    (unsigned long)b->tex_idx_top_z);
            set_attr_ulong(doc, sub, "textureIndexRoofX",   (unsigned long)b->tex_idx_roof_x);
            set_attr_ulong(doc, sub, "textureIndexRoofZ",   (unsigned long)b->tex_idx_roof_z);

            if (b->subtype == BGL_BLDG_PEAKED_ROOF) {
                set_attr_ulong(doc, sub, "sizeRoofY",         (unsigned long)b->size_roof_y);
                set_attr_ulong(doc, sub, "textureIndexRoofY", (unsigned long)b->tex_idx_roof_y);
            } else if (b->subtype == BGL_BLDG_RIDGE_ROOF || b->subtype == BGL_BLDG_SLANT_ROOF) {
                set_attr_ulong(doc, sub, "sizeRoofY",          (unsigned long)b->size_roof_y);
                set_attr_ulong(doc, sub, "gableTexture",       (unsigned long)b->gable_texture);
                set_attr_ulong(doc, sub, "textureIndexGableY", (unsigned long)b->tex_idx_gable_y);
                set_attr_ulong(doc, sub, "textureIndexGableZ", (unsigned long)b->tex_idx_gable_z);
                if (b->subtype == BGL_BLDG_SLANT_ROOF) {
                    set_attr_ulong(doc, sub, "faceTexture",       (unsigned long)b->face_texture);
                    set_attr_ulong(doc, sub, "textureIndexFaceX", (unsigned long)b->tex_idx_face_x);
                    set_attr_ulong(doc, sub, "textureIndexFaceY", (unsigned long)b->tex_idx_face_y);
                }
            }
        }
    } else if (b->subtype == BGL_BLDG_PYRAMIDAL) {
        sub = add_elem(doc, "PyramidalBuilding");
        if (sub != NULL) {
            set_attr_ulong(doc, sub, "sizeX",               (unsigned long)b->size_x);
            set_attr_ulong(doc, sub, "sizeZ",               (unsigned long)b->size_z);
            set_attr_ulong(doc, sub, "sizeTopX",            (unsigned long)b->size_top_x);
            set_attr_ulong(doc, sub, "sizeTopZ",            (unsigned long)b->size_top_z);
            set_attr_ulong(doc, sub, "sizeBottomY",         (unsigned long)b->size_bottom_y);
            set_attr_ulong(doc, sub, "textureIndexBottomX", (unsigned long)b->tex_idx_bottom_x);
            set_attr_ulong(doc, sub, "textureIndexBottomZ", (unsigned long)b->tex_idx_bottom_z);
            set_attr_ulong(doc, sub, "sizeWindowY",         (unsigned long)b->size_window_y);
            set_attr_ulong(doc, sub, "textureIndexWindowX", (unsigned long)b->tex_idx_window_x);
            set_attr_ulong(doc, sub, "textureIndexWindowY", (unsigned long)b->tex_idx_window_y);
            set_attr_ulong(doc, sub, "textureIndexWindowZ", (unsigned long)b->tex_idx_window_z);
            set_attr_ulong(doc, sub, "sizeTopY",            (unsigned long)b->size_top_y);
            set_attr_ulong(doc, sub, "textureIndexTopX",    (unsigned long)b->tex_idx_top_x);
            set_attr_ulong(doc, sub, "textureIndexTopZ",    (unsigned long)b->tex_idx_top_z);
            set_attr_ulong(doc, sub, "textureIndexRoofX",   (unsigned long)b->tex_idx_roof_x);
            set_attr_ulong(doc, sub, "textureIndexRoofZ",   (unsigned long)b->tex_idx_roof_z);
        }
    } else if (b->subtype == BGL_BLDG_MULTISIDED) {
        sub = add_elem(doc, "MultiSidedBuilding");
        if (sub != NULL) {
            set_attr_ulong(doc, sub, "buildingSides",       (unsigned long)b->sides_count);
            set_attr_ulong(doc, sub, "sizeX",               (unsigned long)b->size_x);
            set_attr_ulong(doc, sub, "sizeZ",               (unsigned long)b->size_z);
            set_attr_ulong(doc, sub, "sizeBottomY",         (unsigned long)b->size_bottom_y);
            set_attr_ulong(doc, sub, "textureIndexBottomX", (unsigned long)b->tex_idx_bottom_x);
            set_attr_ulong(doc, sub, "sizeWindowY",         (unsigned long)b->size_window_y);
            set_attr_ulong(doc, sub, "textureIndexWindowX", (unsigned long)b->tex_idx_window_x);
            set_attr_ulong(doc, sub, "textureIndexWindowY", (unsigned long)b->tex_idx_window_y);
            set_attr_ulong(doc, sub, "sizeTopY",            (unsigned long)b->size_top_y);
            set_attr_ulong(doc, sub, "textureIndexTopX",    (unsigned long)b->tex_idx_top_x);
            set_attr_ulong(doc, sub, "sizeRoofY",           (unsigned long)b->size_roof_y);
            set_attr_ulong(doc, sub, "textureIndexRoofX",   (unsigned long)b->tex_idx_roof_x);
            set_attr_ulong(doc, sub, "textureIndexRoofZ",   (unsigned long)b->tex_idx_roof_z);
            xml_set_attr(doc->tree, sub, "textureIndexRoofY", "256");
            xml_set_attr(doc->tree, sub, "smoothing", "TRUE");
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_sim_object(const bgl_sim_obj *sim, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "SimObject");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "containerTitle",
                 (sim->container_title != NULL) ? sbuf_cstr(sim->container_title) : "");
    set_attr_dbl(doc, el, "scale", "%.2f", sim->scale);
    return 0;
}

static int cb_scenery_obj_end(const bgl_scenery_obj *obj, void *ctx)
{
    (void)obj;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

/* =========================================================================
 * Airport Hierarchy Callbacks
 * ========================================================================= */

static int cb_airport_start(const bgl_airport *apt, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "Airport", apt->file_offset);
    el = push_elem(doc, "Airport");
    if (el == NULL) {
        return -1;
    }
    doc->cur_aprons    = NULL;
    doc->cur_painted   = NULL;
    doc->cur_apt_alt_m = apt->alt_m;

    xml_set_attr(doc->tree, el, "ident", apt->ident);
    xml_set_attr(doc->tree, el, "name", (apt->name != NULL) ? sbuf_cstr(apt->name) : "");
    set_attr_coord(doc, el, "lat", apt->lat);
    set_attr_coord(doc, el, "lon", apt->lon);
    set_attr_dbl(doc, el, "magvar", "%.2f", apt->magvar);
    set_attr_alt(doc, el, "alt", apt->alt_m);
    if (apt->is_fsx && apt->traffic_scalar > 0.0 &&
        doc->opts.target_format != BGL_SIM_FS9) {
        set_attr_dbl(doc, el, "trafficScalar", "%.2f", apt->traffic_scalar);
    }
    if (apt->city != NULL && !sbuf_is_empty(apt->city)) {
        xml_set_attr(doc->tree, el, "city", sbuf_cstr(apt->city));
    }
    if (apt->state != NULL && !sbuf_is_empty(apt->state)) {
        xml_set_attr(doc->tree, el, "state", sbuf_cstr(apt->state));
    }
    if (apt->country != NULL && !sbuf_is_empty(apt->country)) {
        xml_set_attr(doc->tree, el, "country", sbuf_cstr(apt->country));
    }
    if (apt->region != NULL && !sbuf_is_empty(apt->region)) {
        xml_set_attr(doc->tree, el, "region", sbuf_cstr(apt->region));
    }
    return 0;
}

static int cb_tower_start(const bgl_tower *twr, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = push_elem(doc, "Tower");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", twr->lat);
    set_attr_coord(doc, el, "lon", twr->lon);
    set_attr_alt(doc, el, "alt", twr->alt_m);
    return 0;
}

static int cb_tower_end(const bgl_tower *twr, void *ctx)
{
    (void)twr;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_delete_airport(const bgl_delete_airport *del, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    size_t       i;

    el = push_elem(doc, "DeleteAirport");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "deleteAllApproaches",
                 bgl_str_bool((del->flags & BGL_DEL_APPROACHES) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllApronLights",
                 bgl_str_bool((del->flags & BGL_DEL_APRON_LIGHTS) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllAprons",
                 bgl_str_bool((del->flags & BGL_DEL_APRONS) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllFrequencies",
                 bgl_str_bool((del->flags & BGL_DEL_FREQUENCIES) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllHelipads",
                 bgl_str_bool((del->flags & BGL_DEL_HELIPADS) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllRunways",
                 bgl_str_bool((del->flags & BGL_DEL_RUNWAYS) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllStarts",
                 bgl_str_bool((del->flags & BGL_DEL_STARTS) != 0U));
    xml_set_attr(doc->tree, el, "deleteAllTaxiways",
                 bgl_str_bool((del->flags & BGL_DEL_TAXIWAYS) != 0U));
    if (del->is_fsx || (del->flags & 0x0F00U) != 0U) {
        xml_set_attr(doc->tree, el, "deleteAllBlastFences",
                     bgl_str_bool((del->flags & BGL_DEL_BLAST_FENCES) != 0U));
        xml_set_attr(doc->tree, el, "deleteAllBoundaryFences",
                     bgl_str_bool((del->flags & BGL_DEL_BOUNDARY_FENCES) != 0U));
        xml_set_attr(doc->tree, el, "deleteAllJetways",
                     bgl_str_bool((del->flags & BGL_DEL_JETWAYS) != 0U));
        xml_set_attr(doc->tree, el, "deleteAllControlTowers",
                     bgl_str_bool((del->flags & BGL_DEL_CONTROL_TOWERS) != 0U));
    }

    for (i = 0; i < del->runway_count; ++i) {
        char      num[16];
        xml_node *r = add_elem(doc, "DeleteRunway");
        if (r != NULL) {
            bgl_format_rwy_number(del->runways[i].number, num, sizeof(num));
            xml_set_attr(doc->tree, r, "surface", bgl_str_surface(del->runways[i].surface));
            xml_set_attr(doc->tree, r, "number", num);
            xml_set_attr(doc->tree, r, "designator",
                         bgl_str_designator(del->runways[i].designator));
        }
    }
    for (i = 0; i < del->start_count; ++i) {
        char      num[16];
        xml_node *s = add_elem(doc, "DeleteStart");
        if (s != NULL) {
            bgl_format_rwy_number(del->starts[i].number, num, sizeof(num));
            xml_set_attr(doc->tree, s, "type", bgl_str_start_type(del->starts[i].start_type));
            xml_set_attr(doc->tree, s, "number", num);
            xml_set_attr(doc->tree, s, "designator",
                         bgl_str_designator(del->starts[i].designator));
        }
    }
    for (i = 0; i < del->freq_count; ++i) {
        xml_node *f = add_elem(doc, "DeleteFrequency");
        if (f != NULL) {
            set_attr_dbl(doc, f, "frequency", "%.3f", del->freqs[i].freq_mhz);
            xml_set_attr(doc->tree, f, "type", bgl_str_com_type(del->freqs[i].com_type));
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_services(dg_u32 fuel_mask, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    if (push_elem(doc, "Services") == NULL) {
        return -1;
    }
    add_fuel_children(doc, fuel_mask);
    pop_elem(doc);
    return 0;
}

static int cb_com(const bgl_com *com, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;

    add_offset_comment(doc, "Com", com->file_offset);
    el = add_elem(doc, "Com");
    if (el == NULL) {
        return -1;
    }
    set_attr_dbl(doc, el, "frequency", "%.3f", com->freq_mhz);
    xml_set_attr(doc->tree, el, "type", bgl_str_com_type(com->com_type));
    xml_set_attr(doc->tree, el, "name", (com->name != NULL) ? sbuf_cstr(com->name) : "");
    return 0;
}

static int cb_runway_start(const bgl_runway *rwy, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el;
    char         num[16];

    add_offset_comment(doc, "Runway", rwy->file_offset);
    el = push_elem(doc, "Runway");
    if (el == NULL) {
        return -1;
    }

    set_attr_coord(doc, el, "lat", rwy->lat);
    set_attr_coord(doc, el, "lon", rwy->lon);
    set_attr_alt(doc, el, "alt", rwy->alt_m);
    xml_set_attr(doc->tree, el, "surface", bgl_str_surface(rwy->surface));
    set_attr_dbl(doc, el, "heading", "%.2f", rwy->heading);
    set_attr_dim(doc, el, "length", rwy->length_m);
    set_attr_dim(doc, el, "width", rwy->width_m);

    bgl_format_rwy_number(rwy->primary_number, num, sizeof(num));
    xml_set_attr(doc->tree, el, "number", num);
    if (rwy->primary_designator != 0U || rwy->secondary_designator != 0U) {
        xml_set_attr(doc->tree, el, "primaryDesignator",
                     bgl_str_designator(rwy->primary_designator));
        xml_set_attr(doc->tree, el, "secondaryDesignator",
                     bgl_str_designator(rwy->secondary_designator));
    } else {
        xml_set_attr(doc->tree, el, "designator", "NONE");
    }

    set_attr_dim(doc, el, "patternAltitude", rwy->pattern_alt_m);
    xml_set_attr(doc->tree, el, "primaryTakeoff",
                 bgl_str_yesno((rwy->pattern_flags & BGL_PAT_NO_PRIM_TAKEOFF) == 0U));
    xml_set_attr(doc->tree, el, "primaryLanding",
                 bgl_str_yesno((rwy->pattern_flags & BGL_PAT_NO_PRIM_LANDING) == 0U));
    xml_set_attr(doc->tree, el, "primaryPattern",
                 (rwy->pattern_flags & BGL_PAT_PRIMARY_RIGHT) ? "RIGHT" : "LEFT");
    xml_set_attr(doc->tree, el, "secondaryTakeoff",
                 bgl_str_yesno((rwy->pattern_flags & BGL_PAT_NO_SEC_TAKEOFF) == 0U));
    xml_set_attr(doc->tree, el, "secondaryLanding",
                 bgl_str_yesno((rwy->pattern_flags & BGL_PAT_NO_SEC_LANDING) == 0U));
    xml_set_attr(doc->tree, el, "secondaryPattern",
                 (rwy->pattern_flags & BGL_PAT_SECONDARY_RIGHT) ? "RIGHT" : "LEFT");
    if (rwy->transparent && allow_p3dv4_attrs(doc)) {
        xml_set_attr(doc->tree, el, "transparent", "TRUE");
    }
    if (rwy->has_material_set && allow_p3dv4_attrs(doc)) {
        set_attr_guid(doc, el, "materialSet", &rwy->material_set);
    }

    if (rwy->markings != 0U) {
        xml_node *m = add_elem(doc, "Markings");
        if (m != NULL) {
            xml_set_attr(doc->tree, m, "edges",
                         bgl_str_bool((rwy->markings & BGL_MARK_EDGES) != 0U));
            xml_set_attr(doc->tree, m, "threshold",
                         bgl_str_bool((rwy->markings & BGL_MARK_THRESHOLD) != 0U));
            xml_set_attr(doc->tree, m, "fixedDistance",
                         bgl_str_bool((rwy->markings & BGL_MARK_FIXED_DIST) != 0U));
            xml_set_attr(doc->tree, m, "touchdown",
                         bgl_str_bool((rwy->markings & BGL_MARK_TOUCHDOWN) != 0U));
            xml_set_attr(doc->tree, m, "dashes",
                         bgl_str_bool((rwy->markings & BGL_MARK_DASHES) != 0U));
            xml_set_attr(doc->tree, m, "ident",
                         bgl_str_bool((rwy->markings & BGL_MARK_IDENT) != 0U));
            xml_set_attr(doc->tree, m, "precision",
                         bgl_str_bool((rwy->markings & BGL_MARK_PRECISION) != 0U));
            xml_set_attr(doc->tree, m, "edgePavement",
                         bgl_str_bool((rwy->markings & BGL_MARK_EDGE_PAVEMENT) != 0U));
            xml_set_attr(doc->tree, m, "singleEnd",
                         bgl_str_bool((rwy->markings & BGL_MARK_SINGLE_END) != 0U));
            xml_set_attr(doc->tree, m, "primaryClosed",
                         bgl_str_bool((rwy->markings & BGL_MARK_PRIMARY_CLOSED) != 0U));
            xml_set_attr(doc->tree, m, "secondaryClosed",
                         bgl_str_bool((rwy->markings & BGL_MARK_SECONDARY_CLOSED) != 0U));
            xml_set_attr(doc->tree, m, "primaryStol",
                         bgl_str_bool((rwy->markings & BGL_MARK_PRIMARY_STOL) != 0U));
            xml_set_attr(doc->tree, m, "secondaryStol",
                         bgl_str_bool((rwy->markings & BGL_MARK_SECONDARY_STOL) != 0U));
        }
    }

    if (rwy->lights != 0U) {
        xml_node *l = add_elem(doc, "Lights");
        if (l != NULL) {
            static const char * const lvl[4] = { "NONE", "LOW", "MEDIUM", "HIGH" };
            unsigned int ctr = (unsigned int)((rwy->lights & BGL_RWY_LIGHT_CENTER_MASK) >> 2);
            unsigned int edg = (unsigned int)(rwy->lights & BGL_RWY_LIGHT_EDGE_MASK);
            if (ctr != 0U) {
                xml_set_attr(doc->tree, l, "center", lvl[ctr]);
            }
            if (edg != 0U) {
                xml_set_attr(doc->tree, l, "edge", lvl[edg]);
            }
            xml_set_attr(doc->tree, l, "centerRed",
                         bgl_str_bool((rwy->lights & BGL_RWY_LIGHT_CENTER_RED) != 0U));
        }
    }

    return 0;
}

static int cb_runway_ext(const bgl_runway_ext *ext, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    const char  *tag = "OffsetThreshold";
    xml_node    *el;

    if (ext->rec_id == BGL_REC_BLASTPAD_PRIM || ext->rec_id == BGL_REC_BLASTPAD_SEC) {
        tag = "BlastPad";
    } else if (ext->rec_id == BGL_REC_OVERRUN_PRIM || ext->rec_id == BGL_REC_OVERRUN_SEC) {
        tag = "Overrun";
    }

    el = add_elem(doc, tag);
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "end", ext->is_secondary ? "SECONDARY" : "PRIMARY");
    set_attr_dim(doc, el, "length", ext->length_m);
    set_attr_dim(doc, el, "width", ext->width_m);
    xml_set_attr(doc->tree, el, "surface", bgl_str_surface(ext->surface));
    return 0;
}

static int cb_approach_lights(const bgl_approach_lights *al, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "ApproachLights");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "end", al->is_secondary ? "SECONDARY" : "PRIMARY");
    xml_set_attr(doc->tree, el, "system", bgl_str_applight_system(al->system));
    set_attr_ulong(doc, el, "strobes", (unsigned long)al->strobes);
    xml_set_attr(doc->tree, el, "reil", bgl_str_bool(al->reil));
    xml_set_attr(doc->tree, el, "touchdown", bgl_str_bool(al->touchdown));
    xml_set_attr(doc->tree, el, "endLights", bgl_str_bool(al->end_lights));
    return 0;
}

static int cb_vasi(const bgl_vasi *vasi, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "Vasi");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "end", vasi->is_secondary ? "SECONDARY" : "PRIMARY");
    xml_set_attr(doc->tree, el, "side", vasi->is_right_side ? "RIGHT" : "LEFT");
    xml_set_attr(doc->tree, el, "type", bgl_str_vasi_type(vasi->vasi_type));
    set_attr_dim(doc, el, "biasX", vasi->bias_x_m);
    set_attr_dim(doc, el, "biasZ", vasi->bias_z_m);
    set_attr_dim(doc, el, "spacing", vasi->spacing_m);
    set_attr_dbl(doc, el, "pitch", "%.2f", vasi->pitch);
    return 0;
}

static int cb_ils(const bgl_ils *ils, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = push_elem(doc, "Ils");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", ils->lat);
    set_attr_coord(doc, el, "lon", ils->lon);
    set_attr_alt(doc, el, "alt", ils->alt_m);
    set_attr_dbl(doc, el, "heading", "%.2f", ils->heading);
    set_attr_dbl(doc, el, "frequency", "%.3f", ils->freq_mhz);
    xml_set_attr(doc->tree, el, "end", ils->is_secondary ? "SECONDARY" : "PRIMARY");
    xml_set_attr(doc->tree, el, "backCourse", bgl_str_bool(ils->back_course));
    set_attr_range(doc, el, "range", ils->range_m);
    set_attr_dbl(doc, el, "magvar", "%.2f", ils->magvar);
    xml_set_attr(doc->tree, el, "ident", ils->ident);
    set_attr_dbl(doc, el, "width", "%.2f", ils->width);
    xml_set_attr(doc->tree, el, "name", (ils->name != NULL) ? sbuf_cstr(ils->name) : "");

    if (ils->has_gs) {
        xml_node *gs = add_elem(doc, "GlideSlope");
        if (gs != NULL) {
            set_attr_coord(doc, gs, "lat", ils->gs.lat);
            set_attr_coord(doc, gs, "lon", ils->gs.lon);
            set_attr_alt(doc, gs, "alt", ils->gs.alt_m);
            set_attr_dbl(doc, gs, "pitch", "%.2f", ils->gs.pitch);
            set_attr_range(doc, gs, "range", ils->gs.range_m);
        }
    }
    if (ils->has_dme) {
        xml_node *dme = add_elem(doc, "Dme");
        if (dme != NULL) {
            set_attr_coord(doc, dme, "lat", ils->dme.lat);
            set_attr_coord(doc, dme, "lon", ils->dme.lon);
            set_attr_alt(doc, dme, "alt", ils->dme.alt_m);
            set_attr_range(doc, dme, "range", ils->dme.range_m);
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_runway_end(const bgl_runway *rwy, void *ctx)
{
    (void)rwy;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_start(const bgl_start *st, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         num[16];
    xml_node    *el;

    add_offset_comment(doc, "Start", st->file_offset);
    el = add_elem(doc, "Start");
    if (el == NULL) {
        return -1;
    }
    bgl_format_rwy_number(st->number, num, sizeof(num));
    xml_set_attr(doc->tree, el, "type", bgl_str_start_type(st->start_type));
    set_attr_coord(doc, el, "lat", st->lat);
    set_attr_coord(doc, el, "lon", st->lon);
    set_attr_alt(doc, el, "alt", st->alt_m);
    set_attr_dbl(doc, el, "heading", "%.2f", st->heading);
    xml_set_attr(doc->tree, el, "number", num);
    xml_set_attr(doc->tree, el, "designator", bgl_str_designator(st->designator));
    return 0;
}

static int cb_helipad(const bgl_helipad *heli, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "Helipad");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", heli->lat);
    set_attr_coord(doc, el, "lon", heli->lon);
    set_attr_alt(doc, el, "alt", heli->alt_m);
    xml_set_attr(doc->tree, el, "surface", bgl_str_surface(heli->surface));
    set_attr_dbl(doc, el, "heading", "%.2f", heli->heading);
    set_attr_dim(doc, el, "length", heli->length_m);
    set_attr_dim(doc, el, "width", heli->width_m);
    xml_set_attr(doc->tree, el, "closed", bgl_str_bool(heli->closed));
    xml_set_attr(doc->tree, el, "transparent", bgl_str_bool(heli->transparent));
    xml_set_attr(doc->tree, el, "type", bgl_str_heli_type(heli->heli_type));
    return 0;
}

static int cb_apron(const bgl_apron *apron, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *ap_el;
    size_t       i;

    if (doc->cur_aprons == NULL) {
        doc->cur_aprons = add_elem(doc, "Aprons");
        if (doc->cur_aprons == NULL) {
            return -1;
        }
    }

    ap_el = xml_new_element("Apron");
    if (ap_el == NULL || dom_append_child(doc->tree, doc->cur_aprons, ap_el) == NULL) {
        xml_freenode(ap_el);
        return -1;
    }
    xml_set_attr(doc->tree, ap_el, "surface", bgl_str_surface(apron->surface));
    xml_set_attr(doc->tree, ap_el, "drawSurface", bgl_str_bool(apron->draw_surface));
    xml_set_attr(doc->tree, ap_el, "drawDetail", bgl_str_bool(apron->draw_detail));
    if (apron->has_material_set && allow_p3dv4_attrs(doc)) {
        set_attr_guid(doc, ap_el, "materialSet", &apron->material_set);
    }
    if (apron->has_alt && allow_p3dv5_attrs(doc) &&
        fabs(apron->alt_m - doc->cur_apt_alt_m) > 0.05) {
        set_attr_alt(doc, ap_el, "alt", apron->alt_m);
    }

    for (i = 0; i < apron->vertex_count; ++i) {
        xml_node *v = xml_new_element("Vertex");
        if (v != NULL && dom_append_child(doc->tree, ap_el, v) != NULL) {
            set_attr_coord(doc, v, "lat", apron->vertices[i].lat);
            set_attr_coord(doc, v, "lon", apron->vertices[i].lon);
        } else {
            xml_freenode(v);
        }
    }
    return 0;
}

static int cb_painted_line(const bgl_painted_line *line, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *pl_el;
    size_t       i;

    if (doc->cur_painted == NULL) {
        doc->cur_painted = add_elem(doc, "PaintedElements");
        if (doc->cur_painted == NULL) {
            return -1;
        }
    }

    pl_el = xml_new_element("PaintedLine");
    if (pl_el == NULL || dom_append_child(doc->tree, doc->cur_painted, pl_el) == NULL) {
        xml_freenode(pl_el);
        return -1;
    }

    for (i = 0; i < line->vertex_count; ++i) {
        xml_node *v = xml_new_element("Vertex");
        if (v != NULL && dom_append_child(doc->tree, pl_el, v) != NULL) {
            set_attr_coord(doc, v, "lat", line->vertices[i].lat);
            set_attr_coord(doc, v, "lon", line->vertices[i].lon);
        } else {
            xml_freenode(v);
        }
    }
    return 0;
}

static int cb_apron_edge_lights(const bgl_apron_edge_lights *lights, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    size_t       c;

    add_offset_comment(doc, "ApronEdgeLights", lights->file_offset);
    if (push_elem(doc, "ApronEdgeLights") == NULL) {
        return -1;
    }
    for (c = 0; c < lights->chain_count; ++c) {
        size_t i;
        if (push_elem(doc, "EdgeLights") == NULL) {
            pop_elem(doc);
            return -1;
        }
        for (i = 0; i < lights->chains[c].vertex_count; ++i) {
            xml_node *v = add_elem(doc, "Vertex");
            if (v != NULL) {
                set_attr_coord(doc, v, "lat", lights->chains[c].vertices[i].lat);
                set_attr_coord(doc, v, "lon", lights->chains[c].vertices[i].lon);
            }
        }
        pop_elem(doc);
    }
    pop_elem(doc);
    return 0;
}

static int cb_taxiway_point(const bgl_taxiway_point *pt, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "TaxiwayPoint");
    if (el == NULL) {
        return -1;
    }
    set_attr_ulong(doc, el, "index", (unsigned long)pt->index);
    xml_set_attr(doc->tree, el, "type", bgl_str_twp_type(pt->point_type));
    xml_set_attr(doc->tree, el, "orientation",
                 (pt->orientation == 1U) ? "REVERSE" : "FORWARD");
    set_attr_coord(doc, el, "lat", pt->lat);
    set_attr_coord(doc, el, "lon", pt->lon);
    if (pt->has_alt && allow_p3dv5_attrs(doc) &&
        fabs(pt->alt_m - doc->cur_apt_alt_m) > 0.05) {
        set_attr_alt(doc, el, "alt", pt->alt_m);
    }
    return 0;
}

static int cb_taxiway_parking(const bgl_taxiway_parking *pk, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         pname[24];
    xml_node    *el = add_elem(doc, "TaxiwayParking");
    if (el == NULL) {
        return -1;
    }
    bgl_format_parking_name(pk->park_name, pname, sizeof(pname));

    set_attr_ulong(doc, el, "index", (unsigned long)pk->index);
    set_attr_coord(doc, el, "lat", pk->lat);
    set_attr_coord(doc, el, "lon", pk->lon);
    if (pk->has_alt && allow_p3dv5_attrs(doc) &&
        fabs(pk->alt_m - doc->cur_apt_alt_m) > 0.05) {
        set_attr_alt(doc, el, "alt", pk->alt_m);
    }
    set_attr_dbl(doc, el, "heading", "%.2f", pk->heading);
    set_attr_dim(doc, el, "radius", pk->radius_m);
    xml_set_attr(doc->tree, el, "type", bgl_str_parking_type(pk->park_type));
    xml_set_attr(doc->tree, el, "name", pname);
    set_attr_ulong(doc, el, "number", (unsigned long)pk->number);
    xml_set_attr(doc->tree, el, "pushBack", bgl_str_pushback(pk->pushback));

    if (pk->is_fsx) {
        static const char * const tee_names[4] = {
            "teeOffset1", "teeOffset2", "teeOffset3", "teeOffset4"
        };
        int t;
        for (t = 0; t < 4; ++t) {
            if (pk->tee_offset[t] > 0.0) {
                set_attr_dbl(doc, el, tee_names[t], "%.2f", pk->tee_offset[t]);
            }
        }
    }
    if (pk->airline_codes != NULL && !sbuf_is_empty(pk->airline_codes)) {
        xml_set_attr(doc->tree, el, "airlineCodes", sbuf_cstr(pk->airline_codes));
    }
    return 0;
}

static int cb_taxi_name(const bgl_taxi_name *tn, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "TaxiName");
    if (el == NULL) {
        return -1;
    }
    set_attr_ulong(doc, el, "index", (unsigned long)tn->index);
    xml_set_attr(doc->tree, el, "name", tn->name);
    return 0;
}

static int cb_taxiway_path(const bgl_taxiway_path *tp, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = add_elem(doc, "TaxiwayPath");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "type", bgl_str_tpath_type(tp->path_type));
    set_attr_ulong(doc, el, "start", (unsigned long)tp->start_idx);
    set_attr_ulong(doc, el, "end", (unsigned long)tp->end_idx);
    set_attr_dim(doc, el, "width", tp->width_m);
    set_attr_long(doc, el, "weightLimit", tp->weight_limit);
    xml_set_attr(doc->tree, el, "drawSurface", bgl_str_bool(tp->draw_surface));
    xml_set_attr(doc->tree, el, "drawDetail", bgl_str_bool(tp->draw_detail));
    xml_set_attr(doc->tree, el, "surface", bgl_str_surface(tp->surface));

    if (tp->path_type == 2U) { /* RUNWAY */
        char num[16];
        bgl_format_rwy_number(tp->number_or_name, num, sizeof(num));
        xml_set_attr(doc->tree, el, "number", num);
        xml_set_attr(doc->tree, el, "designator", bgl_str_designator(tp->designator));
    } else {
        set_attr_ulong(doc, el, "name", (unsigned long)tp->number_or_name);
    }

    xml_set_attr(doc->tree, el, "centerLine", bgl_str_bool(tp->center_line));
    xml_set_attr(doc->tree, el, "centerLineLighted", bgl_str_bool(tp->center_line_lighted));
    xml_set_attr(doc->tree, el, "leftEdge", bgl_str_tpath_edge(tp->left_edge));
    xml_set_attr(doc->tree, el, "leftEdgeLighted", bgl_str_bool(tp->left_edge_lighted));
    xml_set_attr(doc->tree, el, "rightEdge", bgl_str_tpath_edge(tp->right_edge));
    xml_set_attr(doc->tree, el, "rightEdgeLighted", bgl_str_bool(tp->right_edge_lighted));
    if (tp->has_material_set && allow_p3dv4_attrs(doc)) {
        set_attr_guid(doc, el, "materialSet", &tp->material_set);
    }
    return 0;
}

static int cb_taxiway_sign(const bgl_taxiway_sign *ts, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         szbuf[16];
    xml_node    *el;

    add_offset_comment(doc, "TaxiwaySign", ts->file_offset);
    el = add_elem(doc, "TaxiwaySign");
    if (el == NULL) {
        return -1;
    }
    set_attr_coord(doc, el, "lat", ts->lat);
    set_attr_coord(doc, el, "lon", ts->lon);
    if (ts->has_alt && allow_p3dv5_attrs(doc) &&
        fabs(ts->alt_m - doc->cur_apt_alt_m) > 0.05) {
        set_attr_alt(doc, el, "alt", ts->alt_m);
    }
    set_attr_dbl(doc, el, "heading", "%.2f", ts->heading);
    sprintf(szbuf, "SIZE%u", (unsigned int)((ts->size_code >= 1U && ts->size_code <= 5U)
                                            ? ts->size_code : 3U));
    xml_set_attr(doc->tree, el, "size", szbuf);
    xml_set_attr(doc->tree, el, "justification", bgl_str_designator(ts->justification));
    xml_set_attr(doc->tree, el, "label", (ts->label != NULL) ? sbuf_cstr(ts->label) : "");
    return 0;
}

static void append_legs_nodes(bgl_xml_doc *doc, const char *wrapper_tag,
                              const bgl_leg *legs, size_t count)
{
    static const char * const alt_dtors[4] = { "A", "+", "-", "B" };
    size_t i;

    if (push_elem(doc, wrapper_tag) == NULL) {
        return;
    }

    for (i = 0; i < count; ++i) {
        const bgl_leg *lg = &legs[i];
        dg_u16         mask = bgl_leg_attr_mask(lg->leg_type);
        xml_node      *el;

        if (mask == 0U) {
            continue;
        }
        el = add_elem(doc, "Leg");
        if (el == NULL) {
            break;
        }
        xml_set_attr(doc->tree, el, "type", bgl_str_leg_type(lg->leg_type));

        if (mask & BGL_LEG_ATTR_FIXTYPE) {
            xml_set_attr(doc->tree, el, "fixType", bgl_str_fix_type(lg->fix_type));
        }
        if (mask & BGL_LEG_ATTR_FIXREGION) {
            xml_set_attr(doc->tree, el, "fixRegion", lg->fix_region);
        }
        if (mask & BGL_LEG_ATTR_FIXIDENT) {
            xml_set_attr(doc->tree, el, "fixIdent", lg->fix_ident);
        }
        if (mask & BGL_LEG_ATTR_FLYOVER) {
            xml_set_attr(doc->tree, el, "flyOver",
                         bgl_str_yesno((lg->flags & BGL_LEG_FLAG_FLY_OVER) != 0U));
        }
        if (mask & BGL_LEG_ATTR_TURNDIRECTION) {
            const char *td = "E";
            if (lg->turn_direction == 1U) {
                td = "L";
            } else if (lg->turn_direction == 2U) {
                td = "R";
            }
            xml_set_attr(doc->tree, el, "turnDirection", td);
        }
        if (mask & BGL_LEG_ATTR_RECTYPE) {
            xml_set_attr(doc->tree, el, "recommendedType", bgl_str_fix_type(lg->rec_type));
        }
        if ((mask & BGL_LEG_ATTR_RECREGION) && lg->rec_region[0] != '\0') {
            xml_set_attr(doc->tree, el, "recommendedRegion", lg->rec_region);
        }
        if ((mask & BGL_LEG_ATTR_RECIDENT) && lg->rec_ident[0] != '\0') {
            xml_set_attr(doc->tree, el, "recommendedIdent", lg->rec_ident);
        }
        if (mask & BGL_LEG_ATTR_THETA) {
            set_attr_dbl(doc, el, "theta", "%.4f", lg->theta);
        }
        if (mask & BGL_LEG_ATTR_RHO) {
            set_attr_dbl(doc, el, "rho", "%.4f", lg->rho);
        }
        if (mask & BGL_LEG_ATTR_COURSE) {
            set_attr_dbl(doc, el,
                         (lg->flags & BGL_LEG_FLAG_TRUE_COURSE)
                         ? "trueCourse" : "magneticCourse",
                         "%.2f", lg->course);
        }
        if (mask & BGL_LEG_ATTR_TIME_OR_DIST) {
            if (lg->flags & BGL_LEG_FLAG_TIME) {
                set_attr_dbl(doc, el, "time", "%.2f", lg->time_or_dist);
            } else {
                set_attr_range(doc, el, "distance", lg->time_or_dist);
            }
        }
        if ((mask & BGL_LEG_ATTR_ALT_DESC) &&
            lg->alt_descriptor >= 1U && lg->alt_descriptor <= 4U) {
            xml_set_attr(doc->tree, el, "altitudeDescriptor",
                         alt_dtors[lg->alt_descriptor - 1U]);
        }
        if (mask & BGL_LEG_ATTR_ALT1) {
            set_attr_dim(doc, el, "altitude1", lg->altitude1_m);
        }
        if (mask & BGL_LEG_ATTR_ALT2) {
            set_attr_dim(doc, el, "altitude2", lg->altitude2_m);
        }
    }

    pop_elem(doc);
}

static int cb_approach_start(const bgl_approach *appr, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         num[16];
    char         suf[2];
    xml_node    *el;

    add_offset_comment(doc, "Approach", appr->file_offset);
    el = push_elem(doc, "Approach");
    if (el == NULL) {
        return -1;
    }
    bgl_format_rwy_number(appr->runway_number, num, sizeof(num));
    suf[0] = appr->suffix;
    suf[1] = '\0';

    xml_set_attr(doc->tree, el, "type", bgl_str_approach_type(appr->approach_type));
    xml_set_attr(doc->tree, el, "runway", num);
    xml_set_attr(doc->tree, el, "designator", bgl_str_designator(appr->designator));
    xml_set_attr(doc->tree, el, "suffix", suf);
    xml_set_attr(doc->tree, el, "gpsOverlay", bgl_str_bool(appr->gps_overlay));
    xml_set_attr(doc->tree, el, "fixType", bgl_str_fix_type(appr->fix_type));
    xml_set_attr(doc->tree, el, "fixRegion", appr->fix_region);
    xml_set_attr(doc->tree, el, "fixIdent", appr->fix_ident);
    set_attr_dim(doc, el, "altitude", appr->altitude_m);
    set_attr_dbl(doc, el, "heading", "%.2f", appr->heading);
    set_attr_dim(doc, el, "missedAltitude", appr->missed_altitude_m);
    return 0;
}

static int cb_approach_legs(bgl_leg_list_kind kind,
                            const bgl_leg *legs, size_t count, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    const char  *tag = (kind == BGL_LEGS_MISSED) ? "MissedApproachLegs" : "ApproachLegs";
    append_legs_nodes(doc, tag, legs, count);
    return 0;
}

static int cb_transition(const bgl_transition *trans, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    xml_node    *el = push_elem(doc, "Transition");
    if (el == NULL) {
        return -1;
    }
    xml_set_attr(doc->tree, el, "transitionType",
                 (trans->trans_type == BGL_TRANS_TYPE_DME) ? "DME" : "FULL");
    xml_set_attr(doc->tree, el, "fixType", bgl_str_fix_type(trans->fix_type));
    xml_set_attr(doc->tree, el, "fixRegion", trans->fix_region);
    xml_set_attr(doc->tree, el, "fixIdent", trans->fix_ident);
    set_attr_dim(doc, el, "altitude", trans->altitude_m);

    if (trans->dme_arc.present) {
        xml_node *arc = add_elem(doc, "DmeArc");
        if (arc != NULL) {
            set_attr_ulong(doc, arc, "radial", (unsigned long)trans->dme_arc.radial);
            set_attr_range(doc, arc, "distance", trans->dme_arc.distance_m);
            xml_set_attr(doc->tree, arc, "dmeRegion", trans->dme_arc.dme_region);
            xml_set_attr(doc->tree, arc, "dmeIdent", trans->dme_arc.dme_ident);
        }
    }

    if (trans->leg_count > 0) {
        append_legs_nodes(doc, "TransitionLegs", trans->legs, trans->leg_count);
    }

    pop_elem(doc);
    return 0;
}

static int cb_approach_end(const bgl_approach *appr, void *ctx)
{
    (void)appr;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_fence(const bgl_fence *fence, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         inst_str[48];
    char         prof_str[48];
    xml_node    *el;
    size_t       i;

    el = push_elem(doc, fence->is_boundary_fence ? "BoundaryFence" : "BlastFence");
    if (el == NULL) {
        return -1;
    }
    bgl_guid_format_fsx(&fence->instance_id, inst_str, sizeof(inst_str));
    bgl_guid_format_fsx(&fence->profile_id,  prof_str, sizeof(prof_str));
    xml_set_attr(doc->tree, el, "instanceId", inst_str);
    xml_set_attr(doc->tree, el, "profile", prof_str);

    for (i = 0; i < fence->vertex_count; ++i) {
        xml_node *v = add_elem(doc, "Vertex");
        if (v != NULL) {
            set_attr_coord(doc, v, "lat", fence->vertices[i].lat);
            set_attr_coord(doc, v, "lon", fence->vertices[i].lon);
        }
    }

    pop_elem(doc);
    return 0;
}

static int cb_jetway_start(const bgl_jetway *jw, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    char         gname[24];
    xml_node    *el;

    add_offset_comment(doc, "Jetway", jw->file_offset);
    el = push_elem(doc, "Jetway");
    if (el == NULL) {
        return -1;
    }
    bgl_format_parking_name(jw->gate_name, gname, sizeof(gname));
    xml_set_attr(doc->tree, el, "gateName", gname);
    set_attr_ulong(doc, el, "parkingNumber", (unsigned long)jw->parking_number);
    return 0;
}

static int cb_jetway_end(const bgl_jetway *jw, void *ctx)
{
    (void)jw;
    pop_elem((bgl_xml_doc *)ctx);
    return 0;
}

static int cb_airport_end(const bgl_airport *apt, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    (void)apt;
    doc->cur_aprons  = NULL;
    doc->cur_painted = NULL;
    pop_elem(doc);
    return 0;
}

static int cb_unknown_record(const bgl_unknown_rec *unk, void *ctx)
{
    bgl_xml_doc *doc = (bgl_xml_doc *)ctx;
    sbuf        *cmt;
    size_t       i;
    size_t       cap;

    if (doc->opts.terse) {
        return 0;
    }
    cmt = sbuf_init(256);
    if (cmt == NULL) {
        return 0;
    }
    sbuf_append_fmt(cmt, " Unknown record 0x%04X at 0x%08lX (len=%lu): ",
                    (unsigned int)unk->rec_id,
                    (unsigned long)unk->file_offset,
                    (unsigned long)unk->length);
    cap = (unk->length < 64U) ? unk->length : 64U;
    for (i = 0; i < cap; ++i) {
        sbuf_append_fmt(cmt, "%02X ", (unsigned int)unk->bytes[i]);
    }
    if (unk->length > cap) {
        sbuf_append_cstr(cmt, "... ");
    }
    add_comment(doc, sbuf_cstr(cmt));
    sbuf_kill(cmt);
    return 0;
}

/* =========================================================================
 * Lifecycle & Callback Binding
 * ========================================================================= */

bgl_xml_doc *bgl_xml_doc_init(const bgl_xml_options *opts)
{
    bgl_xml_doc *doc;
    xml_node    *pi;
    xml_node    *cmt;
    xml_node    *root;
    dg_dt_parts  now_parts;
    char         banner[128];

    doc = (bgl_xml_doc *)calloc(1, sizeof(*doc));
    if (doc == NULL) {
        return NULL;
    }
    if (opts != NULL) {
        doc->opts = *opts;
    }

    doc->tree = dom_init();
    if (doc->tree == NULL) {
        free(doc);
        return NULL;
    }

    pi = xml_new_pi("xml", "version=\"1.0\" encoding=\"ISO-8859-1\"");
    if (pi != NULL) {
        doc->prolog[doc->prolog_count++] = pi;
    }

    dg_dt_decode(dg_dt_now_local(), &now_parts);
    sprintf(banner,
            " decoded by bglxml %s (libdglib) on %04d-%02d-%02d %02d:%02d:%02d ",
            BGLXML_VERSION_STR,
            now_parts.year, now_parts.month, now_parts.day,
            now_parts.hour, now_parts.minute, now_parts.second);
    cmt = xml_new_comment(banner);
    if (cmt != NULL) {
        doc->prolog[doc->prolog_count++] = cmt;
    }

    root = xml_new_element("FSData");
    if (root == NULL || dom_set_root(doc->tree, root) == NULL) {
        xml_freenode(root);
        bgl_xml_doc_kill(doc);
        return NULL;
    }
    xml_set_attr(doc->tree, root, "version", "9.0");
    xml_set_attr(doc->tree, root, "xmlns:xsi",
                 "http://www.w3.org/2001/XMLSchema-instance");
    xml_set_attr(doc->tree, root, "xsi:noNamespaceSchemaLocation",
                 "bglcomp.xsd");

    doc->stack[0] = root;
    doc->depth    = 1U;
    return doc;
}

void bgl_xml_doc_kill(bgl_xml_doc *doc)
{
    size_t i;

    if (doc == NULL) {
        return;
    }
    for (i = 0; i < doc->prolog_count; ++i) {
        xml_freenode(doc->prolog[i]);
        doc->prolog[i] = NULL;
    }
    doc->prolog_count = 0;
    if (doc->tree != NULL) {
        xml_kill(doc->tree);
        doc->tree = NULL;
    }
    free(doc);
}

void bgl_xml_doc_fill_callbacks(bgl_sax_callbacks *out_cb)
{
    if (out_cb == NULL) {
        return;
    }
    memset(out_cb, 0, sizeof(*out_cb));
    out_cb->on_section_start     = cb_section_start;
    out_cb->on_subsection        = cb_subsection;
    out_cb->on_vor               = cb_vor;
    out_cb->on_ndb               = cb_ndb;
    out_cb->on_marker            = cb_marker;
    out_cb->on_waypoint          = cb_waypoint;
    out_cb->on_boundary_start    = cb_boundary_start;
    out_cb->on_boundary_elem     = cb_boundary_elem;
    out_cb->on_boundary_end      = cb_boundary_end;
    out_cb->on_geopol_start      = cb_geopol_start;
    out_cb->on_geopol_vertex     = cb_geopol_vertex;
    out_cb->on_geopol_end        = cb_geopol_end;
    out_cb->on_exclusion         = cb_exclusion;
    out_cb->on_timezone          = cb_timezone;
    out_cb->on_model_data        = cb_model_data;
    out_cb->on_scenery_obj_start = cb_scenery_obj_start;
    out_cb->on_library_obj       = cb_library_obj;
    out_cb->on_windsock          = cb_windsock;
    out_cb->on_effect            = cb_effect;
    out_cb->on_trigger           = cb_trigger;
    out_cb->on_building          = cb_building;
    out_cb->on_scenery_obj_end   = cb_scenery_obj_end;
    out_cb->on_airport_start     = cb_airport_start;
    out_cb->on_tower_start       = cb_tower_start;
    out_cb->on_tower_end         = cb_tower_end;
    out_cb->on_delete_airport    = cb_delete_airport;
    out_cb->on_services          = cb_services;
    out_cb->on_com               = cb_com;
    out_cb->on_runway_start      = cb_runway_start;
    out_cb->on_runway_ext        = cb_runway_ext;
    out_cb->on_approach_lights   = cb_approach_lights;
    out_cb->on_vasi              = cb_vasi;
    out_cb->on_ils               = cb_ils;
    out_cb->on_runway_end        = cb_runway_end;
    out_cb->on_start             = cb_start;
    out_cb->on_helipad           = cb_helipad;
    out_cb->on_apron             = cb_apron;
    out_cb->on_apron_edge_lights = cb_apron_edge_lights;
    out_cb->on_taxiway_point     = cb_taxiway_point;
    out_cb->on_taxiway_parking   = cb_taxiway_parking;
    out_cb->on_taxi_name         = cb_taxi_name;
    out_cb->on_taxiway_path      = cb_taxiway_path;
    out_cb->on_taxiway_sign      = cb_taxiway_sign;
    out_cb->on_approach_start    = cb_approach_start;
    out_cb->on_approach_legs     = cb_approach_legs;
    out_cb->on_transition        = cb_transition;
    out_cb->on_approach_end      = cb_approach_end;
    out_cb->on_fence             = cb_fence;
    out_cb->on_jetway_start      = cb_jetway_start;
    out_cb->on_jetway_end        = cb_jetway_end;
    out_cb->on_airport_end       = cb_airport_end;
    out_cb->on_unknown_record    = cb_unknown_record;
    out_cb->on_sim_object        = cb_sim_object;
    out_cb->on_painted_line      = cb_painted_line;
}

dom_tree *bgl_xml_doc_tree(bgl_xml_doc *doc)
{
    return (doc != NULL) ? doc->tree : NULL;
}

/* =========================================================================
 * BGLComp-Style Tab-Indented XML Serializer (matching sample_default_xml.c)
 * ========================================================================= */

static int append_tabs(sbuf *out, int depth)
{
    int i;
    for (i = 0; i < depth; ++i) {
        if (sbuf_append_char(out, '\t') != 0) {
            return -1;
        }
    }
    return 0;
}

static int append_escaped(sbuf *out, const char *s, int in_attr)
{
    const unsigned char *p;

    if (s == NULL) {
        return 0;
    }
    for (p = (const unsigned char *)s; *p != '\0'; ++p) {
        unsigned char ch = *p;
        int           rc;

        if (ch == '&') {
            rc = sbuf_append_cstr(out, "&amp;");
        } else if (ch == '<') {
            rc = sbuf_append_cstr(out, "&lt;");
        } else if (ch == '>') {
            rc = sbuf_append_cstr(out, "&gt;");
        } else if (ch == '"' && in_attr) {
            rc = sbuf_append_cstr(out, "&quot;");
        } else if (ch < 32U || ch >= 127U) {
            char ent[12];
            sprintf(ent, "&#x%02X;", (unsigned int)ch);
            rc = sbuf_append_cstr(out, ent);
        } else {
            rc = sbuf_append_char(out, (char)ch);
        }
        if (rc != 0) {
            return -1;
        }
    }
    return 0;
}

static xml_node *first_content_child(const xml_node *elem)
{
    xml_node *child;
    for (child = (xml_node *)dom_first_child(elem);
         child != NULL;
         child = (xml_node *)dom_next_sibling(child)) {
        if (child->type != XML_ATTRIBUTE) {
            return child;
        }
    }
    return NULL;
}

static xml_node *next_content_sibling(const xml_node *node)
{
    xml_node *sib;
    for (sib = (xml_node *)dom_next_sibling(node);
         sib != NULL;
         sib = (xml_node *)dom_next_sibling(sib)) {
        if (sib->type != XML_ATTRIBUTE) {
            return sib;
        }
    }
    return NULL;
}

static int serialize_node(const xml_node *node, sbuf *out, int depth,
                          const char *eol)
{
    xml_node *attr;
    xml_node *first_child;
    xml_node *child;
    size_t    attr_count = 0;

    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case XML_PI:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "<?") != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0) {
                return -1;
            }
            if (node->value != NULL && !sbuf_is_empty(node->value)) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_cstr(out, sbuf_cstr(node->value)) != 0) {
                    return -1;
                }
            }
            return (sbuf_append_cstr(out, "?>") != 0 || sbuf_append_cstr(out, eol) != 0) ? -1 : 0;

        case XML_COMMENT:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "<!--") != 0 ||
                sbuf_append_cstr(out, (node->value != NULL) ? sbuf_cstr(node->value) : "") != 0 ||
                sbuf_append_cstr(out, "-->") != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_TEXT:
            if (append_tabs(out, depth) != 0 ||
                append_escaped(out, (node->value != NULL) ? sbuf_cstr(node->value) : "", 0) != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_ELEMENT:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_char(out, '<') != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0) {
                return -1;
            }

            /* Keep compact 1..3 attribute tags inline (e.g. <Vertex lat="..." lon="..."/>);
             * wrap 4+ attribute tags neatly one attribute per indented line. */
            for (attr = xml_first_attr(node); attr != NULL; attr = xml_next_attr(attr)) {
                ++attr_count;
            }
            for (attr = xml_first_attr(node); attr != NULL; attr = xml_next_attr(attr)) {
                if (attr_count > 3U) {
                    if (sbuf_append_cstr(out, eol) != 0 || append_tabs(out, depth + 1) != 0) {
                        return -1;
                    }
                } else {
                    if (sbuf_append_char(out, ' ') != 0) {
                        return -1;
                    }
                }
                if (sbuf_append_cstr(out, (attr->name != NULL) ? sbuf_cstr(attr->name) : "") != 0 ||
                    sbuf_append_cstr(out, "=\"") != 0 ||
                    append_escaped(out, (attr->value != NULL) ? sbuf_cstr(attr->value) : "", 1) != 0 ||
                    sbuf_append_char(out, '"') != 0) {
                    return -1;
                }
            }

            first_child = first_content_child(node);
            if (first_child == NULL) {
                return (sbuf_append_cstr(out, "/>") != 0 || sbuf_append_cstr(out, eol) != 0) ? -1 : 0;
            }

            if (first_child->type == XML_TEXT && next_content_sibling(first_child) == NULL) {
                if (sbuf_append_char(out, '>') != 0 ||
                    append_escaped(out, (first_child->value != NULL) ? sbuf_cstr(first_child->value) : "", 0) != 0 ||
                    sbuf_append_cstr(out, "</") != 0 ||
                    sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0 ||
                    sbuf_append_char(out, '>') != 0 ||
                    sbuf_append_cstr(out, eol) != 0) {
                    return -1;
                }
                return 0;
            }

            if (sbuf_append_char(out, '>') != 0 || sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            for (child = first_child; child != NULL; child = next_content_sibling(child)) {
                if (serialize_node(child, out, depth + 1, eol) != 0) {
                    return -1;
                }
            }
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "</") != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0 ||
                sbuf_append_char(out, '>') != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        default:
            return 0;
    }
}

static sbuf *serialize_doc_to_sbuf(const bgl_xml_doc *doc, int use_lf)
{
    const char *eol = use_lf ? "\n" : "\r\n";
    sbuf       *buf;
    size_t      i;

    if (doc == NULL || doc->tree == NULL) {
        return NULL;
    }
    buf = sbuf_init(65536U);
    if (buf == NULL) {
        return NULL;
    }

    for (i = 0; i < doc->prolog_count; ++i) {
        if (serialize_node(doc->prolog[i], buf, 0, eol) != 0) {
            sbuf_kill(buf);
            return NULL;
        }
    }
    if (serialize_node(xml_root(doc->tree), buf, 0, eol) != 0) {
        sbuf_kill(buf);
        return NULL;
    }
    return buf;
}

int bgl_xml_doc_save(const bgl_xml_doc *doc, const char *path,
                     int use_lf, size_t *out_bytes)
{
    sbuf  *buf;
    FILE  *fp;
    size_t len;

    if (doc == NULL || path == NULL || *path == '\0') {
        return BGL_ERR_INVALID;
    }
    buf = serialize_doc_to_sbuf(doc, use_lf);
    if (buf == NULL) {
        return BGL_ERR_NOMEM;
    }
    fp = fopen(path, "wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    len = sbuf_len(buf);
    if (len > 0 && fwrite(sbuf_cstr(buf), 1, len, fp) != len) {
        fclose(fp);
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    if (fclose(fp) != 0) {
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    if (out_bytes != NULL) {
        *out_bytes = len;
    }
    sbuf_kill(buf);
    return BGL_OK;
}

int bgl_xml_doc_save_w(const bgl_xml_doc *doc, const wchar_t *wpath,
                       int use_lf, size_t *out_bytes)
{
#if defined(_WIN32) || defined(_WIN64)
    sbuf  *buf;
    FILE  *fp;
    size_t len;

    if (doc == NULL || wpath == NULL || *wpath == L'\0') {
        return BGL_ERR_INVALID;
    }
    buf = serialize_doc_to_sbuf(doc, use_lf);
    if (buf == NULL) {
        return BGL_ERR_NOMEM;
    }
    fp = _wfopen(wpath, L"wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    len = sbuf_len(buf);
    if (len > 0 && fwrite(sbuf_cstr(buf), 1, len, fp) != len) {
        fclose(fp);
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    if (fclose(fp) != 0) {
        sbuf_kill(buf);
        return BGL_ERR_IO;
    }
    if (out_bytes != NULL) {
        *out_bytes = len;
    }
    sbuf_kill(buf);
    return BGL_OK;
#else
    sbuf_w *ws;
    sbuf   *u8;
    int     rc;

    if (doc == NULL || wpath == NULL || *wpath == L'\0') {
        return BGL_ERR_INVALID;
    }
    ws = sbuf_from_cstr_w(wpath);
    if (ws == NULL) {
        return BGL_ERR_NOMEM;
    }
    u8 = sbuf_to_utf8_w(ws);
    sbuf_kill_w(ws);
    if (u8 == NULL) {
        return BGL_ERR_NOMEM;
    }
    rc = bgl_xml_doc_save(doc, sbuf_cstr(u8), use_lf, out_bytes);
    sbuf_kill(u8);
    return rc;
#endif
}
