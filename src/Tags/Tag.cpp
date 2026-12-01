#include "Tags/Tag.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
// Leader lines connecting a tag to its aircraft are always drawn in
// white, as required.
constexpr COLORREF LEADER_LINE_COLOR = RGB(255, 255, 255);

// Number of distance steps tried (at increasing radius) while searching
// for a collision-free tag placement, from MIN_TAG_DISTANCE up to
// MAX_TAG_DISTANCE.
constexpr int OVERLAP_SEARCH_DISTANCE_STEPS = 6;

// Below this ground speed a departure is assumed to still be on/near the
// runway for colouring purposes (the plugin has no direct runway
// occupancy signal available at this call site).
constexpr double ON_RUNWAY_SPEED_THRESHOLD_KTS = 40.0;

constexpr double PI = 3.14159265358979323846;

// Maps the item keys used in vSMR_Tags.json to the TagItemType they
// represent.
const std::map<std::string, TagItemType> & ItemKeyMap()
{
    static const std::map<std::string, TagItemType> mapping = {
        {"callsign", TagItemType::Callsign},
        {"actype", TagItemType::AcType},
        {"wake", TagItemType::Wake},
        {"asid", TagItemType::ASID},
        {"uk_stand", TagItemType::UkStand},
        {"flightlevel", TagItemType::FlightLevel},
        {"gs", TagItemType::GroundSpeed},
        {"systemid", TagItemType::SystemId},
        {"ssr", TagItemType::SSR},
        {"sid", TagItemType::SID},
    };
    return mapping;
}
} // namespace

std::string TagData::Get(TagItemType type) const
{
    auto it = items.find(type);
    return it != items.end() ? it->second : std::string();
}

std::vector<Tag::Placement> Tag::placedTags;
std::map<std::string, POINT> Tag::lastRequestedOffset;
std::map<std::string, POINT> Tag::lastResolvedOffset;

void Tag::BeginFrame()
{
    placedTags.clear();
}

std::string Tag::ResolveItemValue(const std::string & itemKey,
                                  const TagData & tagData)
{
    const auto & mapping = ItemKeyMap();
    auto it              = mapping.find(itemKey);
    if (it == mapping.end()) { return std::string(); }
    return tagData.Get(it->second);
}

std::string Tag::BuildLineText(const std::vector<std::string> & itemKeys,
                               const TagData & tagData)
{
    std::string text;
    for (const auto & key : itemKeys)
    {
        std::string value = ResolveItemValue(key, tagData);
        if (value.empty()) { continue; }
        if (!text.empty()) { text += " "; }
        text += value;
    }
    return text;
}

POINT Tag::SnapToCardinalDirection(double offsetX,
                                   double offsetY,
                                   double & outDirX,
                                   double & outDirY)
{
    // Default to due north of the aircraft if no offset has been
    // requested yet.
    if (offsetX == 0.0 && offsetY == 0.0) { offsetY = -1.0; }

    double distance = std::sqrt(offsetX * offsetX + offsetY * offsetY);
    distance = std::clamp(distance, static_cast<double>(MIN_TAG_DISTANCE),
                          static_cast<double>(MAX_TAG_DISTANCE));

    // Snap the requested angle onto the nearest of the 8
    // cardinal/inter-cardinal directions (45 degree steps).
    double angle        = std::atan2(offsetY, offsetX);
    constexpr double step = PI / 4.0;
    double snappedAngle  = std::round(angle / step) * step;

    outDirX = std::cos(snappedAngle);
    outDirY = std::sin(snappedAngle);

    POINT result;
    result.x = static_cast<int>(std::round(outDirX * distance));
    result.y = static_cast<int>(std::round(outDirY * distance));
    return result;
}

RECT Tag::BuildTagRect(POINT aircraftScreenPos, POINT offset, SIZE tagSize)
{
    POINT center;
    center.x = aircraftScreenPos.x + offset.x;
    center.y = aircraftScreenPos.y + offset.y;

    RECT rect;
    rect.left   = center.x - tagSize.cx / 2;
    rect.top    = center.y - tagSize.cy / 2;
    rect.right  = rect.left + tagSize.cx;
    rect.bottom = rect.top + tagSize.cy;
    return rect;
}

SIZE Tag::MeasureTagSize(
    HDC hDC,
    const std::vector<std::vector<std::string>> & lineItems,
    const TagData & tagData,
    const TagFormatting & formatting)
{
    HFONT oldFont = (HFONT)SelectObject(hDC, GetStockObject(ANSI_FIXED_FONT));

    TEXTMETRICA metrics;
    GetTextMetricsA(hDC, &metrics);
    int lineHeight = metrics.tmHeight;

    int maxTextWidth = 0;
    for (const auto & line : lineItems)
    {
        std::string text = BuildLineText(line, tagData);
        SIZE textSize{};
        GetTextExtentPoint32A(hDC, text.c_str(),
                              static_cast<int>(text.length()), &textSize);
        maxTextWidth = std::max(maxTextWidth, static_cast<int>(textSize.cx));
    }

    SelectObject(hDC, oldFont);

    int lineCount = static_cast<int>(lineItems.size());

    SIZE tagSize;
    tagSize.cx = std::max(formatting.minWidth, maxTextWidth + formatting.padding * 2);
    tagSize.cy = lineCount * lineHeight +
        std::max(0, lineCount - 1) * formatting.lineSpacing +
        formatting.padding * 2;
    return tagSize;
}

bool Tag::Overlaps(const RECT & a, const RECT & b)
{
    RECT intersection;
    return IntersectRect(&intersection, &a, &b) != 0;
}

POINT Tag::FindClearOffset(POINT aircraftScreenPos,
                           SIZE tagSize,
                           POINT preferredOffset,
                           double & outDirX,
                           double & outDirY)
{
    double preferredDirX = 0.0;
    double preferredDirY = -1.0;
    // Re-derive the preferred direction/distance so the search always
    // starts from a valid cardinal direction, even if preferredOffset
    // came from a previous frame's resolved (already-snapped) position.
    SnapToCardinalDirection(preferredOffset.x, preferredOffset.y,
                           preferredDirX, preferredDirY);
    double preferredAngle = std::atan2(preferredDirY, preferredDirX);
    double preferredDistance =
        std::sqrt(static_cast<double>(preferredOffset.x) * preferredOffset.x +
                  static_cast<double>(preferredOffset.y) * preferredOffset.y);
    preferredDistance =
        std::clamp(preferredDistance, static_cast<double>(MIN_TAG_DISTANCE),
                  static_cast<double>(MAX_TAG_DISTANCE));

    constexpr double step = PI / 4.0;

    // Directions to try, in order of preference: the requested
    // direction first, then alternating left/right of it so the tag
    // moves the smallest possible angular distance away from where it
    // was wanted.
    static constexpr int directionOrder[8] = {0, 1, -1, 2, -2, 3, -3, 4};

    POINT bestOffset = preferredOffset;
    double bestDirX  = preferredDirX;
    double bestDirY  = preferredDirY;
    bool foundClear   = false;

    for (int distanceIndex = 0;
        distanceIndex < OVERLAP_SEARCH_DISTANCE_STEPS && !foundClear;
        ++distanceIndex)
    {
        double distance = preferredDistance +
            distanceIndex *
                ((MAX_TAG_DISTANCE - preferredDistance) /
                (OVERLAP_SEARCH_DISTANCE_STEPS - 1));
        distance = std::clamp(distance, static_cast<double>(MIN_TAG_DISTANCE),
                              static_cast<double>(MAX_TAG_DISTANCE));

        for (int directionStep : directionOrder)
        {
            double angle = preferredAngle + directionStep * step;
            double dirX  = std::cos(angle);
            double dirY  = std::sin(angle);

            POINT candidateOffset;
            candidateOffset.x = static_cast<int>(std::round(dirX * distance));
            candidateOffset.y = static_cast<int>(std::round(dirY * distance));

            RECT candidateRect =
                BuildTagRect(aircraftScreenPos, candidateOffset, tagSize);

            bool collides = false;
            for (const auto & placed : placedTags)
            {
                if (Overlaps(candidateRect, placed.rect))
                {
                    collides = true;
                    break;
                }
            }

            if (!collides)
            {
                bestOffset  = candidateOffset;
                bestDirX    = dirX;
                bestDirY    = dirY;
                foundClear  = true;
                break;
            }

            // Remember the preferred candidate (first direction, first
            // distance) as the best-effort fallback in case nothing is
            // ever fully clear.
            if (distanceIndex == 0 && directionStep == 0)
            {
                bestOffset = candidateOffset;
                bestDirX   = dirX;
                bestDirY   = dirY;
            }
        }
    }

    outDirX = bestDirX;
    outDirY = bestDirY;
    return bestOffset;
}

void Tag::DrawLeaderLine(HDC hDC,
                         POINT aircraftScreenPos,
                         const RECT & tagRect,
                         double dirX,
                         double dirY)
{
    POINT center;
    center.x = (tagRect.left + tagRect.right) / 2;
    center.y = (tagRect.top + tagRect.bottom) / 2;

    // Walk back from the tag centre towards the aircraft, along the
    // leader line direction, to find where the line crosses the tag's
    // (axis-aligned) border, so the line ends cleanly at the edge of the
    // rectangle rather than being drawn over the middle of it.
    double halfWidth  = (tagRect.right - tagRect.left) / 2.0;
    double halfHeight = (tagRect.bottom - tagRect.top) / 2.0;

    double tx = (dirX != 0.0) ? halfWidth / std::abs(dirX)
                              : std::numeric_limits<double>::infinity();
    double ty = (dirY != 0.0) ? halfHeight / std::abs(dirY)
                              : std::numeric_limits<double>::infinity();
    double t  = std::min(tx, ty);

    POINT edgePoint;
    edgePoint.x = center.x - static_cast<int>(std::round(dirX * t));
    edgePoint.y = center.y - static_cast<int>(std::round(dirY * t));

    HPEN pen    = CreatePen(PS_SOLID, 1, LEADER_LINE_COLOR);
    HPEN oldPen = (HPEN)SelectObject(hDC, pen);

    MoveToEx(hDC, aircraftScreenPos.x, aircraftScreenPos.y, nullptr);
    LineTo(hDC, edgePoint.x, edgePoint.y);

    SelectObject(hDC, oldPen);
    DeleteObject(pen);
}

void Tag::DrawTagBox(HDC hDC,
                     const RECT & tagRect,
                     const std::vector<std::vector<std::string>> & lineItems,
                     const TagData & tagData,
                     const TagProfile & profile,
                     const TagFormatting & formatting,
                     bool isDeparture,
                     double groundSpeed)
{
    bool onRunway = isDeparture && groundSpeed < ON_RUNWAY_SPEED_THRESHOLD_KTS;
    COLORREF backgroundColor =
        onRunway ? profile.backgroundColorOnRunway : profile.backgroundColor;

    HBRUSH brush     = CreateSolidBrush(backgroundColor);
    HPEN borderPen   = CreatePen(PS_SOLID, 1, backgroundColor);
    HBRUSH oldBrush  = (HBRUSH)SelectObject(hDC, brush);
    HPEN oldPen      = (HPEN)SelectObject(hDC, borderPen);

    Rectangle(hDC, tagRect.left, tagRect.top, tagRect.right, tagRect.bottom);

    SelectObject(hDC, oldBrush);
    SelectObject(hDC, oldPen);
    DeleteObject(brush);
    DeleteObject(borderPen);

    HFONT oldFont = (HFONT)SelectObject(hDC, GetStockObject(ANSI_FIXED_FONT));
    SetBkMode(hDC, TRANSPARENT);
    SetTextColor(hDC, profile.textColor);

    TEXTMETRICA metrics;
    GetTextMetricsA(hDC, &metrics);
    int lineHeight = metrics.tmHeight;

    int y = tagRect.top + formatting.padding;
    for (const auto & line : lineItems)
    {
        std::string text = BuildLineText(line, tagData);

        RECT lineRect;
        lineRect.left   = tagRect.left + formatting.padding;
        lineRect.right  = tagRect.right - formatting.padding;
        lineRect.top    = y;
        lineRect.bottom = y + lineHeight;

        DrawTextA(hDC, text.c_str(), -1, &lineRect,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        y += lineHeight + formatting.lineSpacing;
    }

    SelectObject(hDC, oldFont);
}

RECT Tag::DrawTagForAircraft(HDC hDC,
                             POINT aircraftScreenPos,
                             const TagData & tagData,
                             TagProfileManager & profileManager,
                             bool isCorrelated,
                             bool isDeparture,
                             bool isArrival,
                             double groundSpeed,
                             int offsetX,
                             int offsetY)
{
    RECT empty{};

    // Choose which profile describes this aircraft's current state.
    std::string profileName = "airborne";
    if (!isCorrelated) { profileName = "uncorrelated"; }
    else if (isDeparture) { profileName = "departure"; }
    else if (isArrival) { profileName = "arrival"; }

    const TagProfile * profile = profileManager.GetProfile(profileName);
    if (!profile) { return empty; }

    const TagFormatting & formatting = profileManager.GetFormatting();

    std::string callsign = tagData.Get(TagItemType::Callsign);

    // Apply any nudge accumulated in earlier frames from overlap
    // resolution, so tags keep drifting apart instead of resetting every
    // refresh.
    POINT nudge{0, 0};
    auto nudgeIt = overlapNudge.find(callsign);
    if (nudgeIt != overlapNudge.end()) { nudge = nudgeIt->second; }

    double requestedX = static_cast<double>(offsetX + nudge.x);
    double requestedY = static_cast<double>(offsetY + nudge.y);

    SIZE tagSize = MeasureTagSize(hDC, profile->lines, tagData, formatting);

    double dirX = 0.0;
    double dirY = -1.0;
    POINT offset =
        SnapToCardinalDirection(requestedX, requestedY, dirX, dirY);
    RECT tagRect = BuildTagRect(aircraftScreenPos, offset, tagSize);

    // Push this tag (and any tag it collides with) apart along their own
    // leader line directions until clear, or until the safety iteration
    // limit is reached.
    for (int iteration = 0; iteration < MAX_OVERLAP_ITERATIONS; ++iteration)
    {
        bool collided = false;
        for (auto & placed : placedTags)
        {
            if (!Overlaps(tagRect, placed.rect)) { continue; }
            collided = true;

            offset.x += static_cast<int>(std::round(dirX * OVERLAP_PUSH_STEP));
            offset.y += static_cast<int>(std::round(dirY * OVERLAP_PUSH_STEP));

            // The other tag has already been drawn this frame, so its
            // adjustment is stored and takes effect from the next
            // refresh - both tags end up moving apart.
            overlapNudge[placed.callsign].x += static_cast<int>(
                std::round(placed.dirX * OVERLAP_PUSH_STEP));
            overlapNudge[placed.callsign].y += static_cast<int>(
                std::round(placed.dirY * OVERLAP_PUSH_STEP));

            tagRect = BuildTagRect(aircraftScreenPos, offset, tagSize);
        }
        if (!collided) { break; }
    }

    // Overlap resolution must never push the tag beyond the maximum
    // allowed leader line distance.
    double finalDistance =
        std::sqrt(static_cast<double>(offset.x) * offset.x +
                  static_cast<double>(offset.y) * offset.y);
    if (finalDistance > MAX_TAG_DISTANCE)
    {
        double scale = MAX_TAG_DISTANCE / finalDistance;
        offset.x     = static_cast<int>(std::round(offset.x * scale));
        offset.y     = static_cast<int>(std::round(offset.y * scale));
        tagRect      = BuildTagRect(aircraftScreenPos, offset, tagSize);
    }

    // Persist the resolved offset (relative to the caller's requested
    // offset) so future frames continue nudging from here.
    overlapNudge[callsign] = {offset.x - offsetX, offset.y - offsetY};

    DrawLeaderLine(hDC, aircraftScreenPos, tagRect, dirX, dirY);
    DrawTagBox(hDC, tagRect, profile->lines, tagData, *profile, formatting,
              isDeparture, groundSpeed);

    placedTags.push_back({callsign, tagRect, dirX, dirY});

    return tagRect;
}
