#include "play_utils.h"

#include "compiled/warning_off.h"
#include <cctype>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
std::string Trim(const std::string &text)
{
    size_t start = 0;
    size_t end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start])))
    {
        ++start;
    }
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])))
    {
        --end;
    }
    return text.substr(start, end - start);
}
} // namespace

std::optional<std::string> ExpandPlaceholders(const std::string &text, const PlayValues &values)
{
    std::string result;
    size_t position = 0;
    for (size_t start = text.find("${"); start != std::string::npos; start = text.find("${", position))
    {
        const size_t end = text.find('}', start + 2);
        if (end == std::string::npos)
        {
            break;
        }
        const auto value = values.find(text.substr(start + 2, end - start - 2));
        if (value == values.end())
        {
            return std::nullopt;
        }
        result += text.substr(position, start - position);
        result += value->second;
        position = end + 1;
    }
    result += text.substr(position);
    return result;
}

std::vector<std::string> SplitArguments(const std::string &text)
{
    std::vector<std::string> arguments;
    std::string current;
    Bool in_argument = false;
    Bool quoted = false;
    for (size_t index = 0; index < text.size(); ++index)
    {
        const Char character = text[index];
        if (character == '\\' && index + 1 < text.size() && text[index + 1] == '"')
        {
            current += '"';
            in_argument = true;
            ++index;
        }
        else if (character == '"')
        {
            quoted = !quoted;
            in_argument = true;
        }
        else if (!quoted && std::isspace(static_cast<unsigned char>(character)))
        {
            if (in_argument)
            {
                arguments.push_back(current);
                current.clear();
                in_argument = false;
            }
        }
        else
        {
            current += character;
            in_argument = true;
        }
    }
    if (in_argument)
    {
        arguments.push_back(current);
    }
    return arguments;
}

GameLaunch BuildGameLaunch(
    const GameLaunchSettings &settings, const PlayValues &values, std::vector<std::string> &warnings
)
{
    GameLaunch launch;
    launch.executable = settings.executable;
    launch.workingDirectory = settings.workingDirectory;
    for (const auto &argument : SplitArguments(settings.arguments))
    {
        if (auto expanded = ExpandPlaceholders(argument, values))
        {
            launch.arguments.push_back(std::move(*expanded));
        }
    }
    std::istringstream lines(settings.environment);
    std::string line;
    while (std::getline(lines, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == '#')
        {
            continue;
        }
        const size_t equals = line.find('=');
        const std::string name = equals == std::string::npos ? std::string() : Trim(line.substr(0, equals));
        if (name.empty() || name.find_first_of(" \t") != std::string::npos)
        {
            warnings.push_back("environment line '" + line + "' is not NAME=value, left out");
            continue;
        }
        if (auto value = ExpandPlaceholders(Trim(line.substr(equals + 1)), values))
        {
            launch.environment.emplace_back(name, std::move(*value));
        }
    }
    return launch;
}

const std::vector<GamePreset> &GetGamePresets()
{
    static const std::vector<GamePreset> presets = {
        {
            "Small Cap",
            "Skips the title screen and starts on the scene's map, at the clicked point",
            "SMALLCAP_AUTOSTART=1\nSMALLCAP_MAP=${map}\nSMALLCAP_POS=${tileX},${tileY}\n",
        },
        {
            "Critter Cap",
            "Skips the title screen and starts on the scene's map, at the clicked point",
            "CRITTERCAP_AUTOSTART=1\nCRITTERCAP_MAP=${map}\nCRITTERCAP_POS=${tileX},${tileY}\n",
        },
    };
    return presets;
}
} // namespace editor
