# gcpp: merges the compile commands of a native project into those of the
# program (gcppNativeProject.cmake runs it after each build of the native
# project), so that one compile_commands.json describes both for clangd.
#
#   cmake -DOUTER=<program build>/compile_commands.json
#         -DINNER=<native build>/compile_commands.json
#         -DSTATE=<file listing the sources merged last time> -P this file
#
# Entries of the outer file for a source of the native project (now or at the
# last merge) are replaced by the native project's: no source appears twice.

cmake_minimum_required(VERSION 3.20)

if(NOT EXISTS "${OUTER}" OR NOT EXISTS "${INNER}")
  return()
endif()
file(READ "${OUTER}" outer)
file(READ "${INNER}" inner)

set(merged)
if(EXISTS "${STATE}")
  file(STRINGS "${STATE}" merged)
endif()

string(JSON n_inner LENGTH "${inner}")
set(inner_files)
if(n_inner GREATER 0)
  math(EXPR last "${n_inner} - 1")
  foreach(i RANGE ${last})
    string(JSON f GET "${inner}" ${i} file)
    list(APPEND inner_files "${f}")
  endforeach()
endif()

set(result "[]")
set(k 0)
string(JSON n_outer LENGTH "${outer}")
if(n_outer GREATER 0)
  math(EXPR last "${n_outer} - 1")
  foreach(i RANGE ${last})
    string(JSON f GET "${outer}" ${i} file)
    if(f IN_LIST inner_files OR f IN_LIST merged)
      continue()
    endif()
    string(JSON e GET "${outer}" ${i})
    string(JSON result SET "${result}" ${k} "${e}")
    math(EXPR k "${k} + 1")
  endforeach()
endif()
if(n_inner GREATER 0)
  math(EXPR last "${n_inner} - 1")
  foreach(i RANGE ${last})
    string(JSON e GET "${inner}" ${i})
    string(JSON result SET "${result}" ${k} "${e}")
    math(EXPR k "${k} + 1")
  endforeach()
endif()

if(NOT result STREQUAL outer)
  file(WRITE "${OUTER}.gcpp-tmp" "${result}\n")
  file(RENAME "${OUTER}.gcpp-tmp" "${OUTER}")
endif()
list(JOIN inner_files "\n" lines)
file(WRITE "${STATE}" "${lines}\n")
