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
 * @file bgl_tables.h
 * @brief Hardened bounds-checked BGL lookup tables, packed identifier decoders,
 *        GUID helpers, fuel bitmask helpers, and section bitset name parsers.
 */

#ifndef BGL_TABLES_H
#define BGL_TABLES_H

#include "bgl_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup bgl_str_lookups Bounds-Checked BGL Enum-to-String Lookups
 * @{
 */
const char BGL_API *bgl_str_ndb_type(unsigned int v);         /**< NDB power class string. */
const char BGL_API *bgl_str_vor_type(unsigned int v);         /**< VOR/ILS/VOT type string. */
const char BGL_API *bgl_str_wpt_type(unsigned int v);         /**< Waypoint type string. */
const char BGL_API *bgl_str_route_type(unsigned int v);       /**< Airway route type (VICTOR/JET/BOTH). */
const char BGL_API *bgl_str_marker_type(unsigned int v);      /**< Marker beacon type string. */
const char BGL_API *bgl_str_com_type(unsigned int v);         /**< COM frequency type string. */
const char BGL_API *bgl_str_complexity(unsigned int v);       /**< Scenery imageComplexity string. */
const char BGL_API *bgl_str_weather_type(unsigned int v);     /**< TriggerWeatherData type string. */
const char BGL_API *bgl_str_bool(int v);                      /**< Returns @c "TRUE" or @c "FALSE". */
const char BGL_API *bgl_str_yesno(int v);                     /**< Returns @c "YES" or @c "NO". */
const char BGL_API *bgl_str_designator(unsigned int v);       /**< Runway/sign designator string. */
const char BGL_API *bgl_str_surface(unsigned int v);          /**< Runway/apron/taxiway surface string. */
const char BGL_API *bgl_str_start_type(unsigned int v);       /**< Start position type string. */
const char BGL_API *bgl_str_vasi_type(unsigned int v);        /**< VASI/PAPI system type string. */
const char BGL_API *bgl_str_approach_type(unsigned int v);    /**< Instrument approach type string. */
const char BGL_API *bgl_str_applight_system(unsigned int v);  /**< Approach lighting system string. */
const char BGL_API *bgl_str_twp_type(unsigned int v);         /**< TaxiwayPoint type string. */
const char BGL_API *bgl_str_tpath_type(unsigned int v);       /**< TaxiwayPath type string. */
const char BGL_API *bgl_str_tpath_edge(unsigned int v);       /**< TaxiwayPath edge line string. */
const char BGL_API *bgl_str_heli_type(unsigned int v);        /**< Helipad marking type string. */
const char BGL_API *bgl_str_parking_type(unsigned int v);     /**< TaxiwayParking type string. */
const char BGL_API *bgl_str_pushback(unsigned int v);         /**< TaxiwayParking pushBack string. */
const char BGL_API *bgl_str_leg_type(unsigned int v);         /**< ARINC-424 approach leg type code. */
const char BGL_API *bgl_str_fix_type(unsigned int v);         /**< Approach/leg fixType string. */
const char BGL_API *bgl_str_boundary_type(unsigned int v);    /**< Airspace Boundary type string. */
const char BGL_API *bgl_str_boundary_alt_type(unsigned int v);/**< Boundary altitude type (MSL/AGL/UNLIMITED). */
const char BGL_API *bgl_str_beacon_type(unsigned int v);      /**< Beacon type (CIVILIAN/MILITARY). */
const char BGL_API *bgl_str_beacon_base(unsigned int v);      /**< Beacon baseType (AIRPORT/SEA_BASE/HELIPORT). */
const char BGL_API *bgl_str_day_of_week(unsigned int v);      /**< TimeZone DST day-of-week string. */
const char BGL_API *bgl_str_dst_region(unsigned int v);       /**< Legacy FS9 TimeZone DST region string. */
const char BGL_API *bgl_str_section_name(bgl_section_bit bit);/**< Canonical section bitset name. */
const char BGL_API *bgl_str_sim_version(bgl_sim_version v);   /**< Simulator dialect display name. */
/** @} */

/**
 * @brief Parse a simulator format dialect name
 *        (@c auto, @c fs9, @c fsx, @c p3dv4, @c p3dv5, @c msfs2020, @c msfs2024).
 * @param name Case-insensitive dialect name or alias (e.g. @c p3dv6 -> ::BGL_SIM_P3DV5).
 * @return Matching ::bgl_sim_version value, or -1 if unrecognized.
 */
int BGL_API bgl_sim_version_from_name(const char *name);

/**
 * @brief Wide (@c wchar_t) counterpart to bgl_sim_version_from_name().
 * @param name Case-insensitive wide dialect name.
 * @return Matching ::bgl_sim_version value, or -1 if unrecognized.
 */
int BGL_API bgl_sim_version_from_name_w(const wchar_t *name);

/**
 * @brief Format parking/jetway gate name (e.g. @c "GATE", @c "GATE_A"..@c "GATE_Z").
 * @param code Raw binary parking name code.
 * @param buf  Destination string buffer.
 * @param cap  Size of @p buf in bytes.
 */
void BGL_API bgl_format_parking_name(unsigned int code, char *buf, size_t cap);

/**
 * @brief Format runway number (0 -> @c "36", 1..36 -> @c "01"..@c "36", 37..44 -> @c "NORTH"..).
 * @param code Raw binary runway number code.
 * @param buf  Destination string buffer.
 * @param cap  Size of @p buf in bytes.
 */
void BGL_API bgl_format_rwy_number(unsigned int code, char *buf, size_t cap);

/**
 * @brief Return the bitmask of valid XML attributes for an Approach Leg type.
 * @param leg_type Binary ARINC-424 leg type index (1..23).
 * @return Bitmask combining @c BGL_LEG_ATTR_* flags.
 */
dg_u16 BGL_API bgl_leg_attr_mask(unsigned int leg_type);

/**
 * @defgroup bgl_leg_attrs Approach Leg Attribute Bitmask Flags
 * @{
 */
#define BGL_LEG_ATTR_FLYOVER          0x0001U /**< Emit @c flyOver attribute. */
#define BGL_LEG_ATTR_FIXTYPE          0x0002U /**< Emit @c fixType attribute. */
#define BGL_LEG_ATTR_FIXREGION        0x0004U /**< Emit @c fixRegion attribute. */
#define BGL_LEG_ATTR_FIXIDENT         0x0008U /**< Emit @c fixIdent attribute. */
#define BGL_LEG_ATTR_TURNDIRECTION    0x0010U /**< Emit @c turnDirection attribute. */
#define BGL_LEG_ATTR_RECTYPE          0x0020U /**< Emit @c recommendedType attribute. */
#define BGL_LEG_ATTR_RECREGION        0x0040U /**< Emit @c recommendedRegion attribute. */
#define BGL_LEG_ATTR_RECIDENT         0x0080U /**< Emit @c recommendedIdent attribute. */
#define BGL_LEG_ATTR_THETA            0x0100U /**< Emit @c theta attribute. */
#define BGL_LEG_ATTR_RHO              0x0200U /**< Emit @c rho attribute. */
#define BGL_LEG_ATTR_COURSE           0x0400U /**< Emit @c magneticCourse or @c trueCourse. */
#define BGL_LEG_ATTR_TIME_OR_DIST     0x0800U /**< Emit @c time or @c distance. */
#define BGL_LEG_ATTR_ALT_DESC         0x1000U /**< Emit @c altitudeDescriptor. */
#define BGL_LEG_ATTR_ALT1             0x2000U /**< Emit @c altitude1. */
#define BGL_LEG_ATTR_ALT2             0x4000U /**< Emit @c altitude2. */
/** @} */

/**
 * @defgroup bgl_decoders Packed BGL Coordinate, Magvar, & Identifier Decoders
 * @{
 */
/** @brief Convert a packed 32-bit BGL latitude integer into decimal degrees. */
double BGL_API bgl_fslat_to_deg(long packed_lat);
/** @brief Convert a packed 32-bit BGL longitude integer into decimal degrees. */
double BGL_API bgl_fslon_to_deg(long packed_lon);
/** @brief Normalize raw BGL magnetic variation degrees into [-180, +180]. */
double BGL_API bgl_magvar_deg(double raw_magvar);

/** @brief Apply a local Cartesian East/North offset (metres) to a lat/lon anchor. */
void BGL_API bgl_cartesian_offset(double lat_deg, double lon_deg,
                                  double dx_m, double dy_m,
                                  double *out_lat, double *out_lon);

/** @brief Decode a standard 5-bit-shifted base-38 BGL ICAO/ident word. */
void BGL_API bgl_decode_icao(dg_u32 packed, char *out, size_t cap);
/** @brief Decode an MSFS 2024 6-bit-shifted base-38 BGL ICAO word (@c 0x0113). */
void BGL_API bgl_decode_icao_fs24(dg_u32 packed, char *out, size_t cap);
/** @brief Decode an unshifted base-38 ILS identifier word. */
void BGL_API bgl_decode_ils_ident(dg_u32 packed, char *out, size_t cap);
/** @brief Decode a 2-character ICAO region code from a packed BGL region word. */
void BGL_API bgl_decode_region(dg_u32 packed, char *out, size_t cap);
/** @} */

/**
 * @defgroup bgl_fuel Fuel Bitmask Helpers
 * @{
 */
/** @brief Return the number of distinct FS fuel types in a Services/Trigger bitmask. */
size_t      BGL_API bgl_fuel_type_count(void);
/** @brief Return the BGLComp fuel type string for index @p idx. */
const char  BGL_API *bgl_fuel_type_name(size_t idx);
/** @brief Decode fuel availability (@c "YES", @c "PRIOR_REQUEST", @c "UNKNOWN", or @c NULL). */
const char  BGL_API *bgl_fuel_availability(dg_u32 fuel_mask, size_t idx);
/** @} */

/**
 * @defgroup bgl_guid_helpers Portable 128-bit GUID Helpers
 * @{
 */
/** @brief Read a 16-byte little-endian binary GUID from @p fm. */
int  BGL_API bgl_guid_read(dg_filemap *fm, bgl_guid *out);
/** @brief Parse an FSX (@c {xxxxxxxx-...}) or FS9 (32-hex) GUID string into ::bgl_guid. */
int  BGL_API bgl_guid_parse(const char *str, bgl_guid *out);
/** @brief Return non-zero if all 16 bytes of @p g are zero. */
int  BGL_API bgl_guid_is_nil(const bgl_guid *g);
/** @brief Format @p g in canonical FSX/P3D/MSFS braced RFC-4122 lowercase form. */
void BGL_API bgl_guid_format_fsx(const bgl_guid *g, char *out, size_t cap);
/** @brief Format @p g in legacy 32-character FS2004 hex form. */
void BGL_API bgl_guid_format_fs9(const bgl_guid *g, char *out, size_t cap);
/** @} */

/* =========================================================================
 * Section Type <-> Bitset Mapping & CLI List Parsers (Narrow & Wide)
 * ========================================================================= */

/**
 * @brief Map a BGL section type ID (e.g. ::BGL_SEC_VOR) to a ::bgl_section_bit.
 * @param section_type Top-level 32-bit BGL section type ID.
 * @return Bit index in [0 .. BGL_BIT_COUNT - 1], or -1 if unmapped.
 */
int BGL_API bgl_section_bit_from_type(dg_u32 section_type);

/**
 * @brief Parse a single section name (case-insensitive) into a ::bgl_section_bit.
 * @param name Section name or alias (e.g. @c "vor", @c "mkb", @c "scenery").
 * @return Bit index in [0 .. BGL_BIT_COUNT - 1], or -1 if unrecognized.
 */
int BGL_API bgl_section_bit_from_name(const char *name);

/**
 * @brief Wide (@c wchar_t) counterpart to bgl_section_bit_from_name().
 * @param name Wide section name or alias.
 * @return Bit index in [0 .. BGL_BIT_COUNT - 1], or -1 if unrecognized.
 */
int BGL_API bgl_section_bit_from_name_w(const wchar_t *name);

/**
 * @brief Parse a comma/semicolon-separated list of section names and set (or
 *        clear) the corresponding bits in @p bs.
 *
 * @param bs      Target libdglib bitset (sized to at least ::BGL_BIT_COUNT).
 * @param list    Comma-separated list (e.g. @c "vor,ndb,timezone,exclusions").
 * @param set_val Non-zero to set matching bits; zero to clear matching bits.
 * @param bad_tok Optional @c sbuf receiving the first unrecognized token on error.
 * @return 0 on success, or -1 if an invalid token was encountered.
 */
int BGL_API bgl_section_parse_list(bitset *bs, const char *list,
                                   int set_val, sbuf *bad_tok);

/**
 * @brief Wide (@c wchar_t) counterpart to bgl_section_parse_list().
 * @param bs      Target libdglib bitset.
 * @param list    Wide comma/semicolon-separated section list.
 * @param set_val Non-zero to set matching bits; zero to clear matching bits.
 * @param bad_tok Optional @c sbuf_w receiving the first unrecognized token on error.
 * @return 0 on success, or -1 if an invalid token was encountered.
 */
int BGL_API bgl_section_parse_list_w(bitset *bs, const wchar_t *list,
                                     int set_val, sbuf_w *bad_tok);

#ifdef __cplusplus
}
#endif

#endif /* BGL_TABLES_H */
