# Contributing

Bug reports and pull requests are welcome.

- **Bugs and requests:** open a [GitHub issue](https://github.com/CadworkNA/cctrack/issues) with the cctrack version
  (in the window's footer, or `cctrack-line --version`) and the operating system.
- **Security problems:** do not open an issue; follow [SECURITY.md](SECURITY.md).
- **Changes:** open a pull request against `main`. For anything larger than a fix, open an issue first so the
  approach can be agreed.

## Requirements for a pull request

1. **It builds without warnings and the tests pass**, on Windows (`.\build.ps1 -Test`) or macOS
   (`./build.sh --test`); see [Building](README.md#building). CI runs both.
2. **It comes with tests** (see below).
3. **Nothing leaves the machine.** cctrack has no network code and reads only what Claude Code passes to its status
   line command.
4. **No new dependency** without prior agreement. Dependencies are pinned by a hash or a commit in `CMakeLists.txt`
   and listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
5. **No real data:** fixtures and screenshots use made-up sessions, paths and usage (`cctrack --demo`).
6. **The title is one sentence** that says what changes. Pull requests are squash-merged, so it becomes the commit
   and the release-notes entry.

Every pull request is reviewed by the maintainer ([CODEOWNERS](.github/CODEOWNERS)).

## Test policy

- **New behaviour** in the engine, the status line or the settings code: checks in `tests/cctrack-test.cc`. They
  are plain `CHECK` lines, without a framework.
- **A bug fix:** a check that fails without the fix.
- **Code that reads a file or input** (the status line's JSON, `settings.json`, the database): checks with missing
  and malformed input too.
- **A change to what `cctrack-line` prints or installs:** `tests/line-test.cmake` runs the program end to end.
