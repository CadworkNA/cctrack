# Answers for the OpenSSF Best Practices badge

Answers for the passing level of cctrack's project on <https://www.bestpractices.dev>. The maintainer pastes them
in. Keep this file true: when a practice changes, change the answer here in the same pull request.

"Met" unless it says otherwise. Paths are files in this repository. Where the site requires a URL for "Met", the
answer gives one; the site's rules are `met_url_required` in its
[criteria.yml](https://github.com/coreinfrastructure/best-practices-badge/blob/main/criteria/criteria.yml).

## Basics

| Criterion | Answer |
|-----------|--------|
| description_good | `README.md`, first paragraph: what cctrack shows, and that nothing leaves the machine. |
| interact | `README.md` (install, "Contributing and security"), `CONTRIBUTING.md`. |
| contribution | Issues, then pull requests against `main`: https://github.com/CadworkNA/cctrack/blob/main/CONTRIBUTING.md |
| contribution_requirements | "Requirements for a pull request" and "Test policy": https://github.com/CadworkNA/cctrack/blob/main/CONTRIBUTING.md |
| floss_license | MIT. |
| floss_license_osi | MIT is approved by the OSI. |
| license_location | https://github.com/CadworkNA/cctrack/blob/main/LICENSE; what the programs contain from others: https://github.com/CadworkNA/cctrack/blob/main/THIRD-PARTY-NOTICES.md |
| documentation_basics | `README.md`: install, the status line, the window, the data it keeps, building. |
| documentation_interface | `README.md`: "The status line" (what the line means), "The window" (keys, `--tray`, `--demo`), "Install" (`cctrack-line --install`, `--uninstall`), "Data" (the database and `CCTRACK_DATA_DIR`). |
| sites_https | Everything is on github.com, over HTTPS. |
| discussion | GitHub issues: searchable, addressable by URL, open to all. |
| english | Documentation, issues and code are in English. |
| maintained | Yes. |

## Change control

| Criterion | Answer |
|-----------|--------|
| repo_public | The GitHub repository. |
| repo_track | Git: who changed what, and when. |
| repo_interim | Every change is its own pull request on `main` between releases. |
| repo_distributed | Git. |
| version_unique | Each release has its own version, compiled into both programs (the window's footer, `cctrack-line --version`). |
| version_semver | `X.Y.Z`; `.github/workflows/release.yml` releases no other form of tag. |
| version_tags | Tag `vX.Y.Z` per release; a ruleset lets only administrators create, move or delete these tags. |
| release_notes | Each release lists the merged pull requests by title (https://github.com/CadworkNA/cctrack/blob/main/.github/release.yml). The releases: https://github.com/CadworkNA/cctrack/releases |
| release_notes_vulns | N/A so far: no release has fixed a publicly known vulnerability. |

## Reporting

| Criterion | Answer |
|-----------|--------|
| report_process | https://github.com/CadworkNA/cctrack/blob/main/CONTRIBUTING.md and the issue form: https://github.com/CadworkNA/cctrack/issues/new/choose |
| report_tracker | GitHub issues. |
| report_responses | Reports are answered by the maintainer; `.github/CODEOWNERS` routes every pull request to them. None has been received so far. |
| enhancement_responses | Requests are issues too, answered the same way. None has been received so far. |
| report_archive | GitHub issues keep reports and answers, public and searchable: https://github.com/CadworkNA/cctrack/issues?q=is%3Aissue |
| vulnerability_report_process | https://github.com/CadworkNA/cctrack/blob/main/SECURITY.md |
| vulnerability_report_private | GitHub private vulnerability reporting: https://github.com/CadworkNA/cctrack/security/advisories/new, linked from SECURITY.md and the issue chooser. |
| vulnerability_report_response | `SECURITY.md`: acknowledgement within 5 business days. No report has been received so far. |

## Quality

| Criterion | Answer |
|-----------|--------|
| build | `.\build.ps1` on Windows, `./build.sh` on macOS: configure, build, and with `-Test` / `--test` the tests. |
| build_common_tools | CMake and Ninja. |
| build_floss_tools | **Unmet.** The compilers are Microsoft's C++ tools on Windows and Apple's clang on macOS, free of charge but not open source. CMake, Ninja and Inno Setup are. |
| test | `tests/cctrack-test.cc` (plain checks, no framework) and three tests that run the programs, all through CTest (BSD licence). |
| test_invocation | `.\build.ps1 -Test` or `./build.sh --test`, as `README.md`, "Building", says; both run `ctest`. |
| test_most | `cctrack-test` covers the engine (readings, the database, the import of the old CSV files, both predictions, plans without a 5-hour limit) and the settings code; `tests/line-test.cmake` runs `cctrack-line` end to end, with `--install` and `--uninstall`; two more tests have `cctrack` draw the demo window and the tray icon. |
| test_continuous_integration | `.github/workflows/build.yml` on every pull request and every push to `main`, on Windows and macOS. |
| test_policy | `CONTRIBUTING.md`, "Test policy". |
| tests_are_added | The changes that added the tray icon, the database, the status line setup and the macOS port each added their tests (`git log -- tests`). |
| tests_documented_added | `CONTRIBUTING.md`, requirement 2 and "Test policy". |
| warnings | `/W4` with MSVC; `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` with clang (`CMakeLists.txt`). |
| warnings_fixed | The build has no warnings, and `CONTRIBUTING.md` requires that of a pull request. |
| warnings_strict | Yes: the levels above. |

## Security

| Criterion | Answer |
|-----------|--------|
| know_secure_design | The design keeps the attack surface small: no network code, no elevation (the setup installs per user, without administrator rights), no program started with input as its command, and input limited to what Claude Code passes to the status line command. In the release workflow the code is built and tested in jobs without credentials; the signing jobs build nothing. |
| know_common_errors | The status line's JSON and `settings.json` are parsed without trusting them (invalid text is discarded, not thrown); SQL goes through prepared statements with bound values; workflow values reach scripts only through `env:`, never `${{ }}` inside a script. |
| crypto_published | N/A: cctrack has no network code and uses no cryptography. |
| crypto_call | N/A, as above. |
| crypto_floss | N/A, as above. |
| crypto_keylength | N/A, as above. |
| crypto_working | N/A, as above. |
| crypto_weaknesses | N/A, as above. |
| crypto_pfs | N/A, as above. |
| crypto_password_storage | N/A: cctrack stores no passwords and never reads the login. |
| crypto_random | N/A: cctrack creates no keys and no nonces. |
| delivery_mitm | Releases are downloaded from GitHub over HTTPS and are signed: Authenticode with a timestamp on Windows, Developer ID and Apple's notarisation on macOS. Releases after 0.7.0 are also attested (Sigstore). The Homebrew cask names the zip's SHA-256. |
| delivery_unsigned | `SHA256SUMS` comes over HTTPS with the downloads, which carry their own signatures; nothing rests on the hash alone. |
| vulnerabilities_fixed_60_days | No known vulnerability is open. |
| vulnerabilities_critical_fixed | As above. |
| no_leaked_credentials | No credential is in the repository. Windows signing uses OpenID Connect, without a stored key; the macOS certificate and notarisation key are secrets of the `release` environment, which only `v*` tags can use. Secret scanning with push protection is on. |

## Analysis

| Criterion | Answer |
|-----------|--------|
| static_analysis | CodeQL on every pull request, on `main` and weekly (`.github/workflows/codeql.yml`); the compilers' warnings in every build; OpenSSF Scorecard weekly. |
| static_analysis_common_vulnerabilities | CodeQL's `security-extended` queries for the C++ code, the workflows and the Python script. |
| static_analysis_fixed | No finding of medium or higher severity is open. |
| static_analysis_often | On every pull request. |
| dynamic_analysis | **Unmet.** No fuzzer or sanitizer runs yet. |
| dynamic_analysis_unsafe | **Unmet.** C++, with no fuzzer or sanitizer run yet. |
| dynamic_analysis_enable_assertions | **Unmet.** Tests run the Release build, the one that ships. |
| dynamic_analysis_fixed | N/A: no dynamic analysis runs yet. |

## Before answering

- These settings, which only the maintainer can change, are assumed by the answers above: the repository is public;
  private vulnerability reporting, secret scanning with push protection and Dependabot alerts are on; `main` is
  protected by a ruleset (pull request, required checks, signed commits, no force-push).
- `release_notes`: the notes of 0.7.0 are empty, because its changes were not pull requests. Write a summary into
  that release, or answer once a release lists its pull requests.
- `static_analysis_fixed`: look under Security, Code scanning first.
