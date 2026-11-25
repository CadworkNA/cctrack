# cctrack-line end to end: the fixture in, one line out with both windows; the same input again,
# then empty input, still print it: the readings were kept in the database and read back from it.
# The program runs unchanged with its own clock, so the fixture's two reset times are moved to just
# after the current time.
# Then --install and --uninstall on a settings.json of its own.
# cmake -DLINE=<cctrack-line> -DFIXTURE=<statusline.json> -DWORK=<directory> -P line-test.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
string(TIMESTAMP now "%s" UTC)
math(EXPR session_reset "${now} + 3600")
math(EXPR weekly_reset "${now} + 3 * 86400")
file(READ "${FIXTURE}" input)
string(REPLACE "1795303200" "${session_reset}" input "${input}")
string(REPLACE "1795381200" "${weekly_reset}" input "${input}")
file(WRITE "${WORK}/input.json" "${input}")
file(WRITE "${WORK}/empty.json" "")
set(ENV{CCTRACK_DATA_DIR} "${WORK}/data")

foreach(run input input empty)
  execute_process(COMMAND "${LINE}" INPUT_FILE "${WORK}/${run}.json" OUTPUT_VARIABLE output RESULT_VARIABLE result)
  message(STATUS "${run}: [${result}] ${output}")
  if(NOT result EQUAL 0 OR NOT output MATCHES "^5h 35% [^\n]* 7d 92% [^\n]*\n$" OR NOT EXISTS "${WORK}/data/cctrack.db")
    message(FATAL_ERROR "${run}: exit ${result}, output: ${output}")
  endif()
endforeach()

# --install makes this cctrack-line the status line in $CLAUDE_CONFIG_DIR/settings.json, --uninstall removes it.
set(ENV{CLAUDE_CONFIG_DIR} "${WORK}/claude")
execute_process(COMMAND "${LINE}" --install RESULT_VARIABLE result ERROR_VARIABLE error)
file(READ "${WORK}/claude/settings.json" settings)
string(JSON command GET "${settings}" statusLine command)
string(REPLACE "\"" "" command "${command}")
message(STATUS "--install: [${result}] ${command}")
if(NOT result EQUAL 0 OR NOT command STREQUAL "${LINE}")
  message(FATAL_ERROR "--install: exit ${result}, ${error}, settings: ${settings}")
endif()
execute_process(COMMAND "${LINE}" --uninstall RESULT_VARIABLE result ERROR_VARIABLE error)
file(READ "${WORK}/claude/settings.json" settings)
if(NOT result EQUAL 0 OR NOT settings STREQUAL "{}\n")
  message(FATAL_ERROR "--uninstall: exit ${result}, ${error}, settings: ${settings}")
endif()