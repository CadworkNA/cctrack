/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * Making cctrack-line the status line command in Claude Code's settings.json, and undoing it. A status line
 * that cctrack-line replaces is kept in the data directory and put back when cctrack-line is removed.
 */

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace cctrack
{
  /** What setStatusLine and unsetStatusLine make of the text of a settings.json. */
  struct SSettingsChange
  {
    std::string mSettings;      // the new text, when mChanged
    std::string mReplaced;      // the statusLine replaced, as JSON, unless none or it ran cctrack-line
    bool mChanged{false};
  };

  /** $CLAUDE_CONFIG_DIR\settings.json, else %USERPROFILE%\.claude\settings.json ($HOME on other systems); empty
   * if neither is set. */
  std::filesystem::path claudeSettingsFile();

  /** The command that runs aProgram: its path with forward slashes, in double quotes if it has a space. */
  std::string statusLineCommand(const std::filesystem::path& aProgram);

  /** Whether a status line command runs a program named cctrack-line, wherever it is. */
  bool runsCctrackLine(std::string_view aCommand);

  /** Whether the status line of aSettings runs cctrack-line; false for anything that is not a JSON object. */
  bool hasCctrackStatusLine(std::string_view aSettings);

  /** hasCctrackStatusLine on the file aSettingsFile; false if it is missing or cannot be read. */
  bool fileHasCctrackStatusLine(const std::filesystem::path& aSettingsFile);

  /** The cctrack-line next to the program aProgram (cctrack or cctrack-line). */
  std::filesystem::path cctrackLineNextTo(const std::filesystem::path& aProgram);

  /** aSettings (empty for no file) with the status line command aCommand. Throws std::runtime_error if aSettings
   * is not a JSON object. */
  SSettingsChange setStatusLine(std::string_view aSettings, std::string_view aCommand);

  /** aSettings without a status line that runs cctrack-line, and with aReplaced (JSON, empty for none) in its
   * place. Throws std::runtime_error if aSettings is not a JSON object. */
  SSettingsChange unsetStatusLine(std::string_view aSettings, std::string_view aReplaced);

  /** setStatusLine on the file aSettingsFile with the command of aProgram; the status line replaced goes to
   * "statusline-replaced.json" in aDataDirectory. Throws std::runtime_error, with a message for the user. */
  void installStatusLine(const std::filesystem::path& aSettingsFile, const std::filesystem::path& aDataDirectory,
                         const std::filesystem::path& aProgram);

  /** unsetStatusLine on the file aSettingsFile with the status line kept by installStatusLine, which is then
   * deleted. Throws std::runtime_error, with a message for the user. */
  void uninstallStatusLine(const std::filesystem::path& aSettingsFile, const std::filesystem::path& aDataDirectory);
}
