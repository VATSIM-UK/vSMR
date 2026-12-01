#include "Tags/TagProfileManager.hpp"
#include "Logger.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

TagProfileManager::TagProfileManager()
{
}

TagProfileManager::~TagProfileManager()
{
}

bool TagProfileManager::Initialize(const std::string & jsonFilePath)
{
    std::ifstream file(jsonFilePath);
    if (!file.is_open())
    {
        Logger::getInstance().error("Failed to open tag profile file: " +
                                    jsonFilePath);
        return false;
    }

    json root;
    try
    {
        file >> root;
    }
    catch (const std::exception & ex)
    {
        Logger::getInstance().error("Failed to parse tag profile file " +
                                    jsonFilePath + ": " + ex.what());
        return false;
    }

    profiles.clear();

    if (root.contains("tag_definitions"))
    {
        for (const auto & [name, definition] : root["tag_definitions"].items())
        {
            TagProfile profile;

            if (definition.contains("lines"))
            {
                for (const auto & line : definition["lines"])
                {
                    std::vector<std::string> items;
                    for (const auto & item : line)
                    {
                        items.push_back(item.get<std::string>());
                    }
                    profile.lines.push_back(items);
                }
            }

            std::string backgroundColor =
                definition.value("background_color", std::string("0,0,0,255"));
            std::string backgroundColorOnRunway = definition.value(
                "background_color_on_runway", backgroundColor);
            std::string textColor =
                definition.value("text_color", std::string("255,255,255,255"));

            profile.backgroundColor         = ParseColor(backgroundColor);
            profile.backgroundColorOnRunway = ParseColor(backgroundColorOnRunway);
            profile.textColor               = ParseColor(textColor);

            profiles[name] = profile;
        }
    }

    if (root.contains("tag_formatting"))
    {
        const auto & fmt = root["tag_formatting"];
        formatting.padding = fmt.value("padding", formatting.padding);
        formatting.lineSpacing =
            fmt.value("line_spacing", formatting.lineSpacing);
        formatting.minWidth = fmt.value("min_width", formatting.minWidth);
    }

    Logger::getInstance().info("Loaded " + std::to_string(profiles.size()) +
                               " tag profiles from: " + jsonFilePath);

    return !profiles.empty();
}

const TagProfile *
TagProfileManager::GetProfile(const std::string & profileName) const
{
    auto it = profiles.find(profileName);
    return it != profiles.end() ? &it->second : nullptr;
}

const TagFormatting & TagProfileManager::GetFormatting() const
{
    return formatting;
}

COLORREF TagProfileManager::ParseColor(const std::string & csv)
{
    std::vector<int> values;
    std::stringstream ss(csv);
    std::string token;

    while (std::getline(ss, token, ','))
    {
        try
        {
            values.push_back(std::stoi(token));
        }
        catch (const std::exception &)
        {
            values.push_back(0);
        }
    }

    int r = values.size() > 0 ? values[0] : 0;
    int g = values.size() > 1 ? values[1] : 0;
    int b = values.size() > 2 ? values[2] : 0;
    // Alpha (values[3], if present) is ignored - GDI colours have no
    // transparency.

    return RGB(r, g, b);
}
