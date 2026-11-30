/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The status line command in Claude Code's settings.json.
 */

#include "cctrack-settings.hh"

#include "cctrack-engine.hh"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace cctrack
{
  namespace
  {
    using json = nlohmann::ordered_json; // keeps the order of the user's settings

    constexpr char REPLACED_FILE[] = "statusline-replaced.json";

    std::string toUtf8(const std::filesystem::path& aPath)
    {
      const std::u8string lText = aPath.generic_u8string();
      return {lText.begin(), lText.end()};
    }

    /** The settings, {} for an empty text; throws if they are not a JSON object. */
    json parseSettings(std::string_view aText)
    {
      if (aText.starts_with("\xEF\xBB\xBF"))
      {
        aText.remove_prefix(3);
      }
      if (aText.find_first_not_of(" \t\r\n") == std::string_view::npos)
      {
        return json::object();
      }
      json lSettings = json::parse(aText, nullptr, false);
      if (!lSettings.is_object())
      {
        throw std::runtime_error("the settings are not a JSON object; they were left unchanged");
      }
      return lSettings;
    }

    std::string format(const json& aSettings)
    {
      return aSettings.dump(2) + '\n';
    }

    std::string textAt(const json& aObject, const char* aKey)
    {
      const auto lFound = aObject.find(aKey);
      return lFound != aObject.end() && lFound->is_string() ? lFound->get<std::string>() : std::string{};
    }

    bool isCctrackStatusLine(const json& aStatusLine)
    {
      return aStatusLine.is_object() && runsCctrackLine(textAt(aStatusLine, "command"));
    }

    /** The text of a file, empty if there is none. */
    std::string readText(const std::filesystem::path& aFile)
    {
      std::error_code lError;
      if (!std::filesystem::exists(aFile, lError))
      {
        return {};
      }
      std::ifstream lStream{aFile, std::ios::binary};
      std::string lText{std::istreambuf_iterator<char>{lStream}, {}};
      if (lStream.bad() || !lStream.is_open())
      {
        throw std::runtime_error("cannot read " + toUtf8(aFile));
      }
      return lText;
    }

    /** Replaces the file at once (through a link, the file it links to), creating its directory if needed. */
    void writeText(const std::filesystem::path& aFile, const std::string_view aText)
    {
      try
      {
        const std::filesystem::path lFile = std::filesystem::is_symlink(aFile) ? std::filesystem::canonical(aFile) : aFile;
        std::filesystem::create_directories(lFile.parent_path());
        std::filesystem::path lNew = lFile;
        lNew += ".cctrack-new";
        {
          std::ofstream lStream{lNew, std::ios::binary | std::ios::trunc};
          lStream.write(aText.data(), static_cast<std::streamsize>(aText.size()));
          lStream.close();
          if (!lStream)
          {
            throw std::runtime_error("");
          }
        }
        std::filesystem::rename(lNew, lFile);
      }
      catch (const std::exception&)
      {
        throw std::runtime_error("cannot write " + toUtf8(aFile));
      }
    }

    /** aFunction(), its message prefixed with the settings file. */
    template <typename TFunction>
    auto withFile(const std::filesystem::path& aSettingsFile, TFunction&& aFunction)
    {
      try
      {
        return std::forward<TFunction>(aFunction)();
      }
      catch (const std::exception& lException)
      {
        throw std::runtime_error(toUtf8(aSettingsFile) + ": " + lException.what());
      }
    }
  }

  std::filesystem::path claudeSettingsFile()
  {
    const std::filesystem::path lConfig = environment("CLAUDE_CONFIG_DIR");
    if (!lConfig.empty())
    {
      return lConfig / "settings.json";
    }
#ifdef _WIN32
    const std::filesystem::path lHome = environment("USERPROFILE");
#else
    const std::filesystem::path lHome = environment("HOME");
#endif
    return lHome.empty() ? lHome : lHome / ".claude" / "settings.json";
  }

  std::string statusLineCommand(const std::filesystem::path& aProgram)
  {
    const std::string lPath = toUtf8(aProgram);
    return lPath.find(' ') == std::string::npos ? lPath : '"' + lPath + '"';
  }

  bool runsCctrackLine(const std::string_view aCommand)
  {
    std::string_view lProgram = aCommand.substr(std::min(aCommand.find_first_not_of(" \t"), aCommand.size()));
    if (lProgram.starts_with('"'))
    {
      lProgram.remove_prefix(1);
      lProgram = lProgram.substr(0, lProgram.find('"'));
    }
    else
    {
      lProgram = lProgram.substr(0, lProgram.find_first_of(" \t"));
    }
    lProgram.remove_prefix(lProgram.find_last_of("/\\") + 1); // npos + 1 is 0
    std::string lName{lProgram};
    std::ranges::transform(lName, lName.begin(), [](const char aCharacter) { return aCharacter >= 'A' && aCharacter <= 'Z' ? static_cast<char>(aCharacter - 'A' + 'a') : aCharacter; });
    return lName == "cctrack-line" || lName == "cctrack-line.exe";
  }

  bool hasCctrackStatusLine(const std::string_view aSettings)
  {
    try
    {
      const json lSettings = parseSettings(aSettings);
      const auto lFound = lSettings.find("statusLine");
      return lFound != lSettings.end() && isCctrackStatusLine(*lFound);
    }
    catch (const std::exception&)
    {
      return false;
    }
  }

  bool fileHasCctrackStatusLine(const std::filesystem::path& aSettingsFile)
  {
    try
    {
      return !aSettingsFile.empty() && hasCctrackStatusLine(std::string_view{readText(aSettingsFile)});
    }
    catch (const std::exception&)
    {
      return false;
    }
  }

  std::filesystem::path cctrackLineNextTo(const std::filesystem::path& aProgram)
  {
#ifdef _WIN32
    return aProgram.parent_path() / "cctrack-line.exe";
#else
    return aProgram.parent_path() / "cctrack-line";
#endif
  }

  SSettingsChange setStatusLine(const std::string_view aSettings, const std::string_view aCommand)
  {
    json lSettings = parseSettings(aSettings);
    json lStatusLine = {{"type", "command"}, {"command", std::string{aCommand}}};
    SSettingsChange lChange;
    if (const auto lFound = lSettings.find("statusLine"); lFound == lSettings.end())
    {
      lSettings["statusLine"] = std::move(lStatusLine);
    }
    else if (isCctrackStatusLine(*lFound))
    {
      if (textAt(*lFound, "type") == "command" && textAt(*lFound, "command") == aCommand)
      {
        return lChange;
      }
      lFound->update(lStatusLine); // keeps the other settings of the status line, such as "padding"
    }
    else
    {
      lChange.mReplaced = lFound->dump();
      *lFound = std::move(lStatusLine);
    }
    lChange.mSettings = format(lSettings);
    lChange.mChanged = true;
    return lChange;
  }

  SSettingsChange unsetStatusLine(const std::string_view aSettings, const std::string_view aReplaced)
  {
    json lSettings = parseSettings(aSettings);
    SSettingsChange lChange;
    const auto lFound = lSettings.find("statusLine");
    if (lFound == lSettings.end() || !isCctrackStatusLine(*lFound))
    {
      return lChange;
    }
    json lReplaced = json::parse(aReplaced, nullptr, false);
    if (lReplaced.is_object() && !isCctrackStatusLine(lReplaced))
    {
      *lFound = std::move(lReplaced);
    }
    else
    {
      lSettings.erase(lFound);
    }
    lChange.mSettings = format(lSettings);
    lChange.mChanged = true;
    return lChange;
  }

  void installStatusLine(const std::filesystem::path& aSettingsFile, const std::filesystem::path& aDataDirectory,
                         const std::filesystem::path& aProgram)
  {
    if (aSettingsFile.empty())
    {
      throw std::runtime_error("Claude Code's settings were not found: neither CLAUDE_CONFIG_DIR nor the home directory is set");
    }
    const SSettingsChange lChange = withFile(aSettingsFile, [&] { return setStatusLine(readText(aSettingsFile), statusLineCommand(aProgram)); });
    if (!lChange.mReplaced.empty())
    {
      if (aDataDirectory.empty())
      {
        throw std::runtime_error("there is no data directory to keep the status line that cctrack-line would replace");
      }
      writeText(aDataDirectory / REPLACED_FILE, lChange.mReplaced); // first: the settings never lose it
    }
    if (lChange.mChanged)
    {
      writeText(aSettingsFile, lChange.mSettings);
    }
  }

  void uninstallStatusLine(const std::filesystem::path& aSettingsFile, const std::filesystem::path& aDataDirectory)
  {
    const std::filesystem::path lKept = aDataDirectory.empty() ? aDataDirectory : aDataDirectory / REPLACED_FILE;
    if (!aSettingsFile.empty())
    {
      const SSettingsChange lChange = withFile(aSettingsFile, [&] { return unsetStatusLine(readText(aSettingsFile), lKept.empty() ? "" : readText(lKept)); });
      if (lChange.mChanged)
      {
        writeText(aSettingsFile, lChange.mSettings);
      }
    }
    if (!lKept.empty())
    {
      std::error_code lError;
      std::filesystem::remove(lKept, lError);
    }
  }
}
