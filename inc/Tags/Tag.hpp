#pragma once

#include "Tags/TagProfileManager.hpp"
#include <map>
#include <string>
#include <vector>
#include <windows.h>

/**
 * @brief Identifies a single piece of aircraft information that a tag
 * profile line can display. New items just need adding here and to the
 * lookup table in Tag.cpp.
 */
enum class TagItemType
{
    Callsign,
    AcType,
    Wake,
    ASID,
    UkStand,
    FlightLevel,
    GroundSpeed,
    SystemId,
    SSR,
    SID
};

/**
 * @brief The set of live values available to populate a tag for a single
 * aircraft. Only the items relevant to the aircraft's current state need
 * to be populated; missing items are rendered as blank.
 */
struct TagData
{
    std::map<TagItemType, std::string> items;

    /**
     * @brief Get the value for a tag item, or an empty string if it has
     * not been supplied.
     */
    std::string Get(TagItemType type) const;
};

/**
 * @brief Draws aircraft tags: a data rectangle connected to its aircraft
 * by a straight white leader line.
 *
 * The leader line is constrained to one of the 8 cardinal/inter-cardinal
 * directions (N, NE, E, SE, S, SW, W, NW) and its length is clamped to
 * MAX_TAG_DISTANCE pixels. Tags that would otherwise overlap are nudged
 * apart along their own leader line direction so that neither obscures
 * the other.
 */
class Tag
{
    public:
    // Maximum distance (pixels) a tag may be placed from its aircraft
    static constexpr int MAX_TAG_DISTANCE = 120;

    // Minimum distance (pixels) a tag may be placed from its aircraft
    static constexpr int MIN_TAG_DISTANCE = 15;

    /**
     * @brief Reset the per-frame tag placement bookkeeping used for
     * overlap resolution. Must be called once before the first
     * DrawTagForAircraft call of each radar refresh.
     */
    static void BeginFrame();

    /**
     * @brief Draw the tag (and leader line) for a single aircraft and
     * register it so subsequent calls this frame can detect/resolve
     * overlaps with it.
     *
     * @param hDC Device context to draw into
     * @param aircraftScreenPos Screen position of the aircraft symbol
     * @param tagData The data to render inside the tag
     * @param profileManager Provides tag layout/colour information
     * @param isCorrelated Whether the flight plan is correlated
     * @param isDeparture Whether the aircraft is a departure
     * @param isArrival Whether the aircraft is an arrival
     * @param groundSpeed Current ground speed in knots
     * @param offsetX Desired horizontal offset of the tag centre from the
     * aircraft, in pixels (will be snapped to a cardinal direction and
     * clamped to the allowed distance range)
     * @param offsetY Desired vertical offset of the tag centre from the
     * aircraft, in pixels (see offsetX)
     * @return The screen rectangle occupied by the drawn tag, or an
     * empty (all-zero) rectangle if nothing was drawn
     */
    static RECT DrawTagForAircraft(HDC hDC,
                                   POINT aircraftScreenPos,
                                   const TagData & tagData,
                                   TagProfileManager & profileManager,
                                   bool isCorrelated,
                                   bool isDeparture,
                                   bool isArrival,
                                   double groundSpeed,
                                   int offsetX,
                                   int offsetY);

    private:
    // A tag already drawn during the current frame, kept so later tags
    // can detect and resolve overlaps against it
    struct Placement
    {
        std::string callsign;
        RECT rect;
        double dirX;
        double dirY;
    };

    // Tags already drawn during the current frame
    static std::vector<Placement> placedTags;

    // The raw (un-snapped) offset last requested by the caller for each
    // callsign, so a genuine drag (the caller passing a new offset) can
    // be told apart from the same offset being repeated frame after
    // frame
    static std::map<std::string, POINT> lastRequestedOffset;

    // The final, collision-resolved offset used for each callsign last
    // frame; reused as the starting point for overlap resolution so a
    // tag's position stays stable across frames instead of jumping
    // around when unrelated aircraft move in and out of range
    static std::map<std::string, POINT> lastResolvedOffset;

    /**
     * @brief Snap a requested pixel offset onto the nearest of the 8
     * cardinal directions and clamp its length to
     * [MIN_TAG_DISTANCE, MAX_TAG_DISTANCE].
     * @param outDirX/outDirY Receives the unit direction vector chosen
     */
    static POINT SnapToCardinalDirection(double offsetX,
                                         double offsetY,
                                         double & outDirX,
                                         double & outDirY);

    /**
     * @brief Find a tag placement close to the preferred offset that
     * does not overlap any tag already placed this frame.
     *
     * Searches the 8 cardinal directions, starting at the preferred one
     * and alternating outwards (e.g. N, NE, NW, E, W, SE, SW, S for a
     * preferred direction of N), at the preferred distance. If every
     * direction collides, the search distance is increased in steps up
     * to MAX_TAG_DISTANCE and all directions are tried again. If no
     * collision-free placement can be found, the preferred placement is
     * returned as a best effort.
     *
     * @param aircraftScreenPos Screen position of the aircraft
     * @param tagSize Size of the tag rectangle to place
     * @param preferredOffset Preferred offset from the aircraft
     * @param outDirX/outDirY Receives the unit direction vector chosen
     * @return The chosen offset from the aircraft
     */
    static POINT FindClearOffset(POINT aircraftScreenPos,
                                 SIZE tagSize,
                                 POINT preferredOffset,
                                 double & outDirX,
                                 double & outDirY);

    /**
     * @brief Build the tag rectangle centred on aircraftScreenPos +
     * offset.
     */
    static RECT
    BuildTagRect(POINT aircraftScreenPos, POINT offset, SIZE tagSize);

    /**
     * @brief Measure the pixel size required to draw the given tag
     * lines, honouring the profile's padding/spacing/minimum width.
     */
    static SIZE
    MeasureTagSize(HDC hDC,
                   const std::vector<std::vector<std::string>> & lineItems,
                   const TagData & tagData,
                   const TagFormatting & formatting);

    /**
     * @brief Resolve one profile line's item keys into its rendered
     * text, e.g. {"actype", "asid", "wake"} -> "B738 A1 M".
     */
    static std::string BuildLineText(const std::vector<std::string> & itemKeys,
                                     const TagData & tagData);

    /**
     * @brief Resolve a single item key (as used in vSMR_Tags.json) to
     * its current value.
     */
    static std::string ResolveItemValue(const std::string & itemKey,
                                        const TagData & tagData);

    static bool Overlaps(const RECT & a, const RECT & b);

    /**
     * @brief Draw the white leader line from the aircraft to the edge
     * of its tag.
     */
    static void DrawLeaderLine(HDC hDC,
                              POINT aircraftScreenPos,
                              const RECT & tagRect,
                              double dirX,
                              double dirY);

    /**
     * @brief Draw the tag's background rectangle and text.
     */
    static void
    DrawTagBox(HDC hDC,
              const RECT & tagRect,
              const std::vector<std::vector<std::string>> & lineItems,
              const TagData & tagData,
              const TagProfile & profile,
              const TagFormatting & formatting,
              bool isDeparture,
              double groundSpeed);
};
