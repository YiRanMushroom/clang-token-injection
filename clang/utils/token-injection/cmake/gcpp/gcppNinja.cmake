# gcppNinja.cmake: the gcpp CMake package's converter (recon/spec/behavior.md
# 4.6). It turns plan.json, the build-system-neutral output of the plan step,
# into a Ninja file for the native side and one response file per target:
#
#   cmake -DGCPP_PLAN=<dir>/plan.json -P gcppNinja.cmake
#
# It writes <dir>/native.ninja and <dir>/load/<name>.rsp, each only when its
# content changed, and deletes the response files of targets no longer
# listed. It does nothing that plan.json does not say.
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

# A JSON array of strings as a CMake list.
function(gcpp_json_list out json)
  string(JSON n LENGTH "${json}" ${ARGN})
  set(items "")
  if(n GREATER 0)
    math(EXPR last "${n} - 1")
    foreach(i RANGE ${last})
      string(JSON item GET "${json}" ${ARGN} ${i})
      list(APPEND items "${item}")
    endforeach()
  endif()
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

# One argument quoted for the shell Ninja runs commands with, then escaped
# for Ninja.
function(gcpp_shell_quote out arg)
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
    list(APPEND words "${q}")
  endforeach()
  list(JOIN words " " line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

function(gcpp_paths out)
  set(words "")
  foreach(p IN LISTS ARGN)
    gcpp_ninja_path(q "${p}")
    list(APPEND words "${q}")
  endforeach()
  list(JOIN words " " line)
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

set(ninja "ninja_required_version = 1.10\n")
gcpp_ninja_path(builddir "${dir}/native-build")
string(APPEND ninja "builddir = ${builddir}\n\n"
  "rule gcpp_cc\n  command = $cmd\n  depfile = $depfile\n  deps = gcc\n\n"
  "rule gcpp_link\n  command = $cmd\n\n")

# One edge per action: build <outputs>: <rule> <inputs>.
function(gcpp_edge rule section index)
  gcpp_json_list(command "${plan}" ${section} ${index} command)
  gcpp_json_list(inputs "${plan}" ${section} ${index} inputs)
  gcpp_json_list(outputs "${plan}" ${section} ${index} outputs)
  # A compile's native libraries are order-only (4.6 `order`): its depfile
  # names the ones it loaded, which alone rerun it.
  set(order "")
  string(JSON t ERROR_VARIABLE none TYPE "${plan}" ${section} ${index} order)
  if(t STREQUAL "ARRAY")
    gcpp_json_list(order "${plan}" ${section} ${index} order)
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
    string(JSON depfile GET "${plan}" ${section} ${index} depfile)
    gcpp_ninja_path(d "${depfile}")
    string(APPEND edge "  depfile = ${d}\n")
  endif()
  set(edge "${edge}" PARENT_SCOPE)
endfunction()

string(JSON n LENGTH "${plan}" compiles)
if(n GREATER 0)
  math(EXPR last "${n} - 1")
  foreach(i RANGE ${last})
    string(JSON needed GET "${plan}" compiles ${i} needed)
    string(JSON machine GET "${plan}" compiles ${i} machine)
    if(needed AND machine STREQUAL "native")
      gcpp_edge(gcpp_cc compiles ${i})
      string(APPEND ninja "${edge}\n")
    endif()
  endforeach()
endif()

string(JSON n LENGTH "${plan}" imported)
if(n GREATER 0)
  math(EXPR last "${n} - 1")
  foreach(i RANGE ${last})
    gcpp_edge(gcpp_cc imported ${i})
    string(APPEND ninja "${edge}\n")
  endforeach()
endif()

set(all_outputs "")
string(JSON n LENGTH "${plan}" links)
if(n GREATER 0)
  math(EXPR last "${n} - 1")
  foreach(i RANGE ${last})
    gcpp_edge(gcpp_link links ${i})
    string(APPEND ninja "${edge}\n")
    gcpp_json_list(outputs "${plan}" links ${i} outputs)
    list(APPEND all_outputs ${outputs})
  endforeach()
endif()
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
string(JSON n LENGTH "${plan}" targets)
if(n GREATER 0)
  math(EXPR last "${n} - 1")
  foreach(i RANGE ${last})
    string(JSON name GET "${plan}" targets ${i} name)
    gcpp_json_list(load "${plan}" targets ${i} load)
    set(text "")
    foreach(a IN LISTS load)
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
endif()
file(GLOB existing "${dir}/load/*.rsp")
foreach(f IN LISTS existing)
  if(NOT f IN_LIST listed)
    file(REMOVE "${f}")
  endif()
endforeach()
