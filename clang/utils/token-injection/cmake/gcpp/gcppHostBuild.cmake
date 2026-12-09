# The sub-build of a gcpp main build for its native target (gcppConfig.cmake,
# _gcpp_host_build), run by a command of the main build:
#
#   cmake -DSOURCE=<dir> -DBINARY=<dir> -DGENERATOR=<g> -DMAKE=<ninja>
#         -DCONFIG=<config> -DARGS=<list> -DSTAMP=<file> -DDEPFILE=<file>
#         -P gcppHostBuild.cmake
#
# Configures <BINARY> (again when ARGS changed), builds it, then writes
# <DEPFILE>: every file the sub-build's build depends on, so the main build
# runs this again only when one of them changes.
set(argsfile "${BINARY}/gcpp-host-args.txt")
set(old "")
if(EXISTS "${argsfile}")
  file(READ "${argsfile}" old)
endif()
if(NOT EXISTS "${BINARY}/CMakeCache.txt" OR NOT old STREQUAL ARGS)
  execute_process(COMMAND "${CMAKE_COMMAND}" -S "${SOURCE}" -B "${BINARY}"
                          -G "${GENERATOR}" "-DCMAKE_MAKE_PROGRAM=${MAKE}" ${ARGS}
                  RESULT_VARIABLE r)
  if(r)
    message(FATAL_ERROR "configuring the native sub-build in ${BINARY} failed")
  endif()
  file(WRITE "${argsfile}" "${ARGS}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${BINARY}" --config "${CONFIG}"
                RESULT_VARIABLE r)
if(r)
  message(FATAL_ERROR "the native sub-build in ${BINARY} failed")
endif()

# The inputs of the sub-build's manifest and targets, and the headers and
# module files its compiles recorded.
execute_process(COMMAND "${MAKE}" -C "${BINARY}" -t inputs all build.ninja
                OUTPUT_VARIABLE inputs RESULT_VARIABLE r)
if(r)
  message(FATAL_ERROR "${MAKE} -t inputs failed in ${BINARY}")
endif()
execute_process(COMMAND "${MAKE}" -C "${BINARY}" -t deps
                OUTPUT_VARIABLE deps RESULT_VARIABLE r)
string(REGEX MATCHALL "\n    [^\n]+" deps "\n${deps}")
string(REPLACE "\n" ";" inputs "${inputs}")
set(files "")
foreach(f IN LISTS inputs deps)
  string(STRIP "${f}" f)
  if(f STREQUAL "")
    continue()
  endif()
  if(NOT IS_ABSOLUTE "${f}")
    set(f "${BINARY}/${f}")
  endif()
  if(EXISTS "${f}" AND NOT IS_DIRECTORY "${f}")
    file(TO_CMAKE_PATH "${f}" f)
    list(APPEND files "${f}")
  endif()
endforeach()
list(REMOVE_DUPLICATES files)
set(out "${STAMP}:")
foreach(f IN LISTS files)
  string(REPLACE " " "\\ " f "${f}")
  string(REPLACE "$" "$$" f "${f}")
  string(APPEND out " \\\n  ${f}")
endforeach()
file(WRITE "${DEPFILE}" "${out}\n")
file(TOUCH "${STAMP}")
