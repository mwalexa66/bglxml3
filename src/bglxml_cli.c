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
 * @file bglxml_cli.c
 * @brief ANSI & Unicode-aware command-line front end for BGLXML.
 *
 * Keeps standard @c int @c main(int @c argc, @c char @c *argv[]) without
 * @c TCHAR: on Windows, fetches the full Unicode command line via
 * @c GetCommandLineW() + @c CommandLineToArgvW() and dispatches to the native
 * @c wchar_t (@c _w) pipeline; on POSIX (or as fallback), uses the narrow
 * @c char pipeline. Input BGL binary data is never widened to @c wchar_t.
 */

#define DG_GETOPT_NO_GNU_COMPAT

#include "bgl_xml_dom.h"
#include "bgl_coord.h"
#include "bgl_tables.h"

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* =========================================================================
 * Common Help Footer & Summary Printer
 * ========================================================================= */

static void print_banner(void)
{
    printf("BglXml %s - FS2004/FSX/Prepar3D/MSFS BGL SAX Scanner & XML Decompiler\n",
           BGLXML_VERSION_STR);
    printf("Copyright (C) 2004-2026 Alessandro G. Antonini (powered by %s %s)\n",
           libdglib_getname(NULL), libdglib_getversion(NULL));
}

static void print_section_names_footer(void)
{
    printf("\nSection filter names for -x/--exclude and -i/--include:\n");
    printf("  airport, vor, ndb, mkb, boundary, waypoint, geopol, scenery,\n");
    printf("  namelist, modeldata, exclusion, timezone, navaids, all\n");
    printf("\nOutput format dialects for -F/--format (binary records are auto-detected):\n");
    printf("  auto (default), fs9, fsx, p3dv4, p3dv5, msfs2020, msfs2024\n");
    printf("\nCoordinate examples for -n/--lat and -e/--lon:\n");
    printf("  Decimal : N47.4489  -34.8222  W122.3093  100.7472E\n");
    printf("  Deg Min : \"N47 26.93\"  N47:26.93  \"-34 49.33\"\n");
    printf("  DMS     : N47:26:56.0  W122:18:33.5  \"S34 49 20\"\n");
}

static void log_scan_summary(dg_logger *log, const bgl_scan_stats *st,
                             bgl_sim_version target_fmt, size_t xml_bytes)
{
    if (st->detected_sim != BGL_SIM_AUTO) {
        if (target_fmt == BGL_SIM_AUTO) {
            dg_log_info(log, "Format : %s (auto-detected)",
                        bgl_str_sim_version(st->detected_sim));
        } else {
            dg_log_info(log, "Format : %s (detected: %s)",
                        bgl_str_sim_version(target_fmt),
                        bgl_str_sim_version(st->detected_sim));
        }
    }
    dg_log_info(log,
                "Decoded: sections=%lu (skipped=%lu) airports=%lu runways=%lu ils=%lu",
                (unsigned long)st->sections_total,
                (unsigned long)st->sections_skipped,
                (unsigned long)st->airports,
                (unsigned long)st->runways,
                (unsigned long)st->ils_count);
    dg_log_info(log,
                "         vors=%lu ndbs=%lu markers=%lu waypoints=%lu boundaries=%lu",
                (unsigned long)st->vors,
                (unsigned long)st->ndbs,
                (unsigned long)st->markers,
                (unsigned long)st->waypoints,
                (unsigned long)st->boundaries);
    dg_log_info(log,
                "         geopols=%lu scenery=%lu models=%lu exclusions=%lu timezones=%lu",
                (unsigned long)st->geopols,
                (unsigned long)st->scenery_objects,
                (unsigned long)st->models,
                (unsigned long)st->exclusions,
                (unsigned long)st->timezones);
    if (st->records_filtered > 0 || st->warnings > 0) {
        dg_log_info(log, "         filtered=%lu warnings=%lu",
                    (unsigned long)st->records_filtered,
                    (unsigned long)st->warnings);
    }
    dg_log_info(log, "Saved XML DOM (%lu bytes)", (unsigned long)xml_bytes);
}

static void finalize_filter_bitset(bitset *exclude_bs, const bitset *include_bs,
                                   int has_include)
{
    if (!has_include || exclude_bs == NULL || include_bs == NULL) {
        return;
    }
    /* Start from all excluded, clear every explicitly included bit */
    {
        bitset *inv = bitset_clone(include_bs);
        if (inv != NULL) {
            bitset_not(inv);
            /* Preserve NameList automatically when Airport is included unless excluded */
            if (bitset_test(include_bs, (size_t)BGL_BIT_AIRPORT) &&
                !bitset_test(exclude_bs, (size_t)BGL_BIT_NAMELIST)) {
                bitset_clear_bit(inv, (size_t)BGL_BIT_NAMELIST);
            }
            bitset_or(exclude_bs, inv);
            bitset_kill(inv);
        }
    }
}

/* =========================================================================
 * Narrow (char) Pipeline - Used on POSIX & as Fallback
 * ========================================================================= */

static void load_objlib_auto(bgl_objlib *objlib, const char *explicit_path,
                             const char *exe_path, dg_logger *log)
{
    static const char * const names[2] = {
        "library_objects.txt",
        "library objects.txt"
    };
    size_t i;

    if (explicit_path != NULL && explicit_path[0] != '\0') {
        if (bgl_objlib_load(objlib, explicit_path, log) < 0) {
            dg_log_warning(log, "Could not load library objects file: %s", explicit_path);
        }
        return;
    }

    /* Try beside executable first */
    if (exe_path != NULL && exe_path[0] != '\0') {
        size_t dir_len = dg_path_get_dir_buf(exe_path, 0, NULL, 0);
        if (dir_len != DG_PATH_ERR && dir_len > 0) {
            sbuf *dir = sbuf_init(dir_len + 1U);
            if (dir != NULL) {
                dg_path_get_dir_buf(exe_path, 0, sbuf_data(dir), dir_len + 1U);
                for (i = 0; i < 2; ++i) {
                    size_t plen = dg_path_combine_buf(sbuf_cstr(dir), names[i], 0, NULL, 0);
                    sbuf  *cand = sbuf_init(plen + 1U);
                    if (cand != NULL) {
                        dg_path_combine_buf(sbuf_cstr(dir), names[i], 0,
                                            sbuf_data(cand), plen + 1U);
                        if (dg_path_file_exists(sbuf_cstr(cand)) &&
                            bgl_objlib_load(objlib, sbuf_cstr(cand), log) >= 0) {
                            sbuf_kill(cand);
                            sbuf_kill(dir);
                            return;
                        }
                        sbuf_kill(cand);
                    }
                }
                sbuf_kill(dir);
            }
        }
    }

    /* Fall back to current working directory */
    for (i = 0; i < 2; ++i) {
        if (dg_path_file_exists(names[i]) &&
            bgl_objlib_load(objlib, names[i], log) >= 0) {
            return;
        }
    }
}

static int run_cli_a(int argc, char *argv[])
{
    static const dgoption options[] = {
        { "terse",     DG_NO_ARGUMENT,       NULL, 't', "Omit verbose offset and section XML comments" },
        { "dms",       DG_NO_ARGUMENT,       NULL, 'd', "Format lat/lon as DD MM.mmmmm instead of decimal" },
        { "feet",      DG_NO_ARGUMENT,       NULL, 'f', "Format altitudes and dimensions in feet (F)" },
        { "miles",     DG_NO_ARGUMENT,       NULL, 'm', "Format navaid ranges in nautical miles (N)" },
        { "lat",       DG_REQUIRED_ARGUMENT, NULL, 'n', "Center latitude for partial circle decode" },
        { "lon",       DG_REQUIRED_ARGUMENT, NULL, 'e', "Center longitude for partial circle decode" },
        { "radius",    DG_REQUIRED_ARGUMENT, NULL, 'r', "Radius in km for partial circle decode" },
        { "exclude",   DG_REQUIRED_ARGUMENT, NULL, 'x', "Exclude section types (comma-separated, repeatable)" },
        { "include",   DG_REQUIRED_ARGUMENT, NULL, 'i', "Include ONLY listed section types (comma-separated)" },
        { "format",    DG_REQUIRED_ARGUMENT, NULL, 'F', "Output XML dialect: auto, fs9, fsx, p3dv4, p3dv5, msfs2020, msfs2024" },
        { "output",    DG_REQUIRED_ARGUMENT, NULL, 'o', "Output XML file path (default: <input>.xml)" },
        { "objects",   DG_REQUIRED_ARGUMENT, NULL, 'b', "Path to library_objects.txt catalog" },
        { "log",       DG_REQUIRED_ARGUMENT, NULL, 'l', "Write diagnostic log to file" },
        { "verbose",   DG_NO_ARGUMENT,       NULL, 'v', "Enable verbose logging" },
        { "debug",     DG_NO_ARGUMENT,       NULL, 'g', "Enable debug logging" },
        { "quiet",     DG_NO_ARGUMENT,       NULL, 'q', "Suppress console log output" },
        { "no-models", DG_NO_ARGUMENT,       NULL, 'M', "Do not write extracted .mdl files to disk" },
        { "lf",        DG_NO_ARGUMENT,       NULL, 256, "Use Unix LF line endings instead of CRLF" },
        { "version",   DG_NO_ARGUMENT,       NULL, 'V', "Display version information and exit" },
        { "help",      DG_NO_ARGUMENT,       NULL, 'h', "Show this help message and exit" },
        { NULL,        0,                    NULL, 0,   NULL }
    };

    dg_getopt_data    gopt;
    int               rc;
    int               longindex = 0;
    int               exit_code = 0;
    int               use_lf = 0;
    int               verbose = 0;
    int               debug_mode = 0;
    int               quiet = 0;
    int               has_lat = 0;
    int               has_lon = 0;
    int               has_include = 0;
    double            center_lat = 0.0;
    double            center_lon = 0.0;
    double            radius_km = 0.0;
    const char       *in_path = NULL;
    const char       *out_opt = NULL;
    const char       *obj_opt = NULL;
    const char       *log_opt = NULL;
    sbuf             *out_path_buf = NULL;
    sbuf             *out_dir_buf = NULL;
    bitset           *exclude_bs = NULL;
    bitset           *include_bs = NULL;
    dg_logger        *logger = NULL;
    bgl_objlib       *objlib = NULL;
    bgl_xml_doc      *xdoc = NULL;
    bgl_scanner      *scanner = NULL;
    bgl_xml_options   xopts;
    bgl_scan_config   scfg;
    bgl_sax_callbacks scb;
    bgl_scan_stats    stats;
    size_t            xml_bytes = 0;

    memset(&xopts, 0, sizeof(xopts));
    memset(&scfg, 0, sizeof(scfg));
    memset(&stats, 0, sizeof(stats));
    xopts.extract_models = 1;

    exclude_bs = bitset_init((size_t)BGL_BIT_COUNT);
    include_bs = bitset_init((size_t)BGL_BIT_COUNT);
    if (exclude_bs == NULL || include_bs == NULL) {
        fprintf(stderr, "Error: out of memory.\n");
        exit_code = 1;
        goto cleanup;
    }

    if (argc < 2) {
        print_banner();
        dg_getopt_print_help(stdout, "bglxml", "[OPTIONS] <input.bgl> [output.xml]", options);
        print_section_names_footer();
        goto cleanup;
    }

    dg_getopt_init(&gopt);
    while ((rc = dg_getopt_long_r(argc, argv, "tdfmn:e:r:x:i:F:o:b:l:vgqMVh?",
                                  options, &longindex, &gopt)) != -1) {
        switch (rc) {
            case 't': xopts.terse = 1; break;
            case 'd': xopts.latlon_dms = 1; break;
            case 'f': xopts.alt_feet = 1; break;
            case 'm': xopts.range_nm = 1; break;
            case 'n':
                if (bgl_parse_lat(gopt.dg_optarg, &center_lat) != 0) {
                    fprintf(stderr, "Error: invalid latitude '%s'\n", gopt.dg_optarg);
                    exit_code = 2;
                    goto cleanup;
                }
                has_lat = 1;
                break;
            case 'e':
                if (bgl_parse_lon(gopt.dg_optarg, &center_lon) != 0) {
                    fprintf(stderr, "Error: invalid longitude '%s'\n", gopt.dg_optarg);
                    exit_code = 2;
                    goto cleanup;
                }
                has_lon = 1;
                break;
            case 'r':
                radius_km = atof(gopt.dg_optarg);
                if (radius_km <= 0.0) {
                    fprintf(stderr, "Error: radius must be positive (got '%s')\n", gopt.dg_optarg);
                    exit_code = 2;
                    goto cleanup;
                }
                if (radius_km > 20000.0) {
                    radius_km = 20000.0;
                }
                break;
            case 'x': {
                sbuf *bad = sbuf_init(32);
                if (bgl_section_parse_list(exclude_bs, gopt.dg_optarg, 1, bad) != 0) {
                    fprintf(stderr, "Error: unknown section name '%s' in --exclude\n",
                            (bad != NULL) ? sbuf_cstr(bad) : gopt.dg_optarg);
                    sbuf_kill(bad);
                    exit_code = 2;
                    goto cleanup;
                }
                sbuf_kill(bad);
                break;
            }
            case 'i': {
                sbuf *bad = sbuf_init(32);
                if (bgl_section_parse_list(include_bs, gopt.dg_optarg, 1, bad) != 0) {
                    fprintf(stderr, "Error: unknown section name '%s' in --include\n",
                            (bad != NULL) ? sbuf_cstr(bad) : gopt.dg_optarg);
                    sbuf_kill(bad);
                    exit_code = 2;
                    goto cleanup;
                }
                sbuf_kill(bad);
                has_include = 1;
                break;
            }
            case 'F': {
                int fmt = bgl_sim_version_from_name(gopt.dg_optarg);
                if (fmt < 0) {
                    fprintf(stderr, "Error: unknown format '%s' (expected auto, fs9, fsx, p3dv4, p3dv5, msfs2020, msfs2024)\n",
                            gopt.dg_optarg);
                    exit_code = 2;
                    goto cleanup;
                }
                xopts.target_format = (bgl_sim_version)fmt;
                break;
            }
            case 'o': out_opt = gopt.dg_optarg; break;
            case 'b': obj_opt = gopt.dg_optarg; break;
            case 'l': log_opt = gopt.dg_optarg; break;
            case 'v': verbose = 1; break;
            case 'g': debug_mode = 1; verbose = 1; break;
            case 'q': quiet = 1; break;
            case 'M': xopts.extract_models = 0; break;
            case 256: use_lf = 1; break;
            case 'V':
                print_banner();
                goto cleanup;
            case 'h':
                print_banner();
                dg_getopt_print_help(stdout, "bglxml", "[OPTIONS] <input.bgl> [output.xml]", options);
                print_section_names_footer();
                goto cleanup;
            case '?':
                if (gopt.dg_optopt == '?') {
                    print_banner();
                    dg_getopt_print_help(stdout, "bglxml", "[OPTIONS] <input.bgl> [output.xml]", options);
                    print_section_names_footer();
                    goto cleanup;
                }
                fprintf(stderr, "Run 'bglxml --help' for usage.\n");
                exit_code = 2;
                goto cleanup;
            default:
                exit_code = 2;
                goto cleanup;
        }
    }

    if (gopt.dg_optind < argc) {
        in_path = argv[gopt.dg_optind++];
    }
    if (out_opt == NULL && gopt.dg_optind < argc) {
        out_opt = argv[gopt.dg_optind++];
    }
    if (in_path == NULL || in_path[0] == '\0') {
        fprintf(stderr, "Error: missing input BGL file.\n");
        exit_code = 2;
        goto cleanup;
    }

    if (out_opt != NULL && out_opt[0] != '\0') {
        out_path_buf = sbuf_from_cstr(out_opt);
    } else {
        size_t need = dg_path_change_ext_buf(in_path, ".xml", 0, NULL, 0);
        out_path_buf = sbuf_init(need + 1U);
        if (out_path_buf != NULL) {
            dg_path_change_ext_buf(in_path, ".xml", 0,
                                   sbuf_data(out_path_buf), need + 1U);
        }
    }
    if (out_path_buf == NULL) {
        fprintf(stderr, "Error: out of memory.\n");
        exit_code = 1;
        goto cleanup;
    }

    {
        size_t dlen = dg_path_get_dir_buf(sbuf_cstr(out_path_buf), 0, NULL, 0);
        out_dir_buf = sbuf_init((dlen != DG_PATH_ERR ? dlen : 0U) + 1U);
        if (out_dir_buf != NULL && dlen != DG_PATH_ERR && dlen > 0) {
            dg_path_get_dir_buf(sbuf_cstr(out_path_buf), 0,
                                sbuf_data(out_dir_buf), dlen + 1U);
        }
    }

    /* Configure libdglib logger */
    logger = dg_log_create();
    if (logger == NULL) {
        fprintf(stderr, "Error: cannot initialize dg_log.\n");
        exit_code = 1;
        goto cleanup;
    }
    dg_log_set_enabled(logger, 1);
    dg_log_set_to_console(logger, quiet ? 0 : 1);
    dg_log_set_verbose(logger, verbose);
    dg_log_set_debug(logger, debug_mode);
    dg_log_set_warning(logger, 1);
    if (log_opt != NULL && log_opt[0] != '\0') {
        dg_log_set_to_file(logger, 1, 0);
        if (dg_log_create_file(logger, log_opt, 0) != DG_LOG_OK) {
            fprintf(stderr, "Warning: cannot open log file '%s'\n", log_opt);
        }
    }

    dg_log_info(logger, "BglXml %s (powered by %s %s)",
                BGLXML_VERSION_STR, libdglib_getname(NULL), libdglib_getversion(NULL));

    finalize_filter_bitset(exclude_bs, include_bs, has_include);

    objlib = bgl_objlib_init();
    if (objlib != NULL) {
        load_objlib_auto(objlib, obj_opt, (argc > 0) ? argv[0] : NULL, logger);
    }

    xopts.model_dir = (out_dir_buf != NULL) ? sbuf_cstr(out_dir_buf) : NULL;
    xopts.logger    = logger;
    xdoc = bgl_xml_doc_init(&xopts);
    if (xdoc == NULL) {
        dg_log_error(logger, 0, "Failed to initialize XML DOM document");
        exit_code = 1;
        goto cleanup;
    }

    scfg.exclude_sections = exclude_bs;
    scfg.objlib           = objlib;
    scfg.logger           = logger;
    if (has_lat && has_lon && radius_km > 0.0) {
        scfg.partial_decode = 1;
        scfg.center_lat     = center_lat;
        scfg.center_lon     = center_lon;
        scfg.radius_m       = radius_km * 1000.0;
        dg_log_info(logger, "Partial decode circle: center=(%.6f, %.6f) radius=%.2f km",
                    center_lat, center_lon, radius_km);
    } else if (has_lat || has_lon || radius_km > 0.0) {
        dg_log_warning(logger,
                       "Partial decode requires -n/--lat, -e/--lon, AND -r/--radius; decoding full file");
    }

    bgl_xml_doc_fill_callbacks(&scb);
    scanner = bgl_scanner_init(&scfg, &scb, xdoc);
    if (scanner == NULL) {
        dg_log_error(logger, 0, "Failed to initialize BGL SAX scanner");
        exit_code = 1;
        goto cleanup;
    }

    dg_log_info(logger, "Scanning %s ...", in_path);
    rc = bgl_scanner_scan_file(scanner, in_path, &stats);
    if (rc != BGL_OK) {
        dg_log_error(logger, 0, "Scan failed: %s", bgl_strerror(rc));
        exit_code = 3;
        goto cleanup;
    }

    rc = bgl_xml_doc_save(xdoc, sbuf_cstr(out_path_buf), use_lf, &xml_bytes);
    if (rc != BGL_OK) {
        dg_log_error(logger, (unsigned long)errno,
                     "Failed to save XML output: %s", sbuf_cstr(out_path_buf));
        exit_code = 4;
        goto cleanup;
    }

    log_scan_summary(logger, &stats, xopts.target_format, xml_bytes);
    dg_log_info(logger, "Output saved as %s", sbuf_cstr(out_path_buf));

cleanup:
    bgl_scanner_kill(scanner);
    bgl_xml_doc_kill(xdoc);
    bgl_objlib_kill(objlib);
    bitset_kill(exclude_bs);
    bitset_kill(include_bs);
    sbuf_kill(out_path_buf);
    sbuf_kill(out_dir_buf);
    if (logger != NULL) {
        dg_log_finish(logger);
        dg_log_destroy(logger);
    }
    return exit_code;
}

/* =========================================================================
 * Wide (wchar_t) Pipeline - Native Unicode CLI on Windows (No TCHAR)
 * ========================================================================= */
#if defined(_WIN32) || defined(_WIN64)

static void load_objlib_auto_w(bgl_objlib *objlib, const wchar_t *explicit_path,
                               const wchar_t *exe_path, dg_logger *log)
{
    static const wchar_t * const names[2] = {
        L"library_objects.txt",
        L"library objects.txt"
    };
    size_t i;

    if (explicit_path != NULL && explicit_path[0] != L'\0') {
        if (bgl_objlib_load_w(objlib, explicit_path, log) < 0) {
            sbuf_w *ws = sbuf_from_cstr_w(explicit_path);
            sbuf   *u8 = (ws != NULL) ? sbuf_to_utf8_w(ws) : NULL;
            dg_log_warning(log, "Could not load library objects file: %s",
                           (u8 != NULL) ? sbuf_cstr(u8) : "<wide-path>");
            sbuf_kill(u8);
            sbuf_kill_w(ws);
        }
        return;
    }

    /* Try beside executable first */
    if (exe_path != NULL && exe_path[0] != L'\0') {
        size_t dir_len = dg_path_get_dir_buf_w(exe_path, 0, NULL, 0);
        if (dir_len != DG_PATH_ERR && dir_len > 0) {
            sbuf_w *dir = sbuf_init_w(dir_len + 1U);
            if (dir != NULL) {
                dg_path_get_dir_buf_w(exe_path, 0, sbuf_data_w(dir), dir_len + 1U);
                for (i = 0; i < 2; ++i) {
                    size_t  plen = dg_path_combine_buf_w(sbuf_cstr_w(dir), names[i], 0, NULL, 0);
                    sbuf_w *cand = sbuf_init_w(plen + 1U);
                    if (cand != NULL) {
                        dg_path_combine_buf_w(sbuf_cstr_w(dir), names[i], 0,
                                              sbuf_data_w(cand), plen + 1U);
                        if (dg_path_file_exists_w(sbuf_cstr_w(cand)) &&
                            bgl_objlib_load_w(objlib, sbuf_cstr_w(cand), log) >= 0) {
                            sbuf_kill_w(cand);
                            sbuf_kill_w(dir);
                            return;
                        }
                        sbuf_kill_w(cand);
                    }
                }
                sbuf_kill_w(dir);
            }
        }
    }

    /* Fall back to current working directory */
    for (i = 0; i < 2; ++i) {
        if (dg_path_file_exists_w(names[i]) &&
            bgl_objlib_load_w(objlib, names[i], log) >= 0) {
            return;
        }
    }
}

static sbuf *wstr_to_utf8_tmp(const wchar_t *wstr)
{
    sbuf_w *ws;
    sbuf   *u8;

    ws = sbuf_from_cstr_w(wstr);
    if (ws == NULL) {
        return sbuf_from_cstr("");
    }
    u8 = sbuf_to_utf8_w(ws);
    sbuf_kill_w(ws);
    return (u8 != NULL) ? u8 : sbuf_from_cstr("");
}

static int run_cli_w(int argc, wchar_t *argv[])
{
    static const dgoption_w options_w[] = {
        { L"terse",     DG_NO_ARGUMENT,       NULL, 't', L"Omit verbose offset and section XML comments" },
        { L"dms",       DG_NO_ARGUMENT,       NULL, 'd', L"Format lat/lon as DD MM.mmmmm instead of decimal" },
        { L"feet",      DG_NO_ARGUMENT,       NULL, 'f', L"Format altitudes and dimensions in feet (F)" },
        { L"miles",     DG_NO_ARGUMENT,       NULL, 'm', L"Format navaid ranges in nautical miles (N)" },
        { L"lat",       DG_REQUIRED_ARGUMENT, NULL, 'n', L"Center latitude for partial circle decode" },
        { L"lon",       DG_REQUIRED_ARGUMENT, NULL, 'e', L"Center longitude for partial circle decode" },
        { L"radius",    DG_REQUIRED_ARGUMENT, NULL, 'r', L"Radius in km for partial circle decode" },
        { L"exclude",   DG_REQUIRED_ARGUMENT, NULL, 'x', L"Exclude section types (comma-separated, repeatable)" },
        { L"include",   DG_REQUIRED_ARGUMENT, NULL, 'i', L"Include ONLY listed section types (comma-separated)" },
        { L"format",    DG_REQUIRED_ARGUMENT, NULL, 'F', L"Output XML dialect: auto, fs9, fsx, p3dv4, p3dv5, msfs2020, msfs2024" },
        { L"output",    DG_REQUIRED_ARGUMENT, NULL, 'o', L"Output XML file path (default: <input>.xml)" },
        { L"objects",   DG_REQUIRED_ARGUMENT, NULL, 'b', L"Path to library_objects.txt catalog" },
        { L"log",       DG_REQUIRED_ARGUMENT, NULL, 'l', L"Write diagnostic log to file" },
        { L"verbose",   DG_NO_ARGUMENT,       NULL, 'v', L"Enable verbose logging" },
        { L"debug",     DG_NO_ARGUMENT,       NULL, 'g', L"Enable debug logging" },
        { L"quiet",     DG_NO_ARGUMENT,       NULL, 'q', L"Suppress console log output" },
        { L"no-models", DG_NO_ARGUMENT,       NULL, 'M', L"Do not write extracted .mdl files to disk" },
        { L"lf",        DG_NO_ARGUMENT,       NULL, 256, L"Use Unix LF line endings instead of CRLF" },
        { L"version",   DG_NO_ARGUMENT,       NULL, 'V', L"Display version information and exit" },
        { L"help",      DG_NO_ARGUMENT,       NULL, 'h', L"Show this help message and exit" },
        { NULL,         0,                    NULL, 0,   NULL }
    };

    dg_getopt_data_w  gopt;
    int               rc;
    int               longindex = 0;
    int               exit_code = 0;
    int               use_lf = 0;
    int               verbose = 0;
    int               debug_mode = 0;
    int               quiet = 0;
    int               has_lat = 0;
    int               has_lon = 0;
    int               has_include = 0;
    double            center_lat = 0.0;
    double            center_lon = 0.0;
    double            radius_km = 0.0;
    const wchar_t    *in_wpath = NULL;
    const wchar_t    *out_wopt = NULL;
    const wchar_t    *obj_wopt = NULL;
    const wchar_t    *log_wopt = NULL;
    sbuf_w           *out_wbuf = NULL;
    sbuf_w           *out_wdir = NULL;
    sbuf             *in_u8 = NULL;
    sbuf             *out_u8 = NULL;
    bitset           *exclude_bs = NULL;
    bitset           *include_bs = NULL;
    dg_logger        *logger = NULL;
    bgl_objlib       *objlib = NULL;
    bgl_xml_doc      *xdoc = NULL;
    bgl_scanner      *scanner = NULL;
    bgl_xml_options   xopts;
    bgl_scan_config   scfg;
    bgl_sax_callbacks scb;
    bgl_scan_stats    stats;
    size_t            xml_bytes = 0;

    memset(&xopts, 0, sizeof(xopts));
    memset(&scfg, 0, sizeof(scfg));
    memset(&stats, 0, sizeof(stats));
    xopts.extract_models = 1;

    exclude_bs = bitset_init((size_t)BGL_BIT_COUNT);
    include_bs = bitset_init((size_t)BGL_BIT_COUNT);
    if (exclude_bs == NULL || include_bs == NULL) {
        fprintf(stderr, "Error: out of memory.\n");
        exit_code = 1;
        goto cleanup;
    }

    if (argc < 2) {
        print_banner();
        dg_getopt_print_help_w(stdout, L"bglxml", L"[OPTIONS] <input.bgl> [output.xml]", options_w);
        print_section_names_footer();
        goto cleanup;
    }

    dg_getopt_init_w(&gopt);
    while ((rc = dg_getopt_long_r_w(argc, argv, L"tdfmn:e:r:x:i:F:o:b:l:vgqMVh?",
                                    options_w, &longindex, &gopt)) != -1) {
        switch (rc) {
            case 't': xopts.terse = 1; break;
            case 'd': xopts.latlon_dms = 1; break;
            case 'f': xopts.alt_feet = 1; break;
            case 'm': xopts.range_nm = 1; break;
            case 'n':
                if (bgl_parse_lat_w(gopt.dg_optarg, &center_lat) != 0) {
                    sbuf *u8 = wstr_to_utf8_tmp(gopt.dg_optarg);
                    fprintf(stderr, "Error: invalid latitude '%s'\n", sbuf_cstr(u8));
                    sbuf_kill(u8);
                    exit_code = 2;
                    goto cleanup;
                }
                has_lat = 1;
                break;
            case 'e':
                if (bgl_parse_lon_w(gopt.dg_optarg, &center_lon) != 0) {
                    sbuf *u8 = wstr_to_utf8_tmp(gopt.dg_optarg);
                    fprintf(stderr, "Error: invalid longitude '%s'\n", sbuf_cstr(u8));
                    sbuf_kill(u8);
                    exit_code = 2;
                    goto cleanup;
                }
                has_lon = 1;
                break;
            case 'r': {
                sbuf *u8 = wstr_to_utf8_tmp(gopt.dg_optarg);
                radius_km = atof(sbuf_cstr(u8));
                if (radius_km <= 0.0) {
                    fprintf(stderr, "Error: radius must be positive (got '%s')\n", sbuf_cstr(u8));
                    sbuf_kill(u8);
                    exit_code = 2;
                    goto cleanup;
                }
                sbuf_kill(u8);
                if (radius_km > 20000.0) {
                    radius_km = 20000.0;
                }
                break;
            }
            case 'x': {
                sbuf_w *bad = sbuf_init_w(32);
                if (bgl_section_parse_list_w(exclude_bs, gopt.dg_optarg, 1, bad) != 0) {
                    sbuf *u8 = wstr_to_utf8_tmp((bad != NULL) ? sbuf_cstr_w(bad) : gopt.dg_optarg);
                    fprintf(stderr, "Error: unknown section name '%s' in --exclude\n", sbuf_cstr(u8));
                    sbuf_kill(u8);
                    sbuf_kill_w(bad);
                    exit_code = 2;
                    goto cleanup;
                }
                sbuf_kill_w(bad);
                break;
            }
            case 'i': {
                sbuf_w *bad = sbuf_init_w(32);
                if (bgl_section_parse_list_w(include_bs, gopt.dg_optarg, 1, bad) != 0) {
                    sbuf *u8 = wstr_to_utf8_tmp((bad != NULL) ? sbuf_cstr_w(bad) : gopt.dg_optarg);
                    fprintf(stderr, "Error: unknown section name '%s' in --include\n", sbuf_cstr(u8));
                    sbuf_kill(u8);
                    sbuf_kill_w(bad);
                    exit_code = 2;
                    goto cleanup;
                }
                sbuf_kill_w(bad);
                has_include = 1;
                break;
            }
            case 'F': {
                int fmt = bgl_sim_version_from_name_w(gopt.dg_optarg);
                if (fmt < 0) {
                    sbuf *u8 = wstr_to_utf8_tmp(gopt.dg_optarg);
                    fprintf(stderr, "Error: unknown format '%s' (expected auto, fs9, fsx, p3dv4, p3dv5, msfs2020, msfs2024)\n",
                            sbuf_cstr(u8));
                    sbuf_kill(u8);
                    exit_code = 2;
                    goto cleanup;
                }
                xopts.target_format = (bgl_sim_version)fmt;
                break;
            }
            case 'o': out_wopt = gopt.dg_optarg; break;
            case 'b': obj_wopt = gopt.dg_optarg; break;
            case 'l': log_wopt = gopt.dg_optarg; break;
            case 'v': verbose = 1; break;
            case 'g': debug_mode = 1; verbose = 1; break;
            case 'q': quiet = 1; break;
            case 'M': xopts.extract_models = 0; break;
            case 256: use_lf = 1; break;
            case 'V':
                print_banner();
                goto cleanup;
            case 'h':
                print_banner();
                dg_getopt_print_help_w(stdout, L"bglxml", L"[OPTIONS] <input.bgl> [output.xml]", options_w);
                print_section_names_footer();
                goto cleanup;
            case '?':
                if (gopt.dg_optopt == '?') {
                    print_banner();
                    dg_getopt_print_help_w(stdout, L"bglxml", L"[OPTIONS] <input.bgl> [output.xml]", options_w);
                    print_section_names_footer();
                    goto cleanup;
                }
                fprintf(stderr, "Run 'bglxml --help' for usage.\n");
                exit_code = 2;
                goto cleanup;
            default:
                exit_code = 2;
                goto cleanup;
        }
    }

    if (gopt.dg_optind < argc) {
        in_wpath = argv[gopt.dg_optind++];
    }
    if (out_wopt == NULL && gopt.dg_optind < argc) {
        out_wopt = argv[gopt.dg_optind++];
    }
    if (in_wpath == NULL || in_wpath[0] == L'\0') {
        fprintf(stderr, "Error: missing input BGL file.\n");
        exit_code = 2;
        goto cleanup;
    }

    if (out_wopt != NULL && out_wopt[0] != L'\0') {
        out_wbuf = sbuf_from_cstr_w(out_wopt);
    } else {
        size_t need = dg_path_change_ext_buf_w(in_wpath, L".xml", 0, NULL, 0);
        out_wbuf = sbuf_init_w(need + 1U);
        if (out_wbuf != NULL) {
            dg_path_change_ext_buf_w(in_wpath, L".xml", 0,
                                     sbuf_data_w(out_wbuf), need + 1U);
        }
    }
    if (out_wbuf == NULL) {
        fprintf(stderr, "Error: out of memory.\n");
        exit_code = 1;
        goto cleanup;
    }

    {
        size_t dlen = dg_path_get_dir_buf_w(sbuf_cstr_w(out_wbuf), 0, NULL, 0);
        out_wdir = sbuf_init_w((dlen != DG_PATH_ERR ? dlen : 0U) + 1U);
        if (out_wdir != NULL && dlen != DG_PATH_ERR && dlen > 0) {
            dg_path_get_dir_buf_w(sbuf_cstr_w(out_wbuf), 0,
                                  sbuf_data_w(out_wdir), dlen + 1U);
        }
    }

    in_u8  = wstr_to_utf8_tmp(in_wpath);
    out_u8 = wstr_to_utf8_tmp(sbuf_cstr_w(out_wbuf));

    /* Configure libdglib logger */
    logger = dg_log_create();
    if (logger == NULL) {
        fprintf(stderr, "Error: cannot initialize dg_log.\n");
        exit_code = 1;
        goto cleanup;
    }
    dg_log_set_enabled(logger, 1);
    dg_log_set_to_console(logger, quiet ? 0 : 1);
    dg_log_set_verbose(logger, verbose);
    dg_log_set_debug(logger, debug_mode);
    dg_log_set_warning(logger, 1);
    if (log_wopt != NULL && log_wopt[0] != L'\0') {
        dg_log_set_to_file(logger, 1, 0);
        if (dg_log_create_file_w(logger, log_wopt, 0) != DG_LOG_OK) {
            sbuf *lu8 = wstr_to_utf8_tmp(log_wopt);
            fprintf(stderr, "Warning: cannot open log file '%s'\n", sbuf_cstr(lu8));
            sbuf_kill(lu8);
        }
    }

    dg_log_info(logger, "BglXml %s (powered by %s %s)",
                BGLXML_VERSION_STR, libdglib_getname(NULL), libdglib_getversion(NULL));

    finalize_filter_bitset(exclude_bs, include_bs, has_include);

    objlib = bgl_objlib_init();
    if (objlib != NULL) {
        load_objlib_auto_w(objlib, obj_wopt, (argc > 0) ? argv[0] : NULL, logger);
    }

    xopts.model_dir_w = (out_wdir != NULL && !sbuf_is_empty_w(out_wdir))
                        ? sbuf_cstr_w(out_wdir) : NULL;
    xopts.logger      = logger;
    xdoc = bgl_xml_doc_init(&xopts);
    if (xdoc == NULL) {
        dg_log_error(logger, 0, "Failed to initialize XML DOM document");
        exit_code = 1;
        goto cleanup;
    }

    scfg.exclude_sections = exclude_bs;
    scfg.objlib           = objlib;
    scfg.logger           = logger;
    if (has_lat && has_lon && radius_km > 0.0) {
        scfg.partial_decode = 1;
        scfg.center_lat     = center_lat;
        scfg.center_lon     = center_lon;
        scfg.radius_m       = radius_km * 1000.0;
        dg_log_info(logger, "Partial decode circle: center=(%.6f, %.6f) radius=%.2f km",
                    center_lat, center_lon, radius_km);
    } else if (has_lat || has_lon || radius_km > 0.0) {
        dg_log_warning(logger,
                       "Partial decode requires -n/--lat, -e/--lon, AND -r/--radius; decoding full file");
    }

    bgl_xml_doc_fill_callbacks(&scb);
    scanner = bgl_scanner_init(&scfg, &scb, xdoc);
    if (scanner == NULL) {
        dg_log_error(logger, 0, "Failed to initialize BGL SAX scanner");
        exit_code = 1;
        goto cleanup;
    }

    dg_log_info(logger, "Scanning %s ...", sbuf_cstr(in_u8));
    rc = bgl_scanner_scan_file_w(scanner, in_wpath, &stats);
    if (rc != BGL_OK) {
        dg_log_error(logger, 0, "Scan failed: %s", bgl_strerror(rc));
        exit_code = 3;
        goto cleanup;
    }

    rc = bgl_xml_doc_save_w(xdoc, sbuf_cstr_w(out_wbuf), use_lf, &xml_bytes);
    if (rc != BGL_OK) {
        dg_log_error(logger, (unsigned long)errno,
                     "Failed to save XML output: %s", sbuf_cstr(out_u8));
        exit_code = 4;
        goto cleanup;
    }

    log_scan_summary(logger, &stats, xopts.target_format, xml_bytes);
    dg_log_info(logger, "Output saved as %s", sbuf_cstr(out_u8));

cleanup:
    bgl_scanner_kill(scanner);
    bgl_xml_doc_kill(xdoc);
    bgl_objlib_kill(objlib);
    bitset_kill(exclude_bs);
    bitset_kill(include_bs);
    sbuf_kill_w(out_wbuf);
    sbuf_kill_w(out_wdir);
    sbuf_kill(in_u8);
    sbuf_kill(out_u8);
    if (logger != NULL) {
        dg_log_finish(logger);
        dg_log_destroy(logger);
    }
    return exit_code;
}
#endif /* _WIN32 || _WIN64 */

/* =========================================================================
 * Standard Portable Entry Point: int main(int argc, char *argv[])
 * ========================================================================= */

int main(int argc, char *argv[])
{
    int exit_code = 0;

    dg_alloc_init();

#if defined(_WIN32) || defined(_WIN64)
    {
        typedef LPWSTR *(WINAPI *cmd_to_argv_w_fn)(LPCWSTR, int *);
        HMODULE          hShell32 = LoadLibraryA("shell32.dll");
        cmd_to_argv_w_fn pCmdToArgvW = NULL;

        if (hShell32 != NULL) {
            /* Cast via void (*)(void) avoids strict ISO C warning on FARPROC */
            FARPROC fp = GetProcAddress(hShell32, "CommandLineToArgvW");
            if (fp != NULL) {
                memcpy(&pCmdToArgvW, &fp, sizeof(pCmdToArgvW));
            }
        }

        if (pCmdToArgvW != NULL) {
            int      wargc = 0;
            LPWSTR  *wargv = pCmdToArgvW(GetCommandLineW(), &wargc);
            if (wargv != NULL) {
                exit_code = run_cli_w(wargc, wargv);
                LocalFree(wargv);
            } else {
                exit_code = run_cli_a(argc, argv);
            }
        } else {
            exit_code = run_cli_a(argc, argv);
        }

        if (hShell32 != NULL) {
            FreeLibrary(hShell32);
        }
    }
#else
    exit_code = run_cli_a(argc, argv);
#endif

    dglib_shutdown();
    return exit_code;
}
