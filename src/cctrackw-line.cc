/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * cctrackw-line: the status line command of Claude Code. Records the usage readings of the JSON on
 * stdin and prints a one-line summary. Whatever happens it prints a line and exits 0, so that the
 * status line is never left empty. Run by hand in a console it reads nothing and prints the line;
 * "--version" prints the version.
 */

#include "cctrackw-engine.hh"

#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

int main(const int aArgumentCount, char** aArguments)
{
  using namespace cctrackw;
  if (aArgumentCount == 2 && std::string_view{aArguments[1]} == "--version")
  {
    std::puts("cctrackw-line " CCTRACKW_VERSION);
    return 0;
  }
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
  const bool lIsConsole = _isatty(_fileno(stdin)) != 0;
#else
  const bool lIsConsole = isatty(STDIN_FILENO) != 0;
#endif
  const std::int64_t lNow = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  std::string lLine = "cctrackw: no usage data";
  try
  {
    const std::filesystem::path lDirectory = dataDirectory();
    try
    {
      std::string lInput(MAX_INPUT + 1, '\0'); // one byte more than is parsed, to tell when there is too much
      lInput.resize(lIsConsole ? 0 : std::fread(lInput.data(), 1, lInput.size(), stdin)); // nobody types the JSON
      appendReadings(lDirectory, parseStatusLine(lInput, lNow));
    }
    catch (...)
    {
    }
    lLine = formatStatusLine(buildView(loadReadings(lDirectory, lNow - HISTORY_LENGTH), lNow));
  }
  catch (...)
  {
  }
  lLine += '\n';
  std::fwrite(lLine.data(), 1, lLine.size(), stdout);
  return 0;
}
