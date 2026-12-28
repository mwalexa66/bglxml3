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
 * @file bgl_types.h
 * @brief Portable ANSI C89 BGL constants, simulator dialects, section bitset
 *        indices, error codes, and decoded record structures for @c libbglscan.
 */

#ifndef BGL_TYPES_H
#define BGL_TYPES_H

#include "libdglib.h"

/* =========================================================================
 * Library Symbol Visibility (independent of libdglib's EXPORT macro)
 * ========================================================================= */
#ifndef BGL_API
#  if defined(BGLSCAN_BUILDING_DLL)
#    if defined(_WIN32) || defined(__CYGWIN__)
#      define BGL_API __declspec(dllexport)
#    elif defined(__GNUC__) && __GNUC__ >= 4
#      define BGL_API __attribute__((visibility("default")))
#    else
#      define BGL_API
#    endif
#  elif defined(BGLSCAN_USING_DLL)
#    if defined(_WIN32) || defined(__CYGWIN__)
#      define BGL_API __declspec(dllimport)
#    else
#      define BGL_API
#    endif
#  else
#    define BGL_API
#  endif
#endif

/**
 * @defgroup bgl_status Version & Status Codes
 * @{
 */
#define BGLXML_VERSION_STR      "3.0.0" /**< BGLXML / libbglscan release version string. */

#define BGL_OK                   0   /**< Operation completed successfully. */
#define BGL_ERR_INVALID         -1   /**< Invalid NULL or out-of-range argument. */
#define BGL_ERR_IO              -2   /**< File open, read, or write failure. */
#define BGL_ERR_FORMAT          -3   /**< Input is not a valid FS9/FSX/P3D/MSFS BGL file. */
#define BGL_ERR_NOMEM           -4   /**< Memory allocation failure. */
#define BGL_ERR_TRUNCATED       -5   /**< Unexpected end of BGL stream/record. */
#define BGL_ERR_ABORTED         -6   /**< Scan aborted by a SAX callback. */
/** @} */

/**
 * @defgroup bgl_hdr_const BGL Binary Header & Coordinate Constants
 * @{
 */
#define BGL_HEADER_STAMP        0x0201U      /**< Expected BGL header stamp word. */
#define BGL_HEADER_MAGIC        134551555UL  /**< Expected BGL magic dword (@c 0x08051803). */
#define BGL_HEADER_SIZE         56U          /**< Byte size of the BGL file header. */
#define BGL_SECTION_HDR_SIZE    20U          /**< Byte size of a top-level section header. */
#define BGL_SUBSECTION_HDR_SIZE 16U          /**< Byte size of a QMID subsection header. */

#define BGL_MAX_SOUTH           536870912.0  /**< Packed BGL latitude scale factor (2^29). */
#define BGL_MAX_EAST            805306368.0  /**< Packed BGL longitude scale factor (3 * 2^28). */
/** @} */

/**
 * @defgroup bgl_sec_ids BGL Top-Level Section Type IDs
 * @{
 */
#define BGL_SEC_NONE                0x0000UL /**< Empty/sentinel section type. */
#define BGL_SEC_COPYRIGHT           0x0001UL /**< Copyright metadata section. */
#define BGL_SEC_GUID                0x0002UL /**< GUID metadata section. */
#define BGL_SEC_AIRPORT             0x0003UL /**< Airport facility section. */
#define BGL_SEC_VOR                 0x0013UL /**< VOR/ILS/DME navaid section. */
#define BGL_SEC_TACAN               0x0015UL /**< TACAN navaid section. */
#define BGL_SEC_NDB                 0x0017UL /**< NDB navaid section. */
#define BGL_SEC_MARKER              0x0018UL /**< Marker beacon section. */
#define BGL_SEC_BOUNDARY            0x0020UL /**< Airspace boundary section. */
#define BGL_SEC_WAYPOINT            0x0022UL /**< Enroute/terminal waypoint section. */
#define BGL_SEC_GEOPOL              0x0023UL /**< Geopolitical/coastline vector section. */
#define BGL_SEC_SCENERY_OBJ         0x0025UL /**< SceneryObject placement section. */
#define BGL_SEC_NAMELIST            0x0027UL /**< Airport NameList section (FS9-MSFS 2020). */
#define BGL_SEC_VOR_INDEX           0x0028UL /**< VOR search index section. */
#define BGL_SEC_NDB_INDEX           0x0029UL /**< NDB search index section. */
#define BGL_SEC_WPT_INDEX           0x002AUL /**< Waypoint search index section. */
#define BGL_SEC_MODEL_DATA          0x002BUL /**< MDL / MSFS glTF ModelData section. */
#define BGL_SEC_AIRPORT_SUMMARY     0x002CUL /**< FS9/FSX AirportSummary index section. */
#define BGL_SEC_EXCLUSION           0x002EUL /**< ExclusionRectangle section. */
#define BGL_SEC_TIMEZONE            0x002FUL /**< TimeZone section (FS9 20B / FSX 24B). */
#define BGL_SEC_MODEL_META_MSFS     0x0030UL /**< MSFS glTF model metadata section. */
#define BGL_SEC_NAMELIST_FS24       0x0035UL /**< MSFS 2024 NameList section (28B ICAO entries). */
#define BGL_SEC_AIRPORT_SUMMARY_P3D 0x00AAUL /**< Prepar3D v5/v6 AirportSummary section. */
/** @} */

/**
 * @brief Simulator BGL format dialect (auto-detected or CLI-specified).
 */
typedef enum bgl_sim_version {
    BGL_SIM_AUTO     = 0, /**< Auto-detect from binary record IDs. */
    BGL_SIM_FS9      = 1, /**< Flight Simulator 2004 (FS9). */
    BGL_SIM_FSX      = 2, /**< FSX / Prepar3D v1-v3. */
    BGL_SIM_P3DV4    = 3, /**< Prepar3D v4 (0x3E/0x40/0x41 materialSet records). */
    BGL_SIM_P3DV5    = 4, /**< Prepar3D v5/v6 (0xAA/0xAB..0xB0, 0x13 sloped records). */
    BGL_SIM_MSFS2020 = 5, /**< MSFS 2020 (0x56/0xCE/0xD3/0xD4/0xDB/0xE7/0xFA, glTF). */
    BGL_SIM_MSFS2024 = 6  /**< MSFS 2024 (0x113/0x35/0xD0, 64-bit SceneryObject coords). */
} bgl_sim_version;

/**
 * @brief Section bitset indices for libdglib @c bitset exclusion/inclusion filters.
 */
typedef enum bgl_section_bit {
    BGL_BIT_AIRPORT = 0,  /**< Airport facility section (@c 0x0003). */
    BGL_BIT_VOR,          /**< VOR/ILS section (@c 0x0013). */
    BGL_BIT_NDB,          /**< NDB section (@c 0x0017). */
    BGL_BIT_MARKER,       /**< Marker beacon section (@c 0x0018). */
    BGL_BIT_BOUNDARY,     /**< Airspace boundary section (@c 0x0020). */
    BGL_BIT_WAYPOINT,     /**< Waypoint section (@c 0x0022). */
    BGL_BIT_GEOPOL,       /**< Geopol vector section (@c 0x0023). */
    BGL_BIT_SCENERY_OBJ,  /**< SceneryObject section (@c 0x0025). */
    BGL_BIT_NAMELIST,     /**< NameList section (@c 0x0027 / @c 0x0035). */
    BGL_BIT_MODEL_DATA,   /**< ModelData section (@c 0x002B). */
    BGL_BIT_EXCLUSION,    /**< ExclusionRectangle section (@c 0x002E). */
    BGL_BIT_TIMEZONE,     /**< TimeZone section (@c 0x002F). */
    BGL_BIT_COUNT         /**< Total number of filterable section bits. */
} bgl_section_bit;

/**
 * @defgroup bgl_rec_ids Record & Sub-Record Type IDs
 * @{
 */
#define BGL_REC_AIRPORT_FS9         0x0003U /**< FS2004 Airport record (52B header). */
#define BGL_REC_RUNWAY              0x0004U /**< FS9/FSX Runway sub-record (52B header). */
#define BGL_REC_OFFSET_PRIM         0x0005U /**< Primary OffsetThreshold sub-record. */
#define BGL_REC_OFFSET_SEC          0x0006U /**< Secondary OffsetThreshold sub-record. */
#define BGL_REC_BLASTPAD_PRIM       0x0007U /**< Primary BlastPad sub-record. */
#define BGL_REC_BLASTPAD_SEC        0x0008U /**< Secondary BlastPad sub-record. */
#define BGL_REC_OVERRUN_PRIM        0x0009U /**< Primary Overrun sub-record. */
#define BGL_REC_OVERRUN_SEC         0x000AU /**< Secondary Overrun sub-record. */
#define BGL_REC_VASI_PRIM_LEFT      0x000BU /**< Primary left VASI/PAPI sub-record. */
#define BGL_REC_VASI_PRIM_RIGHT     0x000CU /**< Primary right VASI/PAPI sub-record. */
#define BGL_REC_VASI_SEC_LEFT       0x000DU /**< Secondary left VASI/PAPI sub-record. */
#define BGL_REC_VASI_SEC_RIGHT      0x000EU /**< Secondary right VASI/PAPI sub-record. */
#define BGL_REC_APPLIGHTS_PRIM      0x000FU /**< Primary ApproachLights sub-record. */
#define BGL_REC_APPLIGHTS_SEC       0x0010U /**< Secondary ApproachLights sub-record. */
#define BGL_REC_START               0x0011U /**< Airport Start position sub-record. */
#define BGL_REC_COM                 0x0012U /**< Airport/Boundary COM frequency sub-record. */
#define BGL_REC_VOR_ILS             0x0013U /**< VOR or ILS primary record. */
#define BGL_REC_ILS_LOCALIZER       0x0014U /**< ILS Localizer sub-record. */
#define BGL_REC_ILS_GLIDESLOPE      0x0015U /**< ILS GlideSlope sub-record. */
#define BGL_REC_DME                 0x0016U /**< VOR/ILS DME sub-record. */
#define BGL_REC_NDB                 0x0017U /**< Enroute or terminal NDB record. */
#define BGL_REC_MARKER              0x0018U /**< Marker beacon record. */
#define BGL_REC_NAME                0x0019U /**< Name string sub-record. */
#define BGL_REC_TAXIWAY_POINT       0x001AU /**< FS9/FSX/MSFS TaxiwayPoint list. */
#define BGL_REC_TAXIWAY_PARKING_FS9 0x001BU /**< FS2004 TaxiwayParking list. */
#define BGL_REC_TAXIWAY_PATH        0x001CU /**< FS9/FSX TaxiwayPath list. */
#define BGL_REC_TAXI_NAME           0x001DU /**< TaxiName dictionary list. */
#define BGL_REC_BOUNDARY            0x0020U /**< Airspace Boundary record. */
#define BGL_REC_BOUNDARY_GEOM       0x0021U /**< Airspace Boundary geometry block. */
#define BGL_REC_WAYPOINT            0x0022U /**< Enroute/terminal Waypoint record. */
#define BGL_REC_GEOPOL              0x0023U /**< Geopol coastline/border record. */
#define BGL_REC_APPROACH            0x0024U /**< FS9/FSX/P3D Instrument Approach record. */
#define BGL_REC_HELIPAD             0x0026U /**< Airport Helipad sub-record. */
#define BGL_REC_NAMELIST            0x0027U /**< NameList record. */
#define BGL_REC_TRANSITION          0x002CU /**< Approach Transition sub-record. */
#define BGL_REC_APPROACH_LEGS       0x002DU /**< ApproachLegs list (44B/leg). */
#define BGL_REC_MISSED_LEGS         0x002EU /**< MissedApproachLegs list (44B/leg). */
#define BGL_REC_TRANSITION_LEGS     0x002FU /**< TransitionLegs list (44B/leg). */
#define BGL_REC_APRON_DETAIL        0x0030U /**< FS9/FSX Apron detail sub-record. */
#define BGL_REC_APRON_EDGE_LIGHTS   0x0031U /**< ApronEdgeLights sub-record. */
#define BGL_REC_DELETE_AIRPORT      0x0033U /**< DeleteAirport sub-record. */
#define BGL_REC_APRON               0x0037U /**< FS9/FSX Apron polygon sub-record. */
#define BGL_REC_BLAST_FENCE         0x0038U /**< BlastFence sub-record. */
#define BGL_REC_BOUNDARY_FENCE      0x0039U /**< BoundaryFence sub-record. */
#define BGL_REC_JETWAY              0x003AU /**< FSX/P3D Jetway sub-record. */
#define BGL_REC_APRON_MESH_FSX      0x003BU /**< Compiled FSX Apron triangulation mesh. */
#define BGL_REC_AIRPORT_FSX         0x003CU /**< FSX/P3Dv1-v4 Airport record (56B header). */
#define BGL_REC_TAXIWAY_PARKING_FSX 0x003DU /**< FSX/P3Dv1-v4 TaxiwayParking list. */
#define BGL_REC_RUNWAY_P3D          0x003EU /**< P3Dv4/v5 Runway sub-record (68B header). */
#define BGL_REC_TAXIWAY_PATH_P3DV4  0x0040U /**< P3Dv4 TaxiwayPath list (36B/entry). */
#define BGL_REC_APRON_DETAIL_P3DV4  0x0041U /**< P3Dv4 ApronDetail with materialSet GUID. */
#define BGL_REC_AIRPORT_FS20        0x0056U /**< MSFS 2020 Airport record (68B header). */
#define BGL_REC_TOWER_OBJ           0x0066U /**< Tower embedded SceneryObject wrapper. */
#define BGL_REC_AIRPORT_P3DV5       0x00ABU /**< P3Dv5/v6 Airport record (60B header). */
#define BGL_REC_TAXIWAY_POINT_P3DV5 0x00ACU /**< P3Dv5/v6 sloped TaxiwayPoint list (16B/entry). */
#define BGL_REC_TAXIWAY_PARK_P3DV5  0x00ADU /**< P3Dv5/v6 sloped TaxiwayParking list. */
#define BGL_REC_TAXIWAY_PATH_P3DV5  0x00AEU /**< P3Dv5/v6 TaxiwayPath list (40B/entry). */
#define BGL_REC_APRON_P3DV5         0x00AFU /**< P3Dv5/v6 sloped Apron polygon. */
#define BGL_REC_APRON_DETAIL_P3DV5  0x00B0U /**< P3Dv5/v6 ApronDetail sub-record. */
#define BGL_REC_RUNWAY_MSFS         0x00CEU /**< MSFS 2020/2024 Runway sub-record (96B header). */
#define BGL_REC_PAINTED_LINE_MSFS   0x00CFU /**< MSFS PaintedLine sub-record. */
#define BGL_REC_APRON_FS24          0x00D0U /**< MSFS 2024 Apron polygon sub-record. */
#define BGL_REC_APRON_FS20          0x00D3U /**< MSFS 2020 Apron polygon sub-record. */
#define BGL_REC_TAXIWAY_PATH_MSFS   0x00D4U /**< MSFS TaxiwayPath list (48B/entry). */
#define BGL_REC_TAXISIGN_MSFS       0x00D9U /**< MSFS airport-embedded TaxiwaySign. */
#define BGL_REC_DELETE_NAV_MSFS     0x00DBU /**< MSFS inline DeleteNavigation record. */
#define BGL_REC_JETWAY_MSFS         0x00DEU /**< MSFS Jetway sub-record (18B header). */
#define BGL_REC_APPLIGHTS_PRIM_MSFS 0x00DFU /**< MSFS Primary ApproachLights sub-record. */
#define BGL_REC_APPLIGHTS_SEC_MSFS  0x00E0U /**< MSFS Secondary ApproachLights sub-record. */
#define BGL_REC_TAXIWAY_PARK_MSFS   0x00E7U /**< MSFS TaxiwayParking list (56B+codes). */
#define BGL_REC_SCENERY_OBJ_MSFS    0x00E8U /**< MSFS airport-embedded SceneryObject wrapper. */
#define BGL_REC_TRANSITION_MSFS     0x00F3U /**< MSFS Approach Transition sub-record. */
#define BGL_REC_APPROACH_LEGS_MSFS  0x00F4U /**< MSFS ApproachLegs list (72B/leg). */
#define BGL_REC_MISSED_LEGS_MSFS    0x00F5U /**< MSFS MissedApproachLegs list (72B/leg). */
#define BGL_REC_TRANS_LEGS_MSFS     0x00F6U /**< MSFS TransitionLegs list (72B/leg). */
#define BGL_REC_APPROACH_MSFS       0x00FAU /**< MSFS Instrument Approach record (36B header). */
#define BGL_REC_AIRPORT_FS24        0x0113U /**< MSFS 2024 Airport record (92B header). */
/** @} */

/**
 * @defgroup bgl_scn_ids SceneryObject, Building, & Trigger Sub-Record IDs
 * @{
 */
#define BGL_SCN_BUILDING            0x0001U /**< FS9 GenericBuilding SceneryObject. */
#define BGL_SCN_LIBRARY_OBJ         0x0002U /**< FS9 LibraryObject SceneryObject. */
#define BGL_SCN_WINDSOCK            0x0003U /**< FS9 Windsock SceneryObject. */
#define BGL_SCN_EFFECT              0x0004U /**< FS9 Effect SceneryObject. */
#define BGL_SCN_TAXISIGN            0x0005U /**< FS9 TaxiwaySign collection. */
#define BGL_SCN_TRIGGER             0x0007U /**< FS9 Trigger SceneryObject. */
#define BGL_SCN_FSX_BASE            0x000AU /**< First FSX-style SceneryObject ID (has InstanceId). */
#define BGL_SCN_BUILDING_FSX        0x000AU /**< FSX GenericBuilding SceneryObject. */
#define BGL_SCN_LIBRARY_OBJ_FSX     0x000BU /**< FSX/P3D/MSFS LibraryObject SceneryObject. */
#define BGL_SCN_WINDSOCK_FSX        0x000CU /**< FSX Windsock SceneryObject. */
#define BGL_SCN_EFFECT_FSX          0x000DU /**< FSX Effect SceneryObject. */
#define BGL_SCN_TAXISIGN_FSX        0x000EU /**< FSX TaxiwaySign collection. */
#define BGL_SCN_TRIGGER_FSX         0x0010U /**< FSX Trigger SceneryObject. */
#define BGL_SCN_ATTACHED_OBJ_FSX    0x0011U /**< FSX/P3D bracketed AttachedObject. */
#define BGL_SCN_TAXISIGN_P3DV5      0x0013U /**< P3Dv5/v6 sloped TaxiwaySign collection. */
#define BGL_SCN_SIMOBJ_MSFS         0x001DU /**< MSFS SimObject placement (used by Jetways). */
#define BGL_SCN_ATTACHED            0x1000U /**< FS9 inline AttachedObject marker. */
#define BGL_SCN_ATTACHED_FSX        0x1002U /**< FSX/P3D AttachedObject open bracket. */
#define BGL_SCN_ATTACHED_END_FSX    0x1003U /**< FSX/P3D AttachedObject close bracket. */

#define BGL_BLDG_FLAT_ROOF          0x0004U /**< Rectangular flat-roof building subtype. */
#define BGL_BLDG_RIDGE_ROOF         0x0006U /**< Rectangular ridge-roof building subtype. */
#define BGL_BLDG_PEAKED_ROOF        0x0007U /**< Rectangular peaked-roof building subtype. */
#define BGL_BLDG_SLANT_ROOF         0x0008U /**< Rectangular slant-roof building subtype. */
#define BGL_BLDG_PYRAMIDAL          0x0009U /**< Pyramidal building subtype. */
#define BGL_BLDG_MULTISIDED         0x000AU /**< Multi-sided polygon building subtype. */

#define BGL_TRIGGER_REFUEL_REPAIR   0x0000U /**< Refuel/repair trigger subtype. */
#define BGL_TRIGGER_WEATHER         0x0001U /**< Weather (thermal/ridge lift) trigger subtype. */
/** @} */

/**
 * @defgroup bgl_flags Record Flag Masks & Bit Definitions
 * @{
 */
#define BGL_VOR_TYPE_TERMINAL       0x01U   /**< Terminal VOR class. */
#define BGL_VOR_TYPE_LOW            0x02U   /**< Low-altitude VOR class. */
#define BGL_VOR_TYPE_HIGH           0x03U   /**< High-altitude VOR class. */
#define BGL_VOR_TYPE_ILS            0x04U   /**< ILS localizer class. */
#define BGL_VOR_TYPE_VOT            0x05U   /**< VOT test facility class. */

#define BGL_VOR_FLAG_HAS_VOR        0x01U   /**< Station transmits VOR/LOC signal. */
#define BGL_VOR_FLAG_BACKCOURSE     0x04U   /**< ILS back-course enabled. */
#define BGL_VOR_FLAG_HAS_GS         0x08U   /**< ILS has GlideSlope sub-record. */
#define BGL_VOR_FLAG_HAS_DME        0x10U   /**< Station has DME sub-record. */

#define BGL_EXC_ALL                 0x0008U /**< Exclude all objects (FS9/FSX/P3D). */
#define BGL_EXC_BEACON              0x0010U /**< Exclude beacon objects. */
#define BGL_EXC_EFFECT              0x0020U /**< Exclude effect objects. */
#define BGL_EXC_BUILDING            0x0040U /**< Exclude generic building objects. */
#define BGL_EXC_LIBOBJ              0x0080U /**< Exclude library objects. */
#define BGL_EXC_TAXIWAY_SIGN        0x0100U /**< Exclude taxiway signs. */
#define BGL_EXC_TRIGGER             0x0200U /**< Exclude triggers. */
#define BGL_EXC_WINDSOCK            0x0400U /**< Exclude windsocks. */
#define BGL_EXC_EXTRUSION_BRIDGE    0x0800U /**< Exclude extrusion bridges (FSX+). */
#define BGL_EXC_MSFS_ALL            0x4000U /**< MSFS excludeAllObjects flag. */

#define BGL_DEL_APPROACHES          0x0001U /**< DeleteAirport: deleteAllApproaches. */
#define BGL_DEL_APRON_LIGHTS        0x0002U /**< DeleteAirport: deleteAllApronLights. */
#define BGL_DEL_APRONS              0x0004U /**< DeleteAirport: deleteAllAprons. */
#define BGL_DEL_FREQUENCIES         0x0008U /**< DeleteAirport: deleteAllFrequencies. */
#define BGL_DEL_HELIPADS            0x0010U /**< DeleteAirport: deleteAllHelipads. */
#define BGL_DEL_RUNWAYS             0x0020U /**< DeleteAirport: deleteAllRunways. */
#define BGL_DEL_STARTS              0x0040U /**< DeleteAirport: deleteAllStarts. */
#define BGL_DEL_TAXIWAYS            0x0080U /**< DeleteAirport: deleteAllTaxiways. */
#define BGL_DEL_BLAST_FENCES        0x0100U /**< DeleteAirport: deleteAllBlastFences. */
#define BGL_DEL_BOUNDARY_FENCES     0x0200U /**< DeleteAirport: deleteAllBoundaryFences. */
#define BGL_DEL_JETWAYS             0x0400U /**< DeleteAirport: deleteAllJetways. */
#define BGL_DEL_CONTROL_TOWERS      0x0800U /**< DeleteAirport: deleteAllControlTowers. */

#define BGL_RWY_SURF_MASK           0x007FU /**< Runway surface enum bitmask. */
#define BGL_RWY_SURF_TRANSPARENT    0x0080U /**< P3D/MSFS transparent runway bit. */

#define BGL_MARK_EDGES              0x0001U /**< Runway marking: edges. */
#define BGL_MARK_THRESHOLD          0x0002U /**< Runway marking: threshold. */
#define BGL_MARK_FIXED_DIST         0x0004U /**< Runway marking: fixedDistance. */
#define BGL_MARK_TOUCHDOWN          0x0008U /**< Runway marking: touchdown. */
#define BGL_MARK_DASHES             0x0010U /**< Runway marking: dashes. */
#define BGL_MARK_IDENT              0x0020U /**< Runway marking: ident. */
#define BGL_MARK_PRECISION          0x0040U /**< Runway marking: precision. */
#define BGL_MARK_EDGE_PAVEMENT      0x0080U /**< Runway marking: edgePavement. */
#define BGL_MARK_SINGLE_END         0x0100U /**< Runway marking: singleEnd. */
#define BGL_MARK_PRIMARY_CLOSED     0x0200U /**< Runway marking: primaryClosed. */
#define BGL_MARK_SECONDARY_CLOSED   0x0400U /**< Runway marking: secondaryClosed. */
#define BGL_MARK_PRIMARY_STOL       0x0800U /**< Runway marking: primaryStol. */
#define BGL_MARK_SECONDARY_STOL     0x1000U /**< Runway marking: secondaryStol. */

#define BGL_RWY_LIGHT_EDGE_MASK     0x03U   /**< Runway edge light intensity bits. */
#define BGL_RWY_LIGHT_CENTER_MASK   0x0CU   /**< Runway centerline light intensity bits. */
#define BGL_RWY_LIGHT_CENTER_RED    0x10U   /**< Runway centerRed flag. */

#define BGL_PAT_NO_PRIM_TAKEOFF     0x01U   /**< Disallow primary takeoff. */
#define BGL_PAT_NO_PRIM_LANDING     0x02U   /**< Disallow primary landing. */
#define BGL_PAT_PRIMARY_RIGHT       0x04U   /**< Primary right-hand traffic pattern. */
#define BGL_PAT_NO_SEC_TAKEOFF      0x08U   /**< Disallow secondary takeoff. */
#define BGL_PAT_NO_SEC_LANDING      0x10U   /**< Disallow secondary landing. */
#define BGL_PAT_SECONDARY_RIGHT     0x20U   /**< Secondary right-hand traffic pattern. */

#define BGL_APPLIGHT_SYSTEM_MASK    0x0FU   /**< Approach lighting system enum bits. */
#define BGL_APPLIGHT_ENDLIGHTS      0x20U   /**< Runway endLights flag. */
#define BGL_APPLIGHT_REIL           0x40U   /**< Runway REIL flag. */
#define BGL_APPLIGHT_TOUCHDOWN      0x80U   /**< Touchdown zone lights flag. */

#define BGL_HELI_TYPE_MASK          0x0FU   /**< Helipad type enum bits. */
#define BGL_HELI_TRANSPARENT        0x10U   /**< Transparent helipad flag. */
#define BGL_HELI_CLOSED             0x20U   /**< Closed helipad flag. */

#define BGL_APRON_DRAW_SURFACE      0x01U   /**< Apron drawSurface flag. */
#define BGL_APRON_DRAW_DETAIL       0x02U   /**< Apron drawDetail flag. */

#define BGL_TPATH_TYPE_MASK         0x0FU   /**< TaxiwayPath type enum bits. */
#define BGL_TPATH_DRAW_SURFACE      0x20U   /**< TaxiwayPath drawSurface flag. */
#define BGL_TPATH_DRAW_DETAIL       0x40U   /**< TaxiwayPath drawDetail flag. */

#define BGL_TPATH_CENTERLINE        0x01U   /**< TaxiwayPath centerline paint. */
#define BGL_TPATH_CENTERLINE_LIGHT  0x02U   /**< TaxiwayPath centerline lights. */
#define BGL_TPATH_LEFT_SOLID        0x04U   /**< TaxiwayPath left solid edge. */
#define BGL_TPATH_LEFT_DASHED       0x08U   /**< TaxiwayPath left dashed edge. */
#define BGL_TPATH_LEFT_SOLID_DASH   0x0CU   /**< TaxiwayPath left solid-dashed edge. */
#define BGL_TPATH_LEFT_LIGHTED      0x10U   /**< TaxiwayPath left edge lights. */
#define BGL_TPATH_RIGHT_SOLID       0x20U   /**< TaxiwayPath right solid edge. */
#define BGL_TPATH_RIGHT_DASHED      0x40U   /**< TaxiwayPath right dashed edge. */
#define BGL_TPATH_RIGHT_SOLID_DASH  0x60U   /**< TaxiwayPath right solid-dashed edge. */
#define BGL_TPATH_RIGHT_LIGHTED     0x80U   /**< TaxiwayPath right edge lights. */

#define BGL_PARK_NAME_MASK          0x3FU   /**< TaxiwayParking name code mask. */
#define BGL_PARK_PUSHBACK_MASK      0xC0U   /**< TaxiwayParking pushBack bits. */
#define BGL_PARK_TYPE_MASK          0x000FU /**< TaxiwayParking type enum mask. */

#define BGL_APPR_GPS_OVERLAY        0x08U   /**< Approach gpsOverlay flag. */
#define BGL_TRANS_TYPE_FULL         0x01U   /**< Full approach transition. */
#define BGL_TRANS_TYPE_DME          0x02U   /**< DME arc approach transition. */

#define BGL_LEG_FLAG_TRUE_COURSE    0x01U   /**< Leg course is true (not magnetic). */
#define BGL_LEG_FLAG_TIME           0x02U   /**< Leg uses time instead of distance. */
#define BGL_LEG_FLAG_FLY_OVER       0x04U   /**< Leg fix is fly-over. */

#define BGL_FIX_VOR                 0x02U   /**< Fix type: VOR. */
#define BGL_FIX_NDB                 0x03U   /**< Fix type: NDB. */
#define BGL_FIX_TERMINAL_NDB        0x04U   /**< Fix type: TERMINAL_NDB. */
#define BGL_FIX_WAYPOINT            0x05U   /**< Fix type: WAYPOINT. */
#define BGL_FIX_TERMINAL_WAYPOINT   0x06U   /**< Fix type: TERMINAL_WAYPOINT. */
#define BGL_FIX_LOCALIZER           0x08U   /**< Fix type: LOCALIZER. */
#define BGL_FIX_RUNWAY              0x09U   /**< Fix type: RUNWAY (P3Dv5/MSFS). */

#define BGL_GEOPOL_BOUNDARY         0x4000U /**< Geopol political boundary flag. */
#define BGL_GEOPOL_COASTLINE        0x8000U /**< Geopol coastline flag. */
/** @} */

/* =========================================================================
 * Portable Basic Value Types
 * ========================================================================= */

/** @brief Portable 128-bit GUID matching Windows/BGL little-endian binary layout. */
typedef struct bgl_guid {
    dg_u32 data1;    /**< First 32-bit GUID component. */
    dg_u16 data2;    /**< Second 16-bit GUID component. */
    dg_u16 data3;    /**< Third 16-bit GUID component. */
    dg_u8  data4[8]; /**< Final 8 GUID bytes in big-endian sequence. */
} bgl_guid;

/** @brief Portable 64-bit Windows FILETIME value from BGL file header. */
typedef struct bgl_filetime {
    dg_u32 low;  /**< Low 32 bits of 100ns FILETIME count. */
    dg_u32 high; /**< High 32 bits of 100ns FILETIME count. */
} bgl_filetime;

/** @brief RGBA color triplet + alpha byte. */
typedef struct bgl_rgba {
    dg_u8 r; /**< Red channel (0..255). */
    dg_u8 g; /**< Green channel (0..255). */
    dg_u8 b; /**< Blue channel (0..255). */
    dg_u8 a; /**< Alpha channel (0..255). */
} bgl_rgba;

/** @brief Decoded geographic point (decimal degrees). */
typedef struct bgl_latlon {
    double lat; /**< Latitude in decimal degrees (-90..+90). */
    double lon; /**< Longitude in decimal degrees (-180..+180). */
} bgl_latlon;

/* =========================================================================
 * Decoded BGL Header & Section Metadata
 * ========================================================================= */

/** @brief Decoded 56-byte BGL facility file header. */
typedef struct bgl_header {
    dg_u16       stamp;         /**< Format stamp (::BGL_HEADER_STAMP). */
    dg_u32       header_size;   /**< Declared header byte length (56). */
    bgl_filetime compile_time;  /**< BGL compile timestamp (Windows FILETIME). */
    dg_u32       magic;         /**< Magic signature (::BGL_HEADER_MAGIC). */
    dg_u32       section_count; /**< Number of top-level section headers. */
    dg_u32       qmid[8];       /**< QMID bounding-box words. */
} bgl_header;

/** @brief Top-level BGL section descriptor. */
typedef struct bgl_section_info {
    dg_u32 type;         /**< Section type ID (@c BGL_SEC_*). */
    dg_u32 flags;        /**< Section flags (non-zero high word indicates terrain/CVX). */
    dg_u32 group_count;  /**< Number of subsection entries in table. */
    dg_u32 group_offset; /**< File offset of subsection table. */
    dg_u32 table_size;   /**< Byte length of subsection table. */
} bgl_section_info;

/** @brief Subsection (QMID tile) descriptor inside a section. */
typedef struct bgl_subsection_info {
    dg_u32 section_type; /**< Owning top-level section type ID. */
    dg_u32 qmid_id;      /**< QMID spatial tile identifier. */
    dg_u32 record_count; /**< Number of records in this subsection. */
    dg_u32 data_offset;  /**< File offset of subsection record data. */
    dg_u32 data_size;    /**< Byte length of subsection record data. */
} bgl_subsection_info;

/* =========================================================================
 * Navaid, Airspace, World, Exclusion, and TimeZone Decoded Records
 * ========================================================================= */

/** @brief Decoded DME sub-record (shared by VOR and ILS). */
typedef struct bgl_dme {
    double lat;     /**< DME latitude (decimal degrees). */
    double lon;     /**< DME longitude (decimal degrees). */
    double alt_m;   /**< DME elevation (metres MSL). */
    double range_m; /**< DME reception range (metres). */
} bgl_dme;

/** @brief Decoded VOR / VOR-DME / DME-only record. */
typedef struct bgl_vor {
    size_t      file_offset; /**< Byte offset of record in BGL file. */
    dg_u8       vor_type;    /**< VOR class (@c BGL_VOR_TYPE_*). */
    dg_u8       flags;       /**< VOR/DME capability flags (@c BGL_VOR_FLAG_*). */
    double      lat;         /**< Latitude (decimal degrees). */
    double      lon;         /**< Longitude (decimal degrees). */
    double      alt_m;       /**< Elevation (metres MSL). */
    double      freq_mhz;    /**< Frequency in MHz. */
    double      range_m;     /**< Reception range in metres. */
    double      magvar;      /**< Magnetic variation in degrees. */
    char        ident[8];    /**< NUL-terminated station ident. */
    char        region[4];   /**< NUL-terminated 2-letter ICAO region. */
    const sbuf *name;        /**< Slab-pooled sbuf holding VOR name (borrowed). */
    int         has_dme;     /**< Non-zero if a DME sub-record is present. */
    int         dme_only;    /**< Non-zero if station is DME-only (no VOR). */
    bgl_dme     dme;         /**< Decoded DME data when @c has_dme != 0. */
} bgl_vor;

/** @brief Decoded NDB record (enroute or terminal). */
typedef struct bgl_ndb {
    size_t      file_offset; /**< Byte offset of record in BGL file. */
    dg_u16      ndb_type;    /**< NDB power class (0..3). */
    int         is_terminal; /**< Non-zero if nested inside an Airport. */
    double      lat;         /**< Latitude (decimal degrees). */
    double      lon;         /**< Longitude (decimal degrees). */
    double      alt_m;       /**< Elevation (metres MSL). */
    double      freq_khz;    /**< Frequency in kHz. */
    double      range_m;     /**< Reception range in metres. */
    double      magvar;      /**< Magnetic variation in degrees. */
    char        ident[8];    /**< NUL-terminated NDB ident. */
    char        region[4];   /**< NUL-terminated 2-letter ICAO region. */
    const sbuf *name;        /**< Slab-pooled sbuf holding NDB name (borrowed). */
} bgl_ndb;

/** @brief Decoded Marker Beacon record (INNER/MIDDLE/OUTER/BACKCOURSE). */
typedef struct bgl_marker {
    size_t file_offset; /**< Byte offset of record in BGL file. */
    dg_u8  marker_type; /**< Marker class (0=INNER..3=BACKCOURSE). */
    double lat;         /**< Latitude (decimal degrees). */
    double lon;         /**< Longitude (decimal degrees). */
    double alt_m;       /**< Elevation (metres MSL). */
    double heading;     /**< True heading in degrees. */
    char   ident[8];    /**< NUL-terminated marker ident. */
    char   region[4];   /**< NUL-terminated 2-letter ICAO region. */
} bgl_marker;

/** @brief Decoded airway route segment attached to a Waypoint. */
typedef struct bgl_route {
    dg_u8  route_type;    /**< Route type (1=VICTOR, 2=JET, 3=BOTH). */
    char   name[10];      /**< NUL-terminated airway designator. */
    int    has_prev;      /**< Non-zero if previous fix is populated. */
    char   prev_ident[8]; /**< Previous waypoint ident. */
    char   prev_region[4];/**< Previous waypoint ICAO region. */
    double prev_alt_m;    /**< Minimum altitude on incoming leg (metres). */
    int    has_next;      /**< Non-zero if next fix is populated. */
    char   next_ident[8]; /**< Next waypoint ident. */
    char   next_region[4];/**< Next waypoint ICAO region. */
    double next_alt_m;    /**< Minimum altitude on outgoing leg (metres). */
} bgl_route;

/** @brief Decoded Waypoint record (enroute or terminal). */
typedef struct bgl_waypoint {
    size_t           file_offset; /**< Byte offset of record in BGL file. */
    dg_u8            wpt_type;    /**< Waypoint type code (1..7). */
    int              is_terminal; /**< Non-zero if owned by an Airport. */
    double           lat;         /**< Latitude (decimal degrees). */
    double           lon;         /**< Longitude (decimal degrees). */
    double           magvar;      /**< Magnetic variation in degrees. */
    char             ident[8];    /**< NUL-terminated waypoint ident. */
    char             region[4];   /**< NUL-terminated 2-letter ICAO region. */
    const bgl_route *routes;      /**< Array of attached airway routes (borrowed). */
    size_t           route_count; /**< Number of elements in @c routes. */
} bgl_waypoint;

/** @brief Airspace boundary geometry primitive (Start, Line, Origin, Arc, Circle). */
typedef enum bgl_boundary_elem_kind {
    BGL_BDRY_START   = 1, /**< Polygon start point. */
    BGL_BDRY_LINE    = 2, /**< Straight line segment to point. */
    BGL_BDRY_ORIGIN  = 3, /**< Center origin for subsequent arcs/circles. */
    BGL_BDRY_ARC_CW  = 4, /**< Clockwise arc endpoint. */
    BGL_BDRY_ARC_CCW = 5, /**< Counter-clockwise arc endpoint. */
    BGL_BDRY_CIRCLE  = 6  /**< Full circle radius around origin. */
} bgl_boundary_elem_kind;

/** @brief Single decoded geometry element inside a Boundary record. */
typedef struct bgl_boundary_elem {
    bgl_boundary_elem_kind kind;     /**< Geometry primitive kind. */
    dg_u8                  index;    /**< Arc/Circle origin index. */
    double                 lat;      /**< Point latitude (decimal degrees). */
    double                 lon;      /**< Point longitude (decimal degrees). */
    double                 radius_m; /**< Circle radius in metres (for ::BGL_BDRY_CIRCLE). */
} bgl_boundary_elem;

/** @brief Decoded airspace Boundary header record. */
typedef struct bgl_boundary {
    size_t      file_offset;   /**< Byte offset of record in BGL file. */
    dg_u8       boundary_type; /**< Airspace class/type code. */
    dg_u8       min_alt_type;  /**< Minimum altitude reference (MSL/AGL/UNLIMITED). */
    dg_u8       max_alt_type;  /**< Maximum altitude reference (MSL/AGL/UNLIMITED). */
    double      min_alt_m;     /**< Lower altitude limit in metres. */
    double      max_alt_m;     /**< Upper altitude limit in metres. */
    double      min_lat;       /**< Bounding box south latitude. */
    double      min_lon;       /**< Bounding box west longitude. */
    double      max_lat;       /**< Bounding box north latitude. */
    double      max_lon;       /**< Bounding box east longitude. */
    const sbuf *name;          /**< Boundary name (may be empty, borrowed). */
    int         has_com;       /**< Non-zero if an ARTCC/Center COM frequency exists. */
    dg_u16      com_type;      /**< Center COM type code. */
    double      com_freq_mhz;  /**< Center COM frequency in MHz. */
    const sbuf *com_name;      /**< Center COM name (when @c has_com != 0). */
} bgl_boundary;

/** @brief Decoded Geopol vector record header. */
typedef struct bgl_geopol {
    size_t file_offset;  /**< Byte offset of record in BGL file. */
    int    is_boundary;  /**< 1 = BOUNDARY, 0 = COASTLINE. */
    double min_lat;      /**< Bounding box south latitude. */
    double min_lon;      /**< Bounding box west longitude. */
    double max_lat;      /**< Bounding box north latitude. */
    double max_lon;      /**< Bounding box east longitude. */
    size_t vertex_count; /**< Total vertices emitted via @c on_geopol_vertex. */
} bgl_geopol;

/** @brief Decoded ExclusionRectangle record. */
typedef struct bgl_exclusion {
    size_t file_offset; /**< Byte offset of record in BGL file. */
    dg_u16 flags;       /**< Exclusion bitmask (@c BGL_EXC_*). */
    double lat_min;     /**< South latitude bound (degrees). */
    double lat_max;     /**< North latitude bound (degrees). */
    double lon_min;     /**< West longitude bound (degrees). */
    double lon_max;     /**< East longitude bound (degrees). */
} bgl_exclusion;

/** @brief Decoded TimeZone record (supports both FSX 24-byte and FS9 20-byte). */
typedef struct bgl_timezone {
    size_t file_offset;    /**< Byte offset of record in BGL file. */
    int    is_fsx;         /**< 1 = 24-byte FSX record, 0 = 20-byte FS9 record. */
    double lat_min;        /**< South latitude bound (degrees). */
    double lat_max;        /**< North latitude bound (degrees). */
    double lon_min;        /**< West longitude bound (degrees). */
    double lon_max;        /**< East longitude bound (degrees). */
    int    time_deviation; /**< Deviation in minutes from GMT (-1440..+1440). */
    dg_u8  priority;       /**< Override priority (0..255). */
    dg_u8  dst_region;     /**< Legacy FS9 DST preset (0=NONE..5), 0 for FSX. */
    int    dst_time_shift; /**< Additional DST minutes (-120..+120). */
    dg_u16 dst_start_doy;  /**< Start day-of-year base (1..366, or 0 if no DST). */
    dg_u8  dst_start_dow;  /**< Start day-of-week (0=ANY, 1=SUNDAY..7=SATURDAY). */
    dg_u16 dst_end_doy;    /**< End day-of-year base (1..366, or 0 if no DST). */
    dg_u8  dst_end_dow;    /**< End day-of-week (0=ANY, 1=SUNDAY..7=SATURDAY). */
} bgl_timezone;

/** @brief Decoded ModelData entry (includes zero-copy view of raw MDL/glTF bytes). */
typedef struct bgl_model_data {
    size_t               file_offset;   /**< Byte offset of payload in BGL file. */
    bgl_guid             guid;          /**< Model 128-bit GUID. */
    const sbuf          *friendly_name; /**< Friendly name from objlib, or NULL. */
    const unsigned char *mdl_bytes;     /**< Pointer into mapped BGL file. */
    size_t               mdl_size;      /**< Byte length of MDL/glTF payload. */
    int                  is_gltf;       /**< Non-zero for MSFS RIFF-GLTF payload. */
} bgl_model_data;

/* =========================================================================
 * Scenery Objects (LibraryObject, Windsock, Effect, Trigger, Building)
 * ========================================================================= */

/** @brief Common SceneryObject placement header. */
typedef struct bgl_scenery_obj {
    size_t   file_offset;     /**< Byte offset of record in BGL file. */
    dg_u16   obj_id;          /**< Raw SceneryObject sub-record ID (@c BGL_SCN_*). */
    int      is_fsx;          /**< Non-zero for FSX/P3D/MSFS format (>= 0x000A). */
    int      has_instance_id; /**< Non-zero if a non-nil InstanceId GUID is present. */
    bgl_guid instance_id;     /**< FSX+ placement InstanceId GUID. */
    double   lat;             /**< Placement latitude (decimal degrees). */
    double   lon;             /**< Placement longitude (decimal degrees). */
    double   alt_m;           /**< Placement altitude (metres). */
    int      alt_is_agl;      /**< Non-zero if altitude is AGL (otherwise MSL). */
    double   pitch;           /**< Pitch angle (degrees). */
    double   bank;            /**< Bank angle (degrees). */
    double   heading;         /**< True heading (degrees). */
    dg_u32   complexity;      /**< Image complexity level (0..5). */
} bgl_scenery_obj;

/** @brief Optional AttachedObject + Beacon nested in a LibraryObject. */
typedef struct bgl_attached_obj {
    int         present;                /**< Non-zero if an AttachedObject is present. */
    const sbuf *attachpoint_name;       /**< Attachpoint name (borrowed). */
    double      pitch;                  /**< Relative pitch (degrees). */
    double      bank;                   /**< Relative bank (degrees). */
    double      heading;                /**< Relative heading (degrees). */
    int         has_beacon;             /**< Non-zero if an attached Beacon is present. */
    dg_u8       beacon_civilian_or_mil; /**< 0 = CIVILIAN, 1 = MILITARY. */
    dg_u8       beacon_base_type;       /**< 0 = AIRPORT, 1 = SEA_BASE, 2 = HELIPORT. */
} bgl_attached_obj;

/** @brief Decoded LibraryObject payload. */
typedef struct bgl_library_obj {
    int              is_fsx;        /**< Non-zero for FSX+ GUID formatting. */
    bgl_guid         guid;          /**< Referenced model GUID. */
    const sbuf      *friendly_name; /**< Lookup from library_objects htab, or NULL. */
    double           scale;         /**< Uniform scale factor. */
    bgl_attached_obj attached;      /**< Optional attached object / beacon. */
} bgl_library_obj;

/** @brief Decoded Windsock payload. */
typedef struct bgl_windsock {
    double   pole_height; /**< Pole height in metres. */
    double   sock_length; /**< Sock length in metres. */
    bgl_rgba pole_color;  /**< Pole RGBA color. */
    bgl_rgba sock_color;  /**< Sock RGBA color. */
    int      lighted;     /**< Non-zero if illuminated at night. */
} bgl_windsock;

/** @brief Decoded Effect payload. */
typedef struct bgl_effect {
    const sbuf *effect_name;   /**< Effect filename without extension (borrowed). */
    const sbuf *effect_params; /**< Optional effect parameters string (borrowed). */
} bgl_effect;

/** @brief Single (biasX, biasZ) vertex in a Trigger footprint. */
typedef struct bgl_trigger_vertex {
    double bias_x; /**< Local East offset in metres. */
    double bias_z; /**< Local North offset in metres. */
} bgl_trigger_vertex;

/** @brief Decoded Trigger payload (REFUEL_REPAIR or WEATHER). */
typedef struct bgl_trigger {
    dg_u16                    trigger_type;    /**< Trigger subtype (@c BGL_TRIGGER_*). */
    double                    trigger_height;  /**< Trigger vertical height in metres. */
    dg_u32                    fuel_mask;       /**< Fuel bitmask (valid for REFUEL_REPAIR). */
    dg_u16                    weather_type;    /**< Weather type (valid for WEATHER). */
    double                    weather_heading; /**< Wind/lift heading (valid for WEATHER). */
    double                    weather_scalar;  /**< Weather intensity scalar (valid for WEATHER). */
    const bgl_trigger_vertex *vertices;        /**< Footprint vertices (borrowed). */
    size_t                    vertex_count;    /**< Number of footprint vertices. */
} bgl_trigger;

/** @brief Decoded GenericBuilding payload (all 6 roof/shape subtypes). */
typedef struct bgl_building {
    double scale;            /**< Overall building scale. */
    dg_u16 subtype;          /**< Roof/shape subtype (@c BGL_BLDG_*). */
    dg_u16 bottom_texture;   /**< Bottom floor texture index. */
    dg_u16 roof_texture;     /**< Roof texture index. */
    dg_u16 top_texture;      /**< Top floor texture index. */
    dg_u16 window_texture;   /**< Window floor texture index. */
    dg_u16 sides_count;      /**< Side count (for ::BGL_BLDG_MULTISIDED). */
    dg_u16 size_x;           /**< Width along X axis (metres). */
    dg_u16 size_z;           /**< Depth along Z axis (metres). */
    dg_u16 size_top_x;       /**< Top width along X (pyramidal). */
    dg_u16 size_top_z;       /**< Top depth along Z (pyramidal). */
    dg_u16 size_bottom_y;    /**< Bottom section height (metres). */
    dg_u16 tex_idx_bottom_x; /**< Bottom texture repeat X. */
    dg_u16 tex_idx_bottom_z; /**< Bottom texture repeat Z. */
    dg_u16 size_window_y;    /**< Window section height (metres). */
    dg_u16 tex_idx_window_x; /**< Window texture repeat X. */
    dg_u16 tex_idx_window_y; /**< Window texture repeat Y. */
    dg_u16 tex_idx_window_z; /**< Window texture repeat Z. */
    dg_u16 size_top_y;       /**< Top section height (metres). */
    dg_u16 tex_idx_top_x;    /**< Top texture repeat X. */
    dg_u16 tex_idx_top_z;    /**< Top texture repeat Z. */
    dg_u16 size_roof_y;      /**< Roof height (metres). */
    dg_u16 tex_idx_roof_x;   /**< Roof texture repeat X. */
    dg_u16 tex_idx_roof_y;   /**< Roof texture repeat Y. */
    dg_u16 tex_idx_roof_z;   /**< Roof texture repeat Z. */
    dg_u16 gable_texture;    /**< Gable texture index (ridge/slant). */
    dg_u16 tex_idx_gable_y;  /**< Gable texture repeat Y. */
    dg_u16 tex_idx_gable_z;  /**< Gable texture repeat Z. */
    dg_u16 face_texture;     /**< Slant face texture index. */
    dg_u16 tex_idx_face_x;   /**< Slant face texture repeat X. */
    dg_u16 tex_idx_face_y;   /**< Slant face texture repeat Y. */
} bgl_building;

/* =========================================================================
 * Airport & Airport Sub-Record Decoded Structures
 * ========================================================================= */

/** @brief Decoded Airport header record (FS9, FSX, P3Dv5, MSFS 2020, MSFS 2024). */
typedef struct bgl_airport {
    size_t          file_offset;    /**< Byte offset of Airport record in BGL file. */
    int             is_fsx;         /**< Non-zero for FSX/P3D/MSFS airports. */
    bgl_sim_version sim_version;    /**< Detected format of this Airport record. */
    char            ident[8];       /**< NUL-terminated airport ICAO code. */
    const sbuf     *name;           /**< Airport display name (borrowed). */
    const sbuf     *city;           /**< City name from NameList, or NULL. */
    const sbuf     *state;          /**< State/province name from NameList, or NULL. */
    const sbuf     *country;        /**< Country name from NameList, or NULL. */
    const sbuf     *region;         /**< Region name from NameList, or NULL. */
    double          lat;            /**< Airport reference latitude (decimal degrees). */
    double          lon;            /**< Airport reference longitude (decimal degrees). */
    double          alt_m;          /**< Airport elevation (metres MSL). */
    double          magvar;         /**< Magnetic variation (degrees). */
    double          traffic_scalar; /**< AI traffic scalar (0.01..1.0, FSX+). */
    dg_u32          services_mask;  /**< Airport fuel Services bitmask. */
    int             has_tower;      /**< Non-zero if a valid Tower viewpoint exists. */
    double          tower_lat;      /**< Tower viewpoint latitude. */
    double          tower_lon;      /**< Tower viewpoint longitude. */
    double          tower_alt_m;    /**< Tower viewpoint elevation (metres MSL). */
} bgl_airport;

/** @brief Decoded Airport Tower header. */
typedef struct bgl_tower {
    double lat;                 /**< Tower latitude (decimal degrees). */
    double lon;                 /**< Tower longitude (decimal degrees). */
    double alt_m;               /**< Tower elevation (metres MSL). */
    int    has_scenery_objects; /**< Non-zero if @c 0x0066 SceneryObjects follow. */
} bgl_tower;

/** @brief DeleteRunway entry inside DeleteAirport. */
typedef struct bgl_delete_runway {
    dg_u8 surface;    /**< Runway surface code. */
    dg_u8 number;     /**< Runway number code. */
    dg_u8 designator; /**< Runway designator code. */
} bgl_delete_runway;

/** @brief DeleteStart entry inside DeleteAirport. */
typedef struct bgl_delete_start {
    dg_u8 start_type; /**< Start type code. */
    dg_u8 number;     /**< Runway number code. */
    dg_u8 designator; /**< Runway designator code. */
} bgl_delete_start;

/** @brief DeleteFrequency entry inside DeleteAirport. */
typedef struct bgl_delete_freq {
    dg_u8  com_type; /**< COM frequency type code. */
    double freq_mhz; /**< Frequency in MHz. */
} bgl_delete_freq;

/** @brief Decoded DeleteAirport record. */
typedef struct bgl_delete_airport {
    size_t                   file_offset;  /**< Byte offset in BGL file. */
    int                      is_fsx;       /**< Non-zero for FSX+ extended flags. */
    dg_u16                   flags;        /**< Deletion bitmask (@c BGL_DEL_*). */
    const bgl_delete_runway *runways;      /**< Array of DeleteRunway entries (borrowed). */
    size_t                   runway_count; /**< Number of DeleteRunway entries. */
    const bgl_delete_start  *starts;       /**< Array of DeleteStart entries (borrowed). */
    size_t                   start_count;  /**< Number of DeleteStart entries. */
    const bgl_delete_freq   *freqs;        /**< Array of DeleteFrequency entries (borrowed). */
    size_t                   freq_count;   /**< Number of DeleteFrequency entries. */
} bgl_delete_airport;

/** @brief Decoded Airport COM frequency record. */
typedef struct bgl_com {
    size_t      file_offset; /**< Byte offset in BGL file. */
    dg_u16      com_type;    /**< COM type index (low byte of raw type word). */
    dg_u8       flags;       /**< High byte of raw type word (@c 0x07 in P3Dv5). */
    double      freq_mhz;    /**< Frequency in MHz. */
    const sbuf *name;        /**< Facility callsign/name (borrowed). */
} bgl_com;

/** @brief Decoded Runway header record (FS9/FSX, P3Dv4/v5, MSFS 2020/2024). */
typedef struct bgl_runway {
    size_t   file_offset;          /**< Byte offset in BGL file. */
    dg_u16   surface;              /**< Surface enum code (0..24). */
    int      transparent;          /**< P3D/MSFS transparent runway flag (bit @c 0x80). */
    dg_u8    primary_number;       /**< Primary runway number code. */
    dg_u8    primary_designator;   /**< Primary designator code. */
    dg_u8    secondary_number;     /**< Secondary runway number code. */
    dg_u8    secondary_designator; /**< Secondary designator code. */
    double   lat;                  /**< Runway center latitude (decimal degrees). */
    double   lon;                  /**< Runway center longitude (decimal degrees). */
    double   alt_m;                /**< Runway elevation (metres MSL). */
    double   length_m;             /**< Runway length (metres). */
    double   width_m;              /**< Runway width (metres). */
    double   heading;              /**< True heading (degrees). */
    double   pattern_alt_m;        /**< Traffic pattern altitude (metres AGL). */
    dg_u16   markings;             /**< Runway markings bitmask (@c BGL_MARK_*). */
    dg_u8    lights;               /**< Edge/centerline lights bitmask. */
    dg_u8    pattern_flags;        /**< Takeoff/landing/pattern flags (@c BGL_PAT_*). */
    int      has_material_set;     /**< Non-zero if P3Dv4+/MSFS materialSet GUID is non-nil. */
    bgl_guid material_set;         /**< P3Dv4+/MSFS materialSet GUID. */
} bgl_runway;

/** @brief Decoded Runway extension (OffsetThreshold, BlastPad, or Overrun). */
typedef struct bgl_runway_ext {
    dg_u16 rec_id;       /**< ::BGL_REC_OFFSET_PRIM .. ::BGL_REC_OVERRUN_SEC. */
    int    is_secondary; /**< Non-zero for secondary runway end. */
    dg_u16 surface;      /**< Extension surface code. */
    double length_m;     /**< Extension length (metres). */
    double width_m;      /**< Extension width (metres). */
} bgl_runway_ext;

/** @brief Decoded Runway ApproachLights sub-record. */
typedef struct bgl_approach_lights {
    int   is_secondary; /**< Non-zero for secondary runway end. */
    dg_u8 system;       /**< Approach light system enum (0..15). */
    dg_u8 strobes;      /**< Number of sequenced flashing strobes. */
    int   reil;         /**< Non-zero if REIL lights present. */
    int   touchdown;    /**< Non-zero if touchdown zone lights present. */
    int   end_lights;   /**< Non-zero if runway end lights present. */
} bgl_approach_lights;

/** @brief Decoded Runway VASI sub-record. */
typedef struct bgl_vasi {
    int    is_secondary;  /**< Non-zero for secondary runway end. */
    int    is_right_side; /**< Non-zero for right side of runway. */
    dg_u16 vasi_type;     /**< VASI/PAPI system code. */
    double bias_x_m;      /**< Lateral offset from centerline (metres). */
    double bias_z_m;      /**< Longitudinal offset from center (metres). */
    double spacing_m;     /**< Spacing between light bars (metres). */
    double pitch;         /**< Glide path angle (degrees). */
} bgl_vasi;

/** @brief Decoded ILS GlideSlope sub-record. */
typedef struct bgl_glideslope {
    double lat;     /**< GlideSlope transmitter latitude. */
    double lon;     /**< GlideSlope transmitter longitude. */
    double alt_m;   /**< GlideSlope elevation (metres MSL). */
    double pitch;   /**< GlideSlope angle (degrees). */
    double range_m; /**< GlideSlope reception range (metres). */
} bgl_glideslope;

/** @brief Decoded ILS record attached to a Runway. */
typedef struct bgl_ils {
    size_t         file_offset;  /**< Byte offset of VOR/ILS record in BGL file. */
    double         lat;          /**< Localizer antenna latitude. */
    double         lon;          /**< Localizer antenna longitude. */
    double         alt_m;        /**< Localizer elevation (metres MSL). */
    double         heading;      /**< Localizer true course (degrees). */
    double         width;        /**< Localizer beam width (degrees). */
    double         freq_mhz;     /**< ILS frequency in MHz. */
    int            is_secondary; /**< Non-zero if serving secondary runway end. */
    int            back_course;  /**< Non-zero if back-course is enabled. */
    double         range_m;      /**< Localizer reception range (metres). */
    double         magvar;       /**< Magnetic variation (degrees). */
    char           ident[8];     /**< NUL-terminated ILS ident. */
    const sbuf    *name;         /**< ILS display name (borrowed). */
    int            has_gs;       /**< Non-zero if GlideSlope sub-record exists. */
    bgl_glideslope gs;           /**< Decoded GlideSlope when @c has_gs != 0. */
    int            has_dme;      /**< Non-zero if DME sub-record exists. */
    bgl_dme        dme;          /**< Decoded DME when @c has_dme != 0. */
} bgl_ils;

/** @brief Decoded Start position record. */
typedef struct bgl_start {
    size_t file_offset; /**< Byte offset in BGL file. */
    dg_u8  start_type;  /**< Start type (RUNWAY/WATER/HELIPAD). */
    double lat;         /**< Start latitude (decimal degrees). */
    double lon;         /**< Start longitude (decimal degrees). */
    double alt_m;       /**< Start elevation (metres MSL). */
    double heading;     /**< Initial true heading (degrees). */
    dg_u8  number;      /**< Runway number code. */
    dg_u8  designator;  /**< Runway designator code. */
} bgl_start;

/** @brief Decoded Helipad record. */
typedef struct bgl_helipad {
    size_t file_offset; /**< Byte offset in BGL file. */
    dg_u8  surface;     /**< Surface enum code. */
    dg_u8  heli_type;   /**< Helipad marking style code. */
    int    closed;      /**< Non-zero if closed. */
    int    transparent; /**< Non-zero if surface is transparent. */
    double lat;         /**< Center latitude (decimal degrees). */
    double lon;         /**< Center longitude (decimal degrees). */
    double alt_m;       /**< Elevation (metres MSL). */
    double length_m;    /**< Length (metres). */
    double width_m;     /**< Width (metres). */
    double heading;     /**< True heading (degrees). */
} bgl_helipad;

/** @brief Decoded Apron record with vertex array (FS9/FSX, P3Dv4/v5, MSFS 2020/2024). */
typedef struct bgl_apron {
    size_t            file_offset;      /**< Byte offset in BGL file. */
    dg_u8             surface;          /**< Apron surface enum code. */
    int               draw_surface;     /**< Non-zero if surface texture is drawn. */
    int               draw_detail;      /**< Non-zero if detail texture is drawn. */
    int               has_alt;          /**< Non-zero for P3Dv5 sloped apron altitude. */
    double            alt_m;            /**< Apron elevation (metres MSL, when @c has_alt). */
    int               has_material_set; /**< Non-zero if P3Dv4+/MSFS materialSet GUID is set. */
    bgl_guid          material_set;     /**< MaterialSet GUID. */
    const bgl_latlon *vertices;         /**< Polygon vertex array (borrowed). */
    size_t            vertex_count;     /**< Number of polygon vertices. */
} bgl_apron;

/** @brief Contiguous chain of vertices inside ApronEdgeLights. */
typedef struct bgl_edge_light_chain {
    const bgl_latlon *vertices;     /**< Ordered chain vertices (borrowed). */
    size_t            vertex_count; /**< Number of vertices in chain. */
} bgl_edge_light_chain;

/** @brief Decoded ApronEdgeLights record containing 1+ vertex chains. */
typedef struct bgl_apron_edge_lights {
    size_t                      file_offset; /**< Byte offset in BGL file. */
    const bgl_edge_light_chain *chains;      /**< Array of light chains (borrowed). */
    size_t                      chain_count; /**< Number of light chains. */
} bgl_apron_edge_lights;

/** @brief Decoded TaxiwayPoint entry (FS9/FSX/MSFS @c 0x1A & P3Dv5 @c 0xAC). */
typedef struct bgl_taxiway_point {
    dg_u32 index;       /**< Zero-based point index referenced by TaxiwayPath. */
    dg_u8  point_type;  /**< Point type (NORMAL, HOLD_SHORT, ILS_HOLD_SHORT, ...). */
    dg_u8  orientation; /**< Hold-short orientation (0=FORWARD, 1=REVERSE). */
    double lat;         /**< Point latitude (decimal degrees). */
    double lon;         /**< Point longitude (decimal degrees). */
    int    has_alt;     /**< Non-zero for P3Dv5 sloped point elevation. */
    double alt_m;       /**< Elevation (metres MSL, when @c has_alt != 0). */
} bgl_taxiway_point;

/** @brief Decoded TaxiwayParking entry (FS9, FSX, P3Dv5, MSFS). */
typedef struct bgl_taxiway_parking {
    dg_u32      index;         /**< Zero-based parking spot index. */
    dg_u8       pushback;      /**< Pushback direction code (NONE/LEFT/RIGHT/BOTH). */
    dg_u8       park_name;     /**< Parking/gate name code. */
    dg_u8       park_type;     /**< Parking spot class (RAMP_GA, GATE_HEAVY, ...). */
    dg_u16      number;        /**< Parking/gate number. */
    double      lat;           /**< Spot latitude (decimal degrees). */
    double      lon;           /**< Spot longitude (decimal degrees). */
    int         has_alt;       /**< Non-zero for P3Dv5 sloped parking elevation. */
    double      alt_m;         /**< Elevation (metres MSL, when @c has_alt != 0). */
    double      heading;       /**< True heading (degrees). */
    double      radius_m;      /**< Parking radius (metres). */
    int         is_fsx;        /**< Non-zero if FSX+ @c tee_offset values exist. */
    double      tee_offset[4]; /**< Up to 4 nosewheel tee offsets (metres). */
    const sbuf *airline_codes; /**< Comma-separated airline codes (or empty, borrowed). */
} bgl_taxiway_parking;

/** @brief Decoded TaxiName entry. */
typedef struct bgl_taxi_name {
    dg_u32 index;    /**< Zero-based TaxiName index referenced by TaxiwayPath. */
    char   name[12]; /**< NUL-terminated taxiway designator string. */
} bgl_taxi_name;

/** @brief Decoded TaxiwayPath entry (FS9/FSX, P3Dv4, P3Dv5, MSFS). */
typedef struct bgl_taxiway_path {
    dg_u8    path_type;           /**< Path type (TAXI, RUNWAY, PARKING, PATH, CLOSED, VEHICLE). */
    dg_u16   start_idx;           /**< Starting TaxiwayPoint index. */
    dg_u16   end_idx;             /**< Ending TaxiwayPoint (or TaxiwayParking) index. */
    dg_u8    designator;          /**< Runway designator (when @c path_type == RUNWAY). */
    dg_u16   number_or_name;      /**< Runway number or TaxiName index. */
    dg_u8    surface;             /**< Surface enum code. */
    double   width_m;             /**< Path width (metres). */
    long     weight_limit;        /**< Weight limit (pounds). */
    int      draw_surface;        /**< Non-zero if surface texture is drawn. */
    int      draw_detail;         /**< Non-zero if detail texture is drawn. */
    int      center_line;         /**< Non-zero if painted centerline is enabled. */
    int      center_line_lighted; /**< Non-zero if centerline lights are enabled. */
    dg_u8    left_edge;           /**< 0=NONE, 1=SOLID, 2=DASHED, 3=SOLID_DASHED. */
    int      left_edge_lighted;   /**< Non-zero if left edge lights are enabled. */
    dg_u8    right_edge;          /**< 0=NONE, 1=SOLID, 2=DASHED, 3=SOLID_DASHED. */
    int      right_edge_lighted;  /**< Non-zero if right edge lights are enabled. */
    int      has_material_set;    /**< Non-zero if P3Dv4+/MSFS materialSet GUID is set. */
    bgl_guid material_set;        /**< MaterialSet GUID. */
} bgl_taxiway_path;

/** @brief Decoded TaxiwaySign entry (FS9, FSX, P3Dv5, MSFS). */
typedef struct bgl_taxiway_sign {
    size_t      file_offset;   /**< Byte offset in BGL file. */
    double      lat;           /**< Sign latitude (decimal degrees). */
    double      lon;           /**< Sign longitude (decimal degrees). */
    int         has_alt;       /**< Non-zero for P3Dv5 sloped sign elevation. */
    double      alt_m;         /**< Elevation (metres MSL, when @c has_alt != 0). */
    double      heading;       /**< True heading (degrees). */
    dg_u8       size_code;     /**< Sign size class (1..5 -> SIZE1..SIZE5). */
    dg_u8       justification; /**< Sign justification code. */
    const sbuf *label;         /**< Sign text markup (borrowed). */
} bgl_taxiway_sign;

/** @brief Leg list kind inside an Approach or Transition. */
typedef enum bgl_leg_list_kind {
    BGL_LEGS_APPROACH = 0, /**< Main approach leg sequence. */
    BGL_LEGS_MISSED,       /**< Missed approach leg sequence. */
    BGL_LEGS_TRANSITION    /**< Approach transition leg sequence. */
} bgl_leg_list_kind;

/** @brief Decoded Instrument Approach Leg (44-byte FS9/FSX/P3D or 72-byte MSFS). */
typedef struct bgl_leg {
    dg_u8  leg_type;       /**< ARINC-424 leg type code (1..23). */
    dg_u8  alt_descriptor; /**< Altitude descriptor (1=A, 2=+, 3=-, 4=B). */
    dg_u8  turn_direction; /**< Turn direction (0=E, 1=L, 2=R). */
    dg_u8  flags;          /**< Leg flags (@c BGL_LEG_FLAG_*). */
    dg_u8  fix_type;       /**< Terminating fix type (@c BGL_FIX_*). */
    char   fix_ident[8];   /**< Terminating fix ident. */
    char   fix_region[4];  /**< Terminating fix ICAO region. */
    dg_u8  rec_type;       /**< Recommended navaid fix type. */
    char   rec_ident[8];   /**< Recommended navaid ident. */
    char   rec_region[4];  /**< Recommended navaid ICAO region. */
    double theta;          /**< Magnetic bearing from recommended navaid (degrees). */
    double rho;            /**< Distance from recommended navaid (metres). */
    double course;         /**< Magnetic or true course (degrees). */
    double time_or_dist;   /**< Leg duration (minutes) or distance (metres). */
    double altitude1_m;    /**< Primary altitude constraint (metres). */
    double altitude2_m;    /**< Secondary altitude constraint (metres). */
} bgl_leg;

/** @brief Decoded DME Arc attached to a DME Transition. */
typedef struct bgl_dme_arc {
    int    present;       /**< Non-zero if DME arc parameters are populated. */
    dg_u32 radial;        /**< Starting radial (degrees). */
    double distance_m;    /**< Arc radius distance (metres). */
    char   dme_region[4]; /**< DME station ICAO region. */
    char   dme_ident[8];  /**< DME station ident. */
} bgl_dme_arc;

/** @brief Decoded Approach Transition. */
typedef struct bgl_transition {
    dg_u8          trans_type;    /**< ::BGL_TRANS_TYPE_FULL or ::BGL_TRANS_TYPE_DME. */
    dg_u8          fix_type;      /**< Entry fix type (@c BGL_FIX_*). */
    char           fix_region[4]; /**< Entry fix ICAO region. */
    char           fix_ident[8];  /**< Entry fix ident. */
    double         altitude_m;    /**< Entry altitude (metres). */
    bgl_dme_arc    dme_arc;       /**< DME arc info when @c trans_type == DME. */
    const bgl_leg *legs;          /**< Transition legs array (borrowed). */
    size_t         leg_count;     /**< Number of transition legs. */
} bgl_transition;

/** @brief Decoded Airport Approach header. */
typedef struct bgl_approach {
    size_t file_offset;       /**< Byte offset in BGL file. */
    dg_u8  approach_type;     /**< Approach type (ILS, VOR, RNAV, GPS, ...). */
    dg_u8  runway_number;     /**< Runway number code. */
    dg_u8  designator;        /**< Runway designator code. */
    char   suffix;            /**< Optional suffix letter (or @c '\\0'). */
    int    gps_overlay;       /**< Non-zero if GPS overlay is authorized. */
    dg_u8  fix_type;          /**< Final approach fix type (@c BGL_FIX_*). */
    char   fix_region[4];     /**< Final approach fix ICAO region. */
    char   fix_ident[8];      /**< Final approach fix ident. */
    double altitude_m;        /**< FAF altitude (metres). */
    double heading;           /**< Final approach course (degrees). */
    double missed_altitude_m; /**< Missed approach altitude (metres). */
} bgl_approach;

/** @brief Decoded BlastFence or BoundaryFence record. */
typedef struct bgl_fence {
    size_t            file_offset;       /**< Byte offset in BGL file. */
    int               is_boundary_fence; /**< 1 = BoundaryFence, 0 = BlastFence. */
    bgl_guid          instance_id;       /**< Placement InstanceId GUID. */
    bgl_guid          profile_id;        /**< Fence profile GUID. */
    const bgl_latlon *vertices;          /**< Polyline vertex array (borrowed). */
    size_t            vertex_count;      /**< Number of vertices. */
} bgl_fence;

/** @brief Decoded FSX/P3D/MSFS Jetway header (scenery object follows via SAX events). */
typedef struct bgl_jetway {
    size_t file_offset;    /**< Byte offset in BGL file. */
    dg_u16 parking_number; /**< Associated parking/gate number. */
    dg_u16 gate_name;      /**< Associated gate name code. */
} bgl_jetway;

/** @brief Decoded MSFS SimObject payload (@c 0x001D inside SceneryObject/Jetway). */
typedef struct bgl_sim_obj {
    double      scale;           /**< Uniform scale factor. */
    const sbuf *container_title; /**< SimObject container title (borrowed). */
} bgl_sim_obj;

/** @brief Decoded MSFS PaintedLine record (@c 0x00CF inside Airport). */
typedef struct bgl_painted_line {
    size_t            file_offset;  /**< Byte offset in BGL file. */
    const bgl_latlon *vertices;     /**< Polyline vertex array (borrowed). */
    size_t            vertex_count; /**< Number of vertices. */
} bgl_painted_line;

/** @brief Unknown/unrecognized sub-record notification for diagnostic consumers. */
typedef struct bgl_unknown_rec {
    size_t               file_offset; /**< Byte offset in BGL file. */
    dg_u16               rec_id;      /**< Raw 16-bit sub-record type ID. */
    const unsigned char *bytes;       /**< Pointer into mapped BGL file. */
    size_t               length;      /**< Byte length of sub-record. */
} bgl_unknown_rec;

#endif /* BGL_TYPES_H */
