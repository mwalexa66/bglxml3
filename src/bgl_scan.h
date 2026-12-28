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
 * @file bgl_scan.h
 * @brief Reusable event-driven (SAX) FS2004 / FSX / Prepar3D / MSFS 2020 & 2024
 *        BGL scenery & navaids scanner library backed by statically-linked
 *        libdglib (@c dg_filemap, @c sbuf, @c htab, @c parray, @c dlist,
 *        @c bitset, @c dg_log, and @c e6b).
 *
 * Any callback in ::bgl_sax_callbacks may be left @c NULL when not needed
 * (for example, a standalone navaids extractor only populates @c on_vor,
 * @c on_ndb, @c on_marker, and @c on_waypoint and excludes other sections via
 * @c cfg->exclude_sections). Every callback receives the caller's opaque
 * @c user_ctx pointer and returns @c 0 to continue scanning or non-zero to
 * abort cleanly with ::BGL_ERR_ABORTED.
 */

#ifndef BGL_SCAN_H
#define BGL_SCAN_H

#include "bgl_types.h"
#include "bgl_objlib.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @struct bgl_sax_callbacks
 * @brief Event callback table invoked during BGL scanning.
 *
 * Leave any unneeded callback @c NULL. Every callback receives @p user_ctx
 * and returns @c 0 to continue or non-zero to abort with ::BGL_ERR_ABORTED.
 */
typedef struct bgl_sax_callbacks {
    /* File & section lifecycle */
    int (*on_header)(const bgl_header *hdr, void *user_ctx);               /**< Invoked after valid 56-byte BGL header. */
    int (*on_section_start)(const bgl_section_info *sec, void *user_ctx);  /**< Invoked before scanning a top-level section. */
    int (*on_section_end)(const bgl_section_info *sec, void *user_ctx);    /**< Invoked after finishing a top-level section. */
    int (*on_subsection)(const bgl_subsection_info *sub, void *user_ctx);  /**< Invoked for each QMID subsection descriptor. */

    /* Navaids, airspace, geopol, exclusions, timezones, & models */
    int (*on_vor)(const bgl_vor *vor, void *user_ctx);                     /**< Invoked for each standalone VOR / VOR-DME / DME. */
    int (*on_ndb)(const bgl_ndb *ndb, void *user_ctx);                     /**< Invoked for each enroute or terminal NDB. */
    int (*on_marker)(const bgl_marker *mkb, void *user_ctx);               /**< Invoked for each Marker Beacon. */
    int (*on_waypoint)(const bgl_waypoint *wpt, void *user_ctx);           /**< Invoked for each enroute or terminal Waypoint. */

    int (*on_boundary_start)(const bgl_boundary *bdry, void *user_ctx);    /**< Invoked at start of an airspace Boundary. */
    int (*on_boundary_elem)(const bgl_boundary *bdry,
                            const bgl_boundary_elem *elem, void *user_ctx);/**< Invoked for each Boundary geometry primitive. */
    int (*on_boundary_end)(const bgl_boundary *bdry, void *user_ctx);      /**< Invoked at end of an airspace Boundary. */

    int (*on_geopol_start)(const bgl_geopol *gp, void *user_ctx);          /**< Invoked at start of a Geopol vector chain. */
    int (*on_geopol_vertex)(double lat, double lon, void *user_ctx);       /**< Invoked for each Geopol vertex (decimal degrees). */
    int (*on_geopol_end)(const bgl_geopol *gp, void *user_ctx);            /**< Invoked at end of a Geopol vector chain. */

    int (*on_exclusion)(const bgl_exclusion *exc, void *user_ctx);         /**< Invoked for each ExclusionRectangle. */
    int (*on_timezone)(const bgl_timezone *tz, void *user_ctx);            /**< Invoked for each FS9/FSX TimeZone record. */
    int (*on_model_data)(const bgl_model_data *mdl, void *user_ctx);       /**< Invoked for each MDL or MSFS glTF ModelData entry. */

    /* Scenery objects (top-level or nested inside Tower / Jetway / Airport) */
    int (*on_scenery_obj_start)(const bgl_scenery_obj *obj, void *user_ctx);/**< Invoked at start of a SceneryObject placement. */
    int (*on_library_obj)(const bgl_library_obj *lib, void *user_ctx);      /**< Invoked for a LibraryObject payload. */
    int (*on_windsock)(const bgl_windsock *ws, void *user_ctx);             /**< Invoked for a Windsock payload. */
    int (*on_effect)(const bgl_effect *fx, void *user_ctx);                 /**< Invoked for an Effect payload. */
    int (*on_trigger)(const bgl_trigger *trig, void *user_ctx);             /**< Invoked for a Trigger payload. */
    int (*on_building)(const bgl_building *bldg, void *user_ctx);           /**< Invoked for a GenericBuilding payload. */
    int (*on_scenery_obj_end)(const bgl_scenery_obj *obj, void *user_ctx);  /**< Invoked at end of a SceneryObject placement. */

    /* Airport hierarchy */
    int (*on_airport_start)(const bgl_airport *apt, void *user_ctx);        /**< Invoked at start of an Airport record. */
    int (*on_tower_start)(const bgl_tower *twr, void *user_ctx);            /**< Invoked at start of an Airport Tower. */
    int (*on_tower_end)(const bgl_tower *twr, void *user_ctx);              /**< Invoked at end of an Airport Tower. */
    int (*on_delete_airport)(const bgl_delete_airport *del, void *user_ctx);/**< Invoked for a DeleteAirport record. */
    int (*on_services)(dg_u32 fuel_mask, void *user_ctx);                   /**< Invoked for Airport fuel Services bitmask. */
    int (*on_com)(const bgl_com *com, void *user_ctx);                      /**< Invoked for each Airport COM frequency. */

    int (*on_runway_start)(const bgl_runway *rwy, void *user_ctx);          /**< Invoked at start of a Runway record. */
    int (*on_runway_ext)(const bgl_runway_ext *ext, void *user_ctx);        /**< Invoked for OffsetThreshold / BlastPad / Overrun. */
    int (*on_approach_lights)(const bgl_approach_lights *al, void *user_ctx);/**< Invoked for Runway ApproachLights. */
    int (*on_vasi)(const bgl_vasi *vasi, void *user_ctx);                   /**< Invoked for Runway VASI/PAPI sub-record. */
    int (*on_ils)(const bgl_ils *ils, void *user_ctx);                      /**< Invoked for each Runway-matched ILS/GS/DME. */
    int (*on_runway_end)(const bgl_runway *rwy, void *user_ctx);            /**< Invoked at end of a Runway record. */

    int (*on_start)(const bgl_start *start, void *user_ctx);                /**< Invoked for each Airport Start position. */
    int (*on_helipad)(const bgl_helipad *heli, void *user_ctx);             /**< Invoked for each Helipad record. */
    int (*on_apron)(const bgl_apron *apron, void *user_ctx);                /**< Invoked for each Apron polygon. */
    int (*on_apron_edge_lights)(const bgl_apron_edge_lights *lights, void *user_ctx);/**< Invoked for ApronEdgeLights chains. */
    int (*on_taxiway_point)(const bgl_taxiway_point *pt, void *user_ctx);   /**< Invoked for each TaxiwayPoint node. */
    int (*on_taxiway_parking)(const bgl_taxiway_parking *pk, void *user_ctx);/**< Invoked for each TaxiwayParking spot. */
    int (*on_taxi_name)(const bgl_taxi_name *tn, void *user_ctx);           /**< Invoked for each TaxiName dictionary entry. */
    int (*on_taxiway_path)(const bgl_taxiway_path *tp, void *user_ctx);     /**< Invoked for each TaxiwayPath edge. */
    int (*on_taxiway_sign)(const bgl_taxiway_sign *ts, void *user_ctx);     /**< Invoked for each TaxiwaySign. */

    int (*on_approach_start)(const bgl_approach *appr, void *user_ctx);     /**< Invoked at start of an Approach record. */
    int (*on_approach_legs)(bgl_leg_list_kind kind,
                            const bgl_leg *legs, size_t count, void *user_ctx);/**< Invoked for ApproachLegs or MissedApproachLegs. */
    int (*on_transition)(const bgl_transition *trans, void *user_ctx);      /**< Invoked for each Approach Transition. */
    int (*on_approach_end)(const bgl_approach *appr, void *user_ctx);       /**< Invoked at end of an Approach record. */

    int (*on_fence)(const bgl_fence *fence, void *user_ctx);                /**< Invoked for BlastFence or BoundaryFence. */
    int (*on_jetway_start)(const bgl_jetway *jw, void *user_ctx);           /**< Invoked at start of a Jetway record. */
    int (*on_jetway_end)(const bgl_jetway *jw, void *user_ctx);             /**< Invoked at end of a Jetway record. */
    int (*on_airport_end)(const bgl_airport *apt, void *user_ctx);          /**< Invoked at end of an Airport record. */

    /* Diagnostic unknown sub-record callback */
    int (*on_unknown_record)(const bgl_unknown_rec *unk, void *user_ctx);   /**< Invoked for unrecognized sub-records. */

    /* MSFS 2020/2024 extensions (appended at end for ABI compatibility) */
    int (*on_sim_object)(const bgl_sim_obj *sim, void *user_ctx);           /**< Invoked for MSFS 0x001D SimObject payloads. */
    int (*on_painted_line)(const bgl_painted_line *line, void *user_ctx);   /**< Invoked for MSFS 0x00CF PaintedLine records. */
} bgl_sax_callbacks;

/**
 * @struct bgl_scan_config
 * @brief Scanner filtering, dictionary, and logging configuration.
 */
typedef struct bgl_scan_config {
    int               partial_decode;   /**< Non-zero to filter by geographic circle. */
    double            center_lat;       /**< Circle center latitude (degrees). */
    double            center_lon;       /**< Circle center longitude (degrees). */
    double            radius_m;         /**< Circle radius in metres. */
    const bitset     *exclude_sections; /**< Optional libdglib bitset of BGL_BIT_* to skip. */
    const bgl_objlib *objlib;           /**< Optional GUID->name htab dictionary. */
    dg_logger        *logger;           /**< Optional libdglib logger (NULL = quiet). */
} bgl_scan_config;

/**
 * @struct bgl_scan_stats
 * @brief Summary counters populated during a scan.
 */
typedef struct bgl_scan_stats {
    size_t          sections_total;   /**< Total top-level BGL sections encountered. */
    size_t          sections_skipped; /**< Sections excluded via bitset filter. */
    size_t          airports;         /**< Decoded Airport records. */
    size_t          runways;          /**< Decoded Runway records. */
    size_t          ils_count;        /**< Decoded Runway-matched ILS records. */
    size_t          vors;             /**< Decoded standalone VOR/DME records. */
    size_t          ndbs;             /**< Decoded enroute & terminal NDB records. */
    size_t          markers;          /**< Decoded Marker Beacon records. */
    size_t          waypoints;        /**< Decoded enroute & terminal Waypoints. */
    size_t          boundaries;       /**< Decoded Airspace Boundary records. */
    size_t          geopols;          /**< Decoded Geopol vector records. */
    size_t          scenery_objects;  /**< Decoded SceneryObject placements. */
    size_t          models;           /**< Decoded ModelData (MDL/glTF) entries. */
    size_t          exclusions;       /**< Decoded ExclusionRectangle records. */
    size_t          timezones;        /**< Decoded TimeZone records. */
    size_t          records_filtered; /**< Records skipped by geographic radius filter. */
    size_t          warnings;         /**< Non-fatal structural warnings emitted. */
    bgl_sim_version detected_sim;     /**< Highest simulator format auto-detected. */
} bgl_scan_stats;

/** @brief Opaque reusable BGL SAX scanner handle. */
typedef struct bgl_scanner bgl_scanner;

/**
 * @brief Allocate and initialize a reusable BGL SAX scanner instance.
 *
 * @param cfg      Optional configuration (copied; referenced pointers must
 *                 remain valid during scan calls). Pass NULL for defaults.
 * @param cb       Optional SAX callback table (copied). May be updated via
 *                 bgl_scanner_set_callbacks().
 * @param user_ctx Opaque caller context pointer forwarded to all callbacks.
 * @return Newly allocated ::bgl_scanner handle, or NULL on OOM.
 */
bgl_scanner BGL_API *bgl_scanner_init(const bgl_scan_config *cfg,
                                      const bgl_sax_callbacks *cb,
                                      void *user_ctx);

/**
 * @brief Destroy a BGL SAX scanner and free all internal pools/tables.
 * @param sc Scanner handle (NULL-safe).
 */
void BGL_API bgl_scanner_kill(bgl_scanner *sc);

/** @brief Replace the scanner's SAX callback table and @p user_ctx pointer. */
void BGL_API bgl_scanner_set_callbacks(bgl_scanner *sc,
                                       const bgl_sax_callbacks *cb,
                                       void *user_ctx);

/** @brief Replace the scanner's configuration. */
void BGL_API bgl_scanner_set_config(bgl_scanner *sc,
                                    const bgl_scan_config *cfg);

/**
 * @brief Scan a BGL file from a narrow path using libdglib @c dg_mopen().
 *
 * @param sc        Scanner handle.
 * @param path      NUL-terminated narrow path to BGL file.
 * @param out_stats Optional output statistics struct (may be NULL).
 * @return ::BGL_OK on success, or a negative @c BGL_ERR_* status code.
 */
int BGL_API bgl_scanner_scan_file(bgl_scanner *sc, const char *path,
                                  bgl_scan_stats *out_stats);

/**
 * @brief Scan a BGL file from a wide (@c wchar_t) path using libdglib @c dg_mopen_w().
 *
 * @param sc        Scanner handle.
 * @param wpath     NUL-terminated wide path to BGL file.
 * @param out_stats Optional output statistics struct (may be NULL).
 * @return ::BGL_OK on success, or a negative @c BGL_ERR_* status code.
 */
int BGL_API bgl_scanner_scan_file_w(bgl_scanner *sc, const wchar_t *wpath,
                                    bgl_scan_stats *out_stats);

/**
 * @brief Scan a BGL binary stream already resident in memory via @c dg_mopen_mem().
 *
 * @param sc        Scanner handle.
 * @param buf       Pointer to BGL bytes.
 * @param len       Length in bytes.
 * @param out_stats Optional output statistics struct (may be NULL).
 * @return ::BGL_OK on success, or a negative @c BGL_ERR_* status code.
 */
int BGL_API bgl_scanner_scan_mem(bgl_scanner *sc, const void *buf, size_t len,
                                 bgl_scan_stats *out_stats);

/** @brief Return a human-readable message for a @c BGL_OK / @c BGL_ERR_* code. */
const char BGL_API *bgl_strerror(int code);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_navaid_scan.c
 * Standalone SAX navaids & airport scanner using libbglscan and bitset
 * section filtering without any XML DOM dependency.
 */

#endif /* BGL_SCAN_H */
