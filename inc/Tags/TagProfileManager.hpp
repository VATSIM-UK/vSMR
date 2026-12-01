#pragma once

#include <map>
#include <string>
#include <vector>
#include <windows.h>

/**
 * @brief Formatting options shared by every tag profile (padding between
 * the text and the tag border, spacing between lines, minimum tag width).
 */
struct TagFormatting
{
    int padding     = 2;
    int lineSpacing = 0;
    int minWidth    = 80;
};

/**
 * @brief Layout and colours for a single tag state (e.g. "departure",
 * "arrival", "airborne", "uncorrelated").
 */
struct TagProfile
{
    // Each entry describes one row of the tag; each row lists the data
    // item keys (as used in vSMR_Tags.json, e.g. "callsign", "actype")
    // that should be rendered on that row, space separated.
    std::vector<std::vector<std::string>> lines;

    COLORREF backgroundColor         = RGB(0, 0, 0);
    COLORREF backgroundColorOnRunway = RGB(0, 0, 0);
    COLORREF textColor               = RGB(255, 255, 255);
};

/**
 * @brief Loads and provides access to the tag layout/colour profiles
 * defined in vSMR_Tags.json.
 */
class TagProfileManager
{
    public:
    TagProfileManager();
    ~TagProfileManager();

    /**
     * @brief Load tag profiles from the given JSON file.
     * @param jsonFilePath Path to vSMR_Tags.json
     * @return true if loading succeeded
     */
    bool Initialize(const std::string & jsonFilePath);

    /**
     * @brief Look up a tag profile by name.
     * @param profileName One of "departure", "arrival", "airborne",
     * "uncorrelated" (as defined in vSMR_Tags.json)
     * @return Pointer to the profile, or nullptr if not found
     */
    const TagProfile * GetProfile(const std::string & profileName) const;

    /**
     * @brief Get the shared tag formatting options.
     */
    const TagFormatting & GetFormatting() const;

    private:
    std::map<std::string, TagProfile> profiles;
    TagFormatting formatting;

    /**
     * @brief Parse a "r,g,b" or "r,g,b,a" colour string from the JSON
     * file into a COLORREF (the alpha channel, if present, is ignored as
     * GDI has no notion of tag transparency).
     */
    static COLORREF ParseColor(const std::string & csv);
};
