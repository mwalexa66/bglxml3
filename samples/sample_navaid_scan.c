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
 * @file sample_navaid_scan.c
 * @brief Standalone reusable SAX navaids & airport scanner demo using
 *        libbglscan without any XML DOM dependency.
 *
 * Demonstrates:
 * - Selective SAX callbacks receiving a caller-defined @c user_ctx struct.
 * - libdglib @c bitset section filtering (skipping scenery, models, geopol,
 *   boundaries, exclusions, and timezones so only navaids & airports run).
 * - Optional early SAX stream abort via non-zero callback return (@c -l N).
 */

#include "bgl_scan.h"
#include "bgl_tables.h"
#include "e6b.h"

/** @brief Application-owned context passed to every SAX callback. */
typedef struct navaid_ctx {
    size_t max_records;
    size_t emitted;
    size_t airports;
    size_t vors;
    size_t ndbs;
    size_t markers;
    size_t waypoints;
    int    truncated;
} navaid_ctx;

static int check_limit(navaid_ctx *ctx)
{
    ++ctx->emitted;
    if (ctx->max_records > 0U && ctx->emitted >= ctx->max_records) {
        ctx->truncated = 1;
        return 1; /* Signal clean BGL_ERR_ABORTED to the SAX scanner */
    }
    return 0;
}

static int on_airport(const bgl_airport *apt, void *user_ctx)
{
    navaid_ctx *ctx = (navaid_ctx *)user_ctx;
    const char *name = (apt->name != NULL) ? sbuf_cstr(apt->name) : "";
    const char *country = (apt->country != NULL) ? sbuf_cstr(apt->country) : "";

    ++ctx->airports;
    printf("APT,%-5s,%9.5f,%10.5f,%7.1f,\"%s\",\"%s\"\n",
           apt->ident, apt->lat, apt->lon, E6B_M_TO_FT(apt->alt_m),
           name, country);
    return check_limit(ctx);
}

static int on_vor(const bgl_vor *vor, void *user_ctx)
{
    navaid_ctx *ctx = (navaid_ctx *)user_ctx;
    const char *name = (vor->name != NULL) ? sbuf_cstr(vor->name) : "";

    ++ctx->vors;
    printf("VOR,%-5s,%9.5f,%10.5f,%7.2f,%s%s,\"%s\"\n",
           vor->ident, vor->lat, vor->lon, vor->freq_mhz,
           bgl_str_vor_type(vor->vor_type),
           vor->has_dme ? "+DME" : "",
           name);
    return check_limit(ctx);
}

static int on_ndb(const bgl_ndb *ndb, void *user_ctx)
{
    navaid_ctx *ctx = (navaid_ctx *)user_ctx;
    const char *name = (ndb->name != NULL) ? sbuf_cstr(ndb->name) : "";

    ++ctx->ndbs;
    printf("NDB,%-5s,%9.5f,%10.5f,%7.1f,%s,\"%s\"\n",
           ndb->ident, ndb->lat, ndb->lon, ndb->freq_khz,
           bgl_str_ndb_type(ndb->ndb_type),
           name);
    return check_limit(ctx);
}

static int on_marker(const bgl_marker *mkb, void *user_ctx)
{
    navaid_ctx *ctx = (navaid_ctx *)user_ctx;

    ++ctx->markers;
    printf("MKB,%-5s,%9.5f,%10.5f,%7.1f,%s\n",
           mkb->ident, mkb->lat, mkb->lon, mkb->heading,
           bgl_str_marker_type(mkb->marker_type));
    return check_limit(ctx);
}

static int on_waypoint(const bgl_waypoint *wpt, void *user_ctx)
{
    navaid_ctx *ctx = (navaid_ctx *)user_ctx;

    ++ctx->waypoints;
    printf("WPT,%-5s,%9.5f,%10.5f,%s,routes=%lu\n",
           wpt->ident, wpt->lat, wpt->lon,
           bgl_str_wpt_type(wpt->wpt_type),
           (unsigned long)wpt->route_count);
    return check_limit(ctx);
}

static void print_usage(void)
{
    fprintf(stderr,
            "Usage: sample_navaid_scan [-l MAX_RECORDS] <file.bgl>\n"
            "  Streams airports, VORs, NDBs, markers, and waypoints via\n"
            "  libbglscan SAX callbacks while skipping non-navaid sections.\n");
}

int main(int argc, char *argv[])
{
    dg_getopt_data    opt;
    int               ch;
    size_t            max_records = 0;
    const char       *in_path;
    bitset           *exclude_bs;
    bgl_scan_config   cfg;
    bgl_sax_callbacks cb;
    bgl_scanner      *sc;
    bgl_scan_stats    stats;
    navaid_ctx        ctx;
    int               rc;

    dg_alloc_init();

    dg_getopt_init(&opt);
    while ((ch = dg_getopt_r(argc, argv, "l:h", &opt)) != -1) {
        switch (ch) {
            case 'l':
                max_records = (size_t)strtoul(opt.dg_optarg, NULL, 10);
                break;
            case 'h':
                print_usage();
                dglib_shutdown();
                return 0;
            default:
                print_usage();
                dglib_shutdown();
                return 1;
        }
    }

    if (opt.dg_optind >= argc) {
        print_usage();
        dglib_shutdown();
        return 1;
    }
    in_path = argv[opt.dg_optind];

    /* Exclude everything except airports, namelist, and navaid sections */
    exclude_bs = bitset_init(BGL_BIT_COUNT);
    if (exclude_bs == NULL) {
        fprintf(stderr, "Error: out of memory allocating bitset\n");
        dglib_shutdown();
        return 1;
    }
    bitset_set_all(exclude_bs);
    bitset_clear_bit(exclude_bs, BGL_BIT_AIRPORT);
    bitset_clear_bit(exclude_bs, BGL_BIT_NAMELIST);
    bitset_clear_bit(exclude_bs, BGL_BIT_VOR);
    bitset_clear_bit(exclude_bs, BGL_BIT_NDB);
    bitset_clear_bit(exclude_bs, BGL_BIT_MARKER);
    bitset_clear_bit(exclude_bs, BGL_BIT_WAYPOINT);

    memset(&cfg, 0, sizeof(cfg));
    cfg.exclude_sections = exclude_bs;

    memset(&cb, 0, sizeof(cb));
    cb.on_airport_start = on_airport;
    cb.on_vor           = on_vor;
    cb.on_ndb           = on_ndb;
    cb.on_marker        = on_marker;
    cb.on_waypoint      = on_waypoint;

    memset(&ctx, 0, sizeof(ctx));
    ctx.max_records = max_records;

    sc = bgl_scanner_init(&cfg, &cb, &ctx);
    if (sc == NULL) {
        fprintf(stderr, "Error: failed to initialize BGL scanner\n");
        bitset_kill(exclude_bs);
        dglib_shutdown();
        return 1;
    }

    printf("TYPE,IDENT,LAT,LON,VALUE,INFO,NAME\n");
    rc = bgl_scanner_scan_file(sc, in_path, &stats);

    if (rc != BGL_OK && !(rc == BGL_ERR_ABORTED && ctx.truncated)) {
        fprintf(stderr, "Scan error: %s (%d)\n", bgl_strerror(rc), rc);
        bgl_scanner_kill(sc);
        bitset_kill(exclude_bs);
        dglib_shutdown();
        return 1;
    }

    fprintf(stderr,
            "Summary (%s): sections=%lu (skipped=%lu), airports=%lu, "
            "VOR=%lu, NDB=%lu, MKB=%lu, WPT=%lu%s\n",
            in_path,
            (unsigned long)stats.sections_total,
            (unsigned long)stats.sections_skipped,
            (unsigned long)ctx.airports,
            (unsigned long)ctx.vors,
            (unsigned long)ctx.ndbs,
            (unsigned long)ctx.markers,
            (unsigned long)ctx.waypoints,
            ctx.truncated ? " [stopped at --limit]" : "");

    bgl_scanner_kill(sc);
    bitset_kill(exclude_bs);
    dglib_shutdown();
    return 0;
}
