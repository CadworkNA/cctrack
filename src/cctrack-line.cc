/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * cctrack-line: the status line command of Claude Code. Records the usage readings of the JSON on
 * stdin and prints a one-line summary. Whatever happens it prints a line and exits 0, so that the
 * status line is never left empty. Run by hand in a console it reads nothing and prints the line;
 * "--version" prints the version.
 * "--install" makes it the status line command in Claude Code's settings.json, "--uninstall" removes it
 * and puts back the status line it replaced; both exit 1 with a message on failure.
 */

#include "cctrack-engine.hh"
#include "cctrack-settings.hh"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace
{
  /** The full path of this program. */
  std::filesystem::path programPath([[maybe_unused]] const char* aArgument)
  {
#ifdef _WIN32
    std::wstring lPath(32767, L'\0');
    lPath.resize(GetModuleFileNameW(nullptr, lPath.data(), static_cast<DWORD>(lPath.size())));
    return lPath;
#elif defined(__APPLE__)
    std::string lPath(4096, '\0');
    auto lSize = static_cast<std::uint32_t>(lPath.size());
    if (_NSGetExecutablePath(lPath.data(), &lSize) == 0)
    {
      lPath.resize(lPath.find('\0'));
      return std::filesystem::weakly_canonical(lPath);
    }
    return std::filesystem::weakly_canonical(std::filesystem::absolute(aArgument));
#else
    return std::filesystem::weakly_canonical(std::filesystem::absolute(aArgument));
#endif
  }

  /** "--install" or "--uninstall". */
  int changeSettings(const std::string_view aOption, const char* aArgument)
  {
    using namespace cctrack;
    try
    {
      const std::filesystem::path lSettings = claudeSettingsFile();
      if (aOption == "--install")
      {
        installStatusLine(lSettings, dataDirectory(), programPath(aArgument));
      }
      else
      {
        uninstallStatusLine(lSettings, dataDirectory());
      }
      return 0;
    }
    catch (const std::exception& lException)
    {
      std::fprintf(stderr, "cctrack-line: %s\n", lException.what());
      return 1;
    }
  }
}

int main(const int aArgumentCount, char** aArguments)
{
  using namespace cctrack;
  if (aArgumentCount == 2 && std::string_view{aArguments[1]} == "--version")
  {
    std::puts("cctrack-line " CCTRACK_VERSION);
    return 0;
  }
  if (aArgumentCount == 2 && (std::string_view{aArguments[1]} == "--install" || std::string_view{aArguments[1]} == "--uninstall"))
  {
    return changeSettings(aArguments[1], aArguments[0]);
  }
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
  const bool lIsConsole = _isatty(_fileno(stdin)) != 0;
#else
  const bool lIsConsole = isatty(STDIN_FILENO) != 0;
#endif
  const std::int64_t lNow = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  std::string lLine = "cctrack: no usage data";
  try
  {
    CReadingLog lLog{dataDirectory()};
    try
    {
      std::string lInput(MAX_STATUS_INPUT + 1, '\0'); // one byte more than is parsed, to tell when there is too much
      lInput.resize(lIsConsole ? 0 : std::fread(lInput.data(), 1, lInput.size(), stdin)); // nobody types the JSON
      lLog.append(parseStatusLine(lInput, lNow));
    }
    catch (...)
    {
    }
    lLine = formatStatusLine(buildView(lLog.load(lNow - HISTORY_LENGTH), lNow));
  }
  catch (...)
  {
  }
  lLine += '\n';
  std::fwrite(lLine.data(), 1, lLine.size(), stdout);
  return 0;
}
