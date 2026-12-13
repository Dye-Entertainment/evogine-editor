#pragma once
#include "editor_state.h"

#include "compiled/warning_off.h"
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
// What Play knows about where to start. Each value fills a placeholder in the game's arguments and
// environment:
//   ${scene}         the scene file
//   ${map}           the Tiled map's name (file name without .json): the map clicked with
//                    Play From Here, else the selected entity's, else the scene's first map
//   ${mapFile}       that map's path
//   ${tileX} ${tileY} the clicked point in map tiles, y down (Play From Here only)
//   ${mapX} ${mapY}   the clicked point in map pixels, y down (Play From Here only)
//   ${x} ${y}         the clicked point in scene units (Play From Here only)
// An argument or environment line that uses a placeholder without a value is left out, so a
// game is only told to start at a point when there is one.
using PlayValues = std::map<std::string, std::string>;

struct GameLaunch
{
    std::filesystem::path executable;
    std::vector<std::string> arguments;
    std::filesystem::path workingDirectory;
    std::vector<std::pair<std::string, std::string>> environment;
};

// nullopt when the text uses a placeholder that has no value; unknown names are errors too
std::optional<std::string> ExpandPlaceholders(const std::string &text, const PlayValues &values);
// Splits on whitespace; "double quotes" keep spaces, \" is a quote
std::vector<std::string> SplitArguments(const std::string &text);
// Builds the launch from the settings; warnings name malformed environment lines
GameLaunch BuildGameLaunch(
    const GameLaunchSettings &settings, const PlayValues &values, std::vector<std::string> &warnings
);

struct GamePreset
{
    const Char *name;
    const Char *description;
    const Char *environment;
};
// Ready-made settings for games that read <PREFIX>_MAP / _POS / _AUTOSTART
const std::vector<GamePreset> &GetGamePresets();
} // namespace editor
