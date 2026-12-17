# gcppNinja.cmake: the gcpp CMake package's converter (recon/spec/behavior.md
# 4.6). It turns plan.json, the build-system-neutral output of the plan step,
# into a Ninja file for the native side and one response file per target:
#
#   cmake -DGCPP_PLAN=<dir>/plan.json [-DGCPP_STAMP=<file>] -P gcppNinja.cmake
#
# It writes <dir>/native.ninja and <dir>/load/<name>.rsp, each only when its
# content changed, and deletes the response files of targets no longer
# listed. It does nothing that plan.json does not say, except that every
# action of native.ninja also depends on GCPP_STAMP when it is given (the
# package's compiler stamp: a new compiler reruns them all).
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
# which JSON text cannot hold unescaped, and get them back when written; so is
# '\\', which would escape a ';' after it (an argument ending in one).
string(ASCII 1 gcpp_semi)
string(ASCII 2 gcpp_lb)
string(ASCII 3 gcpp_rb)
string(ASCII 4 gcpp_bs)
macro(gcpp_escape var)
  string(REPLACE "\\" "${gcpp_bs}" ${var} "${${var}}")
  string(REPLACE ";" "${gcpp_semi}" ${var} "${${var}}")
  string(REPLACE "[" "${gcpp_lb}" ${var} "${${var}}")
  string(REPLACE "]" "${gcpp_rb}" ${var} "${${var}}")
endmacro()
macro(gcpp_unescape var)
  string(REPLACE "${gcpp_semi}" ";" ${var} "${${var}}")
  string(REPLACE "${gcpp_lb}" "[" ${var} "${${var}}")
  string(REPLACE "${gcpp_rb}" "]" ${var} "${${var}}")
  string(REPLACE "${gcpp_bs}" "\\" ${var} "${${var}}")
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

# The array <key> of the entry text \p e (escaped), as a list (items
# escaped); empty when \p e has no such key. The format writes an array of
# strings on one line: without a backslash in it, its items are the text
# between `"` and `", "`. With one, string(JSON) decodes them.
function(gcpp_array out e key)
  set(items "")
  if(e MATCHES "\n      \"${key}\": ${gcpp_lb}([^\n]*)${gcpp_rb}")
    set(raw "${CMAKE_MATCH_1}")
    if(raw MATCHES "${gcpp_bs}|\"\"")
      gcpp_unescape(e)
      gcpp_json_list(items "${e}" ${key})
    elseif(NOT raw STREQUAL "")
      string(LENGTH "${raw}" n)
      math(EXPR n "${n} - 2")
      string(SUBSTRING "${raw}" 1 ${n} raw)
      string(REPLACE "\", \"" ";" items "${raw}")
    endif()
  elseif(e MATCHES "\n      \"${key}\": ")
    message(FATAL_ERROR "gcppNinja.cmake: ${GCPP_PLAN} is not in the format "
      "of plan.json (4.6): '${key}' is not an array on one line")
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
  list(LENGTH items found)
  string(JSON n LENGTH "${plan}" ${section})
  if(NOT found EQUAL n)
    message(FATAL_ERROR "gcppNinja.cmake: ${GCPP_PLAN} is not in the format "
      "of plan.json (4.6): ${n} entries in '${section}', ${found} on lines of "
      "their own")
  endif()
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

# The paths of the list variable \p var (escaped) escaped for a Ninja build
# line, separated by spaces.
string(ASCII 4 gcpp_sep)
function(gcpp_paths out var)
  list(JOIN ${var} "${gcpp_sep}" line)
  string(REPLACE "$" "$$" line "${line}")
  string(REPLACE " " "$ " line "${line}")
  string(REPLACE ":" "$:" line "${line}")
  string(REPLACE "${gcpp_sep}" " " line "${line}")
  gcpp_unescape(line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

string(JSON dir GET "${plan}" dir)
gcpp_json_list(runtime_path "${plan}" runtime-path)

# The prefix that runs a command with the native runtime first in the
# loader's search path (runtime-path), or nothing.
set(env_prefix "")
if(runtime_path)
  set(cmake "${CMAKE_COMMAND}")
  gcpp_escape(cmake)
  set(env_prefix "${cmake}" -E env)
  list(REVERSE runtime_path)
  foreach(p IN LISTS runtime_path)
    list(APPEND env_prefix "--modify" "${loader_var}=path_list_prepend:${p}")
  endforeach()
endif()

# The argument in \p var (escaped) quoted for \p how: CMD, a command line Ninja starts
# (/bin/sh -c on POSIX hosts); RSP, a response file the driver reads (its GNU
# rules on POSIX hosts: backslashes escape, also inside quotes). On Windows
# both are split by CommandLineToArgvW's rules, where backslashes are literal
# except before a quote: those before a quote, and those before the closing
# quote, are doubled.
function(gcpp_quote var how)
  set(a "${${var}}")
  gcpp_unescape(a)
  if(CMAKE_HOST_WIN32)
    if(a STREQUAL "" OR a MATCHES "[ \t\"]")
      string(REGEX REPLACE "(\\\\*)\"" "\\1\\1\\\\\"" a "${a}")
      string(REGEX REPLACE "(\\\\+)$" "\\1\\1" a "${a}")
      set(a "\"${a}\"")
    endif()
  elseif(a MATCHES "^[A-Za-z0-9_@%+=:,./-]+$")
  elseif(how STREQUAL "RSP")
    string(REPLACE "\\" "\\\\" a "${a}")
    string(REPLACE "\"" "\\\"" a "${a}")
    set(a "\"${a}\"")
  else()
    string(REPLACE "'" "'\\''" a "${a}")
    set(a "'${a}'")
  endif()
  gcpp_escape(a)
  set(${var} "${a}" PARENT_SCOPE)
endfunction()

# The arguments in the lists named after \p how (escaped), as text of
# native.ninja for \p how (gcpp_quote): quoted, joined, escaped for Ninja.
function(gcpp_words out how)
  set(words "")
  foreach(a IN LISTS ${ARGN})
    gcpp_quote(a ${how})
    list(APPEND words "${a}")
  endforeach()
  list(JOIN words " " line)
  string(REPLACE "$" "$$" line "${line}")
  gcpp_unescape(line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

set(stamp "")
if(GCPP_STAMP)
  set(stamp "${GCPP_STAMP}")
  gcpp_escape(stamp)
  gcpp_paths(stamp stamp)
endif()
set(ninja "ninja_required_version = 1.10\n")
set(builddir "${dir}/native-build")
gcpp_escape(builddir)
gcpp_paths(builddir builddir)
string(APPEND ninja "builddir = ${builddir}\n\n"
  "rule gcpp_cc\n  command = $cmd\n  depfile = $depfile\n  deps = gcc\n\n"
  # restat: a link may leave an output as it was (lld keeps an unchanged
  # import library, <name>.native.lib), which is then up to date, not older
  # than its inputs forever.
  "rule gcpp_link\n  command = $cmd\n  rspfile = $rsp\n  rspfile_content = $args\n"
  "  restat = 1\n\n")

# One edge per action, from the text of its entry \p e (escaped):
# build <outputs>: <rule> <inputs> || <order>.
function(gcpp_edge rule e)
  gcpp_array(command "${e}" command)
  gcpp_array(inputs "${e}" inputs)
  gcpp_array(outputs "${e}" outputs)
  gcpp_paths(o outputs)
  gcpp_paths(i inputs)
  if(rule STREQUAL "gcpp_link")
    # The arguments in a response file, which the driver reads with the
    # host's quoting: a link's command line can pass the system's limit.
    list(GET command 0 tool)
    list(SUBLIST command 1 -1 args)
    list(GET outputs 0 rsp)
    set(rsp "${rsp}.rsp")
    set(at "@${rsp}")
    gcpp_words(cmd CMD env_prefix tool at)
    gcpp_words(args RSP args)
    gcpp_paths(rsp rsp)
  else()
    gcpp_words(cmd CMD env_prefix command)
  endif()
  # A compile's native libraries are order-only (4.6 `order`): its depfile
  # names the ones it loaded, which alone rerun it.
  gcpp_array(order "${e}" order)
  if(stamp)
    set(i "${i} | ${stamp}")
  endif()
  if(order)
    gcpp_paths(oo order)
    set(i "${i} || ${oo}")
  endif()
  set(edge "build ${o}: ${rule} ${i}\n  cmd = ${cmd}\n")
  if(rule STREQUAL "gcpp_link")
    string(APPEND edge "  rsp = ${rsp}\n  args = ${args}\n")
  else()
    gcpp_unescape(e)
    string(JSON depfile GET "${e}" depfile)
    gcpp_escape(depfile)
    gcpp_paths(d depfile)
    string(APPEND edge "  depfile = ${d}\n")
  endif()
  set(edge "${edge}" PARENT_SCOPE)
  set(outputs "${outputs}" PARENT_SCOPE)
endfunction()

# The needed compiles for the native machine (the format writes these keys
# as below).
gcpp_entries(entries compiles)
foreach(e IN LISTS entries)
  if(e MATCHES "\n      \"machine\": \"native\",\n      \"needed\": true")
    gcpp_edge(gcpp_cc "${e}")
    string(APPEND ninja "${edge}\n")
  endif()
endforeach()

gcpp_entries(entries imported)
foreach(e IN LISTS entries)
  gcpp_edge(gcpp_cc "${e}")
  string(APPEND ninja "${edge}\n")
endforeach()

set(all_outputs "")
gcpp_entries(entries links)
foreach(e IN LISTS entries)
  gcpp_edge(gcpp_link "${e}")
  string(APPEND ninja "${edge}\n")
  list(APPEND all_outputs ${outputs})
endforeach()
gcpp_paths(all all_outputs)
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
  gcpp_array(load "${e}" load)
  gcpp_unescape(e)
  string(JSON name GET "${e}" name)
  set(text "")
  foreach(a IN LISTS load)
    gcpp_quote(a RSP)
    gcpp_unescape(a)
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
