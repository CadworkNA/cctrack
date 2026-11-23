# cctrackw-line end to end: the fixture in, one line out and two lines in the log; the same input
# again adds nothing; empty input still prints the line. The program runs unchanged with its own
# clock, so the fixture's two reset times are moved to just after the current time.
# cmake -DLINE=<cctrackw-line> -DFIXTURE=<statusline.json> -DWORK=<directory> -P line-test.cmake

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
set(ENV{CCTRACKW_DATA_DIR} "${WORK}/data")

foreach(run input input empty)
  execute_process(COMMAND "${LINE}" INPUT_FILE "${WORK}/${run}.json" OUTPUT_VARIABLE output RESULT_VARIABLE result)
  file(GLOB logs "${WORK}/data/readings-*.csv")
  file(STRINGS "${logs}" lines)
  list(LENGTH lines line_count)
  message(STATUS "${run}: [${result}] ${output}")
  if(NOT result EQUAL 0 OR NOT output MATCHES "^5h 35%[^\n]*\n$" OR NOT line_count EQUAL 2)
    message(FATAL_ERROR "${run}: exit ${result}, ${line_count} log lines, output: ${output}")
  endif()
endforeach()
