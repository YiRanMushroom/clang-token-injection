# gcppNinja.cmake: the gcpp CMake package's converter (recon/spec/behavior.md
# 4.6). It turns plan.json, the build-system-neutral output of the plan step,
# into a Ninja file for the native side and one response file per target:
#
#   cmake -DGCPP_PLAN=<dir>/plan.json -P gcppNinja.cmake
#
# It writes <dir>/native.ninja and <dir>/load/<name>.rsp, each only when its
# content changed, and deletes the response files of targets no longer
# listed. It does nothing that plan.json does not say.
#
# string(JSON) parses the whole text it is given on every call, so each entry
# of plan.json is cut out of the text once (the format puts every entry of
# compiles, imported, links and targets on lines of its own, at four spaces)
# and read from there: the time grows with the plan, not with its square.
cmake_minimum_required(VERSION 3.25)

if(NOT GCPP_PLAN)
  message(FATAL_ERROR "gcppNinja.cmake: pass -DGCPP_PLAN=<dir>/plan.json")
endif()
file(READ "${GCPP_PLAN}" plan)

# The loader's search path variable of this machine, where native code runs.
if(CMAKE_HOST_WIN32)
  set(loader_var PATH)
elseif(CMAKE_HOST_APPLE)
  set(loader_var DYLD_LIBRARY_PATH)
else()
  set(loader_var LD_LIBRARY_PATH)
endif()

# CMake lists split at ';' outside square brackets. Strings from plan.json
# are kept in lists with ';', '[' and ']' replaced by control characters,
# which JSON text cannot hold unescaped, and get them back when written.
string(ASCII 1 gcpp_semi)
string(ASCII 2 gcpp_lb)
string(ASCII 3 gcpp_rb)
macro(gcpp_escape var)
  string(REPLACE ";" "${gcpp_semi}" ${var} "${${var}}")
  string(REPLACE "[" "${gcpp_lb}" ${var} "${${var}}")
  string(REPLACE "]" "${gcpp_rb}" ${var} "${${var}}")
endmacro()
macro(gcpp_unescape var)
  string(REPLACE "${gcpp_semi}" ";" ${var} "${${var}}")
  string(REPLACE "${gcpp_lb}" "[" ${var} "${${var}}")
  string(REPLACE "${gcpp_rb}" "]" ${var} "${${var}}")
endmacro()

# A JSON array of strings as a CMake list (items escaped).
function(gcpp_json_list out json)
  string(JSON n LENGTH "${json}" ${ARGN})
  set(items "")
  if(n GREATER 0)
    math(EXPR last "${n} - 1")
    foreach(i RANGE ${last})
      string(JSON item GET "${json}" ${ARGN} ${i})
      gcpp_escape(item)
      list(APPEND items "${item}")
    endforeach()
  endif()
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

# The entries of the top-level array <section>, each the text of one object
# (escaped), as a list.
set(gcpp_sections compiles imported links targets)
function(gcpp_entries out section)
  string(FIND "${plan}" "\n  \"${section}\": [" begin)
  if(begin EQUAL -1)
    message(FATAL_ERROR "gcppNinja.cmake: ${GCPP_PLAN} has no '${section}'")
  endif()
  list(FIND gcpp_sections ${section} k)
  math(EXPR k "${k} + 1")
  list(LENGTH gcpp_sections n)
  if(k LESS n)
    list(GET gcpp_sections ${k} next)
    string(FIND "${plan}" "\n  \"${next}\": [" end)
  else()
    string(LENGTH "${plan}" end)
  endif()
  math(EXPR len "${end} - ${begin}")
  string(SUBSTRING "${plan}" ${begin} ${len} text)
  gcpp_escape(text)
  string(REGEX MATCHALL "\n    {(\n      [^\n]*)*\n    }" items "${text}")
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

# One argument quoted for the shell Ninja runs commands with, then escaped
# for Ninja.
function(gcpp_shell_quote out arg)
  gcpp_unescape(arg)
  if(CMAKE_HOST_WIN32)
    if(arg MATCHES "[ \t\"&|<>^()%!]" OR arg STREQUAL "")
      string(REPLACE "\"" "\\\"" arg "${arg}")
      set(arg "\"${arg}\"")
    endif()
  elseif(NOT arg MATCHES "^[A-Za-z0-9_@%+=:,./-]+$")
    string(REPLACE "'" "'\\''" arg "${arg}")
    set(arg "'${arg}'")
  endif()
  string(REPLACE "$" "$$" arg "${arg}")
  set(${out} "${arg}" PARENT_SCOPE)
endfunction()

# A path escaped for a Ninja build line.
function(gcpp_ninja_path out path)
  gcpp_unescape(path)
  string(REPLACE "$" "$$" path "${path}")
  string(REPLACE " " "$ " path "${path}")
  string(REPLACE ":" "$:" path "${path}")
  set(${out} "${path}" PARENT_SCOPE)
endfunction()

string(JSON dir GET "${plan}" dir)
gcpp_json_list(runtime_path "${plan}" runtime-path)

# The prefix that runs a command with the native runtime first in the
# loader's search path (runtime-path), or nothing.
set(env_prefix "")
if(runtime_path)
  set(env_prefix "${CMAKE_COMMAND}" -E env)
  list(REVERSE runtime_path)
  foreach(p IN LISTS runtime_path)
    list(APPEND env_prefix "--modify" "${loader_var}=path_list_prepend:${p}")
  endforeach()
endif()

function(gcpp_command out)
  set(words "")
  foreach(a IN LISTS env_prefix ARGN)
    gcpp_shell_quote(q "${a}")
    gcpp_escape(q)
    list(APPEND words "${q}")
  endforeach()
  list(JOIN words " " line)
  gcpp_unescape(line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

function(gcpp_paths out)
  set(words "")
  foreach(p IN LISTS ARGN)
    gcpp_ninja_path(q "${p}")
    gcpp_escape(q)
    list(APPEND words "${q}")
  endforeach()
  list(JOIN words " " line)
  gcpp_unescape(line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

set(ninja "ninja_required_version = 1.10\n")
gcpp_ninja_path(builddir "${dir}/native-build")
string(APPEND ninja "builddir = ${builddir}\n\n"
  "rule gcpp_cc\n  command = $cmd\n  depfile = $depfile\n  deps = gcc\n\n"
  "rule gcpp_link\n  command = $cmd\n\n")

# One edge per action, from the text of its entry \p e:
# build <outputs>: <rule> <inputs> || <order>.
function(gcpp_edge rule e)
  gcpp_json_list(command "${e}" command)
  gcpp_json_list(inputs "${e}" inputs)
  gcpp_json_list(outputs "${e}" outputs)
  # A compile's native libraries are order-only (4.6 `order`): its depfile
  # names the ones it loaded, which alone rerun it.
  set(order "")
  string(JSON t ERROR_VARIABLE none TYPE "${e}" order)
  if(t STREQUAL "ARRAY")
    gcpp_json_list(order "${e}" order)
  endif()
  gcpp_paths(o ${outputs})
  gcpp_paths(i ${inputs})
  gcpp_command(cmd ${command})
  if(order)
    gcpp_paths(oo ${order})
    set(i "${i} || ${oo}")
  endif()
  set(edge "build ${o}: ${rule} ${i}\n  cmd = ${cmd}\n")
  if(rule STREQUAL "gcpp_cc")
    string(JSON depfile GET "${e}" depfile)
    gcpp_ninja_path(d "${depfile}")
    string(APPEND edge "  depfile = ${d}\n")
  endif()
  set(edge "${edge}" PARENT_SCOPE)
  set(outputs "${outputs}" PARENT_SCOPE)
endfunction()

gcpp_entries(entries compiles)
foreach(e IN LISTS entries)
  gcpp_unescape(e)
  string(JSON needed GET "${e}" needed)
  string(JSON machine GET "${e}" machine)
  if(needed AND machine STREQUAL "native")
    gcpp_edge(gcpp_cc "${e}")
    string(APPEND ninja "${edge}\n")
  endif()
endforeach()

gcpp_entries(entries imported)
foreach(e IN LISTS entries)
  gcpp_unescape(e)
  gcpp_edge(gcpp_cc "${e}")
  string(APPEND ninja "${edge}\n")
endforeach()

set(all_outputs "")
gcpp_entries(entries links)
foreach(e IN LISTS entries)
  gcpp_unescape(e)
  gcpp_edge(gcpp_link "${e}")
  string(APPEND ninja "${edge}\n")
  list(APPEND all_outputs ${outputs})
endforeach()
gcpp_paths(all ${all_outputs})
string(APPEND ninja "build all: phony ${all}\n\ndefault all\n")

# Writes a file only when its content changed.
function(gcpp_write path content)
  file(WRITE "${path}.tmp" "${content}")
  file(COPY_FILE "${path}.tmp" "${path}" ONLY_IF_DIFFERENT)
  file(REMOVE "${path}.tmp")
endfunction()

gcpp_write("${dir}/native.ninja" "${ninja}")

# One response file per target: its load arguments, one per line.
file(MAKE_DIRECTORY "${dir}/load")
set(listed "")
gcpp_entries(entries targets)
foreach(e IN LISTS entries)
  gcpp_unescape(e)
  string(JSON name GET "${e}" name)
  gcpp_json_list(load "${e}" load)
  set(text "")
  foreach(a IN LISTS load)
    gcpp_unescape(a)
    if(a MATCHES "[ \t\"'\\\\]")
      string(REPLACE "\\" "\\\\" a "${a}")
      string(REPLACE "\"" "\\\"" a "${a}")
      set(a "\"${a}\"")
    endif()
    string(APPEND text "${a}\n")
  endforeach()
  gcpp_write("${dir}/load/${name}.rsp" "${text}")
  list(APPEND listed "${dir}/load/${name}.rsp")
endforeach()
file(GLOB existing "${dir}/load/*.rsp")
foreach(f IN LISTS existing)
  if(NOT f IN_LIST listed)
    file(REMOVE "${f}")
  endif()
endforeach()
