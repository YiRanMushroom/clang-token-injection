# Generative C++ (gcpp): the CMake package. find_package(gcpp REQUIRED) provides
#
#   gcpp::gcpp                an INTERFACE target with the options of the
#                             language extensions; link it to every target
#                             that uses them
#   gcpp::gtl                 the gtl modules (import gtl.syntax; ...), compiled
#                             in the consumer's build; it links gcpp::gcpp
#   gcpp::std_all             the module std.all (import std.all;), compiled in
#                             the consumer's build; it links gcpp::gcpp
#   target_native_link_libraries(), target_native_link_options(),
#   target_native_compile_options(), target_native_compile_definitions(),
#   target_native_include_directories()
#                             usage requirements of the native code only
#
# It is found as <package>/lib/cmake/gcpp: with the package's bin directory on
# the PATH, CMAKE_PREFIX_PATH=<package> or gcpp_DIR=<package>/lib/cmake/gcpp.
#
# The build uses only the compiler's documented interface for build systems.
# At the end of the configuration the package writes <build>/gcpp/targets.json
# (<build>/gcpp/<config>/ in Ninja Multi-Config). One custom command runs the
# plan step (clang-scan-deps -format=gcpp-plan) on compile_commands.json and
# targets.json, then the converter gcppNinja.cmake, which writes native.ninja
# and one response file per target from plan.json. The custom target
# gcpp-native runs the nested Ninja on every build (-j${GCPP_NATIVE_JOBS} when
# set). Every target that uses gcpp is ordered after gcpp-native, and its
# C++ sources get @<dir>/load/<t>.rsp, what its compiles load. Native code needs a Ninja
# generator. The custom target gcpp-compiler keeps <build>/gcpp/compiler, the
# compiler's version (gcppCompiler.cmake); every compile, the plan step and
# the native step depend on it, so a new compiler rebuilds what the old one
# made.

include_guard(GLOBAL)

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
  message(FATAL_ERROR
    "gcpp: a gcpp project is built with a Ninja generator (Ninja or Ninja "
    "Multi-Config): CMake builds C++ modules with Clang only there. This "
    "build uses '${CMAKE_GENERATOR}'.")
endif()

# The target of native code (-fnative-target=), per target, initialized from
# the variable of the same name, so a toolchain file can set it.
define_property(TARGET PROPERTY GCPP_NATIVE_TARGET
  INITIALIZE_FROM_VARIABLE GCPP_NATIVE_TARGET
  BRIEF_DOCS "The target of native code (-fnative-target=)")

# The plan step reads the program's ordinary compiles: compile_commands.json
# has them for the targets made from here on (and _gcpp_setup sets it on
# the targets it lists, also those made before find_package(gcpp)).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(GCPP_COMPILE_OPTIONS -std=c++26 -freflection -ftoken-injection -fdecorators)
# The macro mode, for the whole build, since every module file must be
# built in the same mode: gcpp::gcpp gives it to every gcpp target,
# gcpp::std_all and gcpp::gtl, and the native versions. Set before
# find_package(gcpp) or with -DGCPP_EXPERIMENTAL_MACRO_SUPPORT=ON.
if(NOT DEFINED GCPP_EXPERIMENTAL_MACRO_SUPPORT)
  set(GCPP_EXPERIMENTAL_MACRO_SUPPORT OFF CACHE BOOL
    "Compile gcpp code with -fexperimental-macro-support (the permissive version)")
endif()
if(GCPP_EXPERIMENTAL_MACRO_SUPPORT)
  list(APPEND GCPP_COMPILE_OPTIONS -fexperimental-macro-support)
endif()
# The generated view: every translation unit of a gcpp target writes
# ${CMAKE_BINARY_DIR}/gcpp/generated/<source relative to the source
# directory>.gen.cpp (_gcpp_print_generated).
if(NOT DEFINED GCPP_PRINT_GENERATED)
  set(GCPP_PRINT_GENERATED OFF CACHE BOOL
    "Write the generated view of every gcpp translation unit to gcpp/generated/ in the build directory")
endif()
set_property(GLOBAL PROPERTY GCPP_PACKAGE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# The compiler that implements gcpp: the C++ compiler, or with Emscripten
# (em++, a driver that runs a clang: EM_LLVM_ROOT=<package>/bin)
# the package's clang++, which the plan step and the native builds run.
function(_gcpp_cxx out)
  if(EMSCRIPTEN)
    get_property(pkg GLOBAL PROPERTY GCPP_PACKAGE_DIR)
    set(exe "")
    if(CMAKE_HOST_WIN32)
      set(exe ".exe")
    endif()
    get_filename_component(cxx "${pkg}/../../../bin/clang++${exe}" ABSOLUTE)
    set(${out} "${cxx}" PARENT_SCOPE)
  else()
    set(${out} "${CMAKE_CXX_COMPILER}" PARENT_SCOPE)
  endif()
endfunction()

# The flags em++ gives clang on every compile (em++ --cflags: its target,
# sysroot and -mllvm options), asked once; nothing without Emscripten.
function(_gcpp_wrapper_flags out)
  set(${out} "" PARENT_SCOPE)
  if(NOT EMSCRIPTEN)
    return()
  endif()
  get_property(known GLOBAL PROPERTY _GCPP_WRAPPER_FLAGS SET)
  if(NOT known)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" --cflags
                    OUTPUT_VARIABLE fl OUTPUT_STRIP_TRAILING_WHITESPACE
                    RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "gcpp: '${CMAKE_CXX_COMPILER} --cflags' failed")
    endif()
    # A POSIX shell's words (Python's shlex.join): quoted with '...', no
    # backslash escapes, so a backslash on Windows is a path's separator.
    if(CMAKE_HOST_WIN32)
      string(REPLACE "\\" "/" fl "${fl}")
    endif()
    separate_arguments(fl UNIX_COMMAND "${fl}")
    set_property(GLOBAL PROPERTY _GCPP_WRAPPER_FLAGS "${fl}")
  endif()
  get_property(fl GLOBAL PROPERTY _GCPP_WRAPPER_FLAGS)
  set(${out} "${fl}" PARENT_SCOPE)
endfunction()

# With Emscripten, CMake's module scans run emscan-deps, which gives
# clang-scan-deps em++'s command line: -resource-dir= names the package's
# resource directory (<gtl/...>, <meta>), which em++'s own compiles get from
# the package's clang. And em++ writes its sysroot's headers on its first
# compile, which the plan step and the scans would come before: one now.
if(EMSCRIPTEN)
  _gcpp_cxx(_gcpp_c)
  execute_process(COMMAND "${_gcpp_c}" -print-resource-dir
                  OUTPUT_VARIABLE _gcpp_r OUTPUT_STRIP_TRAILING_WHITESPACE)
  list(APPEND GCPP_COMPILE_OPTIONS "-resource-dir=${_gcpp_r}")
  file(WRITE "${CMAKE_BINARY_DIR}/gcpp/sysroot.cpp" "")
  execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -fsyntax-only
                          "${CMAKE_BINARY_DIR}/gcpp/sysroot.cpp"
                  RESULT_VARIABLE _gcpp_rc)
  if(NOT _gcpp_rc EQUAL 0)
    message(FATAL_ERROR "gcpp: '${CMAKE_CXX_COMPILER}' failed on an empty file")
  endif()
  unset(_gcpp_c)
  unset(_gcpp_r)
  unset(_gcpp_rc)
endif()
# The compiler stamp (gcppCompiler.cmake) in every compile's dependency file:
# a new compiler reruns the compile. Through gcpp::gcpp it reaches every
# compile of gcpp code, those of the imported modules CMake compiles for the
# program (gcpp::gtl, gcpp::std_all) included. The driver does not pass
# -fdepfile-entry= on, so -Xclang= does, in one argument: CMake merges equal
# options, and the -Xclang of two separate ones would lose one (CMake 4.5's
# module compiles of imported modules).
list(APPEND GCPP_COMPILE_OPTIONS
  "-Xclang=-fdepfile-entry=${CMAKE_BINARY_DIR}/gcpp/compiler")
set(_gcpp_nt "$<TARGET_PROPERTY:GCPP_NATIVE_TARGET>")
list(APPEND GCPP_COMPILE_OPTIONS
  "$<$<BOOL:${_gcpp_nt}>:-fnative-target=${_gcpp_nt}>")
unset(_gcpp_nt)
if(NOT TARGET gcpp::gcpp)
  add_library(gcpp::gcpp INTERFACE IMPORTED GLOBAL)
  set_target_properties(gcpp::gcpp PROPERTIES
    INTERFACE_COMPILE_OPTIONS "${GCPP_COMPILE_OPTIONS}"
    INTERFACE_COMPILE_FEATURES cxx_std_26)
endif()

# gcpp::gtl: the gtl headers as named modules, import gtl.syntax; and
# the like. As for import std;, the package ships their sources,
# <package>/share/gtl/<module>.cppm, beside the compiler's bin directory, and
# CMake compiles them in the consumer's build: an imported target with a
# CXX_MODULES file set gets a module compile per set of consumer settings.
if(NOT TARGET gcpp::gtl)
  _gcpp_cxx(_gcpp_gtl)
  get_filename_component(_gcpp_gtl "${_gcpp_gtl}" DIRECTORY)
  get_filename_component(_gcpp_gtl "${_gcpp_gtl}/../share/gtl" ABSOLUTE)
  file(GLOB _gcpp_gtl_sources "${_gcpp_gtl}/*.cppm")
  set(_gcpp_gtl_modules "")
  foreach(f IN LISTS _gcpp_gtl_sources)
    get_filename_component(m "${f}" NAME_WLE)
    list(APPEND _gcpp_gtl_modules "${m}=${f}")
  endforeach()
  add_library(gcpp::gtl INTERFACE IMPORTED GLOBAL)
  target_sources(gcpp::gtl INTERFACE FILE_SET gtl TYPE CXX_MODULES
    BASE_DIRS "${_gcpp_gtl}" FILES ${_gcpp_gtl_sources})
  set_target_properties(gcpp::gtl PROPERTIES
    IMPORTED_CONFIGURATIONS NOCONFIG
    IMPORTED_CXX_MODULES_NOCONFIG "${_gcpp_gtl_modules}")
  target_link_libraries(gcpp::gtl INTERFACE gcpp::gcpp)
  unset(_gcpp_gtl)
  unset(_gcpp_gtl_sources)
  unset(_gcpp_gtl_modules)
endif()

# gcpp::std_all: the module std.all, the whole standard library and
# what the implementation adds to it. Its source, <package>/share/gcpp/
# std.all.cppm, lists no names: a consteval block in it exports what the
# standard library of the consumer's build declares.
if(NOT TARGET gcpp::std_all)
  _gcpp_cxx(_gcpp_std_all)
  get_filename_component(_gcpp_std_all "${_gcpp_std_all}" DIRECTORY)
  get_filename_component(_gcpp_std_all "${_gcpp_std_all}/../share/gcpp" ABSOLUTE)
  add_library(gcpp::std_all INTERFACE IMPORTED GLOBAL)
  target_sources(gcpp::std_all INTERFACE FILE_SET std_all TYPE CXX_MODULES
    BASE_DIRS "${_gcpp_std_all}" FILES "${_gcpp_std_all}/std.all.cppm")
  set_target_properties(gcpp::std_all PROPERTIES
    IMPORTED_CONFIGURATIONS NOCONFIG
    IMPORTED_CXX_MODULES_NOCONFIG "std.all=${_gcpp_std_all}/std.all.cppm")
  target_link_libraries(gcpp::std_all INTERFACE gcpp::gcpp)
  unset(_gcpp_std_all)
endif()

# target_native_<kind>(<target> <PRIVATE|PUBLIC|INTERFACE> <item>... ...):
# recorded on <target>, applied to its native library with the same
# visibility.
function(_gcpp_native_requirement cmd kind t)
  if(NOT TARGET ${t})
    message(FATAL_ERROR "${cmd}(${t}): no such target")
  endif()
  set(vis "")
  foreach(a IN LISTS ARGN)
    if(a MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$")
      set(vis ${a})
      continue()
    endif()
    if(vis STREQUAL "")
      message(FATAL_ERROR
        "${cmd}(${t}): PRIVATE, PUBLIC or INTERFACE must come before ${a}")
    endif()
    if(vis MATCHES "^(PRIVATE|PUBLIC)$")
      set_property(TARGET ${t} APPEND PROPERTY GCPP_NATIVE_${kind} "${a}")
    endif()
    if(vis MATCHES "^(PUBLIC|INTERFACE)$")
      set_property(TARGET ${t} APPEND PROPERTY GCPP_NATIVE_INTERFACE_${kind} "${a}")
    endif()
  endforeach()
endfunction()

function(target_native_link_libraries t)
  _gcpp_native_requirement(target_native_link_libraries LINK_LIBRARIES ${t} ${ARGN})
endfunction()
function(target_native_link_options t)
  _gcpp_native_requirement(target_native_link_options LINK_OPTIONS ${t} ${ARGN})
endfunction()
function(target_native_compile_options t)
  _gcpp_native_requirement(target_native_compile_options COMPILE_OPTIONS ${t} ${ARGN})
endfunction()
function(target_native_compile_definitions t)
  _gcpp_native_requirement(target_native_compile_definitions COMPILE_DEFINITIONS ${t} ${ARGN})
endfunction()
function(target_native_include_directories t)
  set(args)
  get_target_property(src ${t} SOURCE_DIR)
  foreach(a IN LISTS ARGN)
    if(NOT a MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$" AND NOT a MATCHES "^\\$<"
       AND NOT IS_ABSOLUTE "${a}")
      set(a "${src}/${a}")
    endif()
    list(APPEND args "${a}")
  endforeach()
  _gcpp_native_requirement(target_native_include_directories INCLUDE_DIRECTORIES
    ${t} ${args})
endfunction()

function(_gcpp_targets_in dir out)
  get_property(t DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(d IN LISTS subdirs)
    _gcpp_targets_in("${d}" more)
    list(APPEND t ${more})
  endforeach()
  set(${out} "${t}" PARENT_SCOPE)
endfunction()

# The link items of <t> (both link properties).
function(_gcpp_link_items t out)
  set(items)
  get_target_property(type ${t} TYPE)
  set(props INTERFACE_LINK_LIBRARIES)
  if(NOT type STREQUAL "INTERFACE_LIBRARY")
    list(APPEND props LINK_LIBRARIES)
  endif()
  foreach(p IN LISTS props)
    get_target_property(v ${t} ${p})
    if(v)
      list(APPEND items ${v})
    endif()
  endforeach()
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

function(_gcpp_real_target name out)
  set(r "")
  if(TARGET "${name}")
    get_target_property(a "${name}" ALIASED_TARGET)
    if(a)
      set(r "${a}")
    else()
      set(r "${name}")
    endif()
  endif()
  set(${out} "${r}" PARENT_SCOPE)
endfunction()

# Whether <t> uses gcpp: it links gcpp::gcpp, directly or through targets of
# this project it links.
function(_gcpp_uses t out)
  set(seen "")
  set(todo "${t}")
  while(todo)
    list(POP_FRONT todo cur)
    _gcpp_link_items(${cur} items)
    foreach(i IN LISTS items)
      # As CMake stores it ($<LINK_ONLY:gcpp::gcpp>, ...); through what the
      # items link, imported targets too (gcpp::gtl, gcpp::std_all).
      _gcpp_link_item("${i}" i)
      if(i STREQUAL "gcpp::gcpp")
        set(${out} TRUE PARENT_SCOPE)
        return()
      endif()
      _gcpp_real_target("${i}" r)
      if(r AND NOT r IN_LIST seen)
        list(APPEND seen ${r})
        list(APPEND todo ${r})
      endif()
    endforeach()
  endwhile()
  set(${out} FALSE PARENT_SCOPE)
endfunction()

# The imported targets with C++ modules that <t> links, directly or through
# what it links.
function(_gcpp_imported_modules t out)
  set(seen "")
  set(found "")
  set(todo "${t}")
  while(todo)
    list(POP_FRONT todo cur)
    _gcpp_link_items(${cur} items)
    foreach(i IN LISTS items)
      _gcpp_real_target("${i}" r)
      if(NOT r OR r IN_LIST seen)
        continue()
      endif()
      list(APPEND seen ${r})
      get_target_property(imported ${r} IMPORTED)
      get_target_property(sets ${r} INTERFACE_CXX_MODULE_SETS)
      if(imported AND sets)
        list(APPEND found ${r})
      endif()
      list(APPEND todo ${r})
    endforeach()
  endwhile()
  set(${out} "${found}" PARENT_SCOPE)
endfunction()

# The program's target options as the compiler sees them on every compile.
function(_gcpp_program_flags out)
  _gcpp_wrapper_flags(f)
  separate_arguments(own NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
  list(APPEND f ${own})
  if(CMAKE_CXX_COMPILER_TARGET)
    list(APPEND f "--target=${CMAKE_CXX_COMPILER_TARGET}")
  endif()
  if(CMAKE_SYSROOT)
    list(APPEND f "--sysroot=${CMAKE_SYSROOT}")
  endif()
  if(CMAKE_CXX_COMPILER_EXTERNAL_TOOLCHAIN)
    list(APPEND f "--gcc-toolchain=${CMAKE_CXX_COMPILER_EXTERNAL_TOOLCHAIN}")
  endif()
  set(${out} "${f}" PARENT_SCOPE)
endfunction()

# runtime-path for the compiles of <t>, found at configure time with
# the plan step's driver query: the native options (the program's target
# flags and <t>'s native target), -fnative-machine, -print-file-name= of the
# runtime. The directory of the native machine's C++ runtime when it is not
# the one the compiler runs with; compiles that load native code run with it
# first in the loader's search path. Asked once per set of native options.
# Not on Windows: the driver does not find a DLL with -print-file-name=.
function(_gcpp_runtime_env t out)
  set(${out} "" PARENT_SCOPE)
  if(CMAKE_HOST_WIN32)
    return()
  endif()
  _gcpp_program_flags(f)
  get_target_property(nt ${t} GCPP_NATIVE_TARGET)
  if(nt)
    list(APPEND f "-fnative-target=${nt}")
  endif()
  string(MD5 key "${f}")
  get_property(known GLOBAL PROPERTY _GCPP_RUNTIME_ENV_${key} SET)
  if(known)
    get_property(env GLOBAL PROPERTY _GCPP_RUNTIME_ENV_${key})
    set(${out} "${env}" PARENT_SCOPE)
    return()
  endif()
  set_property(GLOBAL PROPERTY _GCPP_RUNTIME_ENV_${key} "")
  if(CMAKE_HOST_APPLE)
    set(lib libc++.1.dylib)
    set(var DYLD_LIBRARY_PATH)
  else()
    set(lib libstdc++.so.6)
    if("-stdlib=libc++" IN_LIST f)
      set(lib libc++.so.1)
    endif()
    set(var LD_LIBRARY_PATH)
  endif()
  _gcpp_cxx(cxx)
  execute_process(COMMAND "${cxx}" ${f} -fnative-machine
                          "-print-file-name=${lib}"
                  OUTPUT_VARIABLE found OUTPUT_STRIP_TRAILING_WHITESPACE
                  RESULT_VARIABLE rc ERROR_QUIET)
  if(NOT rc EQUAL 0 OR NOT IS_ABSOLUTE "${found}")
    return()
  endif()
  get_filename_component(dir "${found}" DIRECTORY)
  file(REAL_PATH "${dir}" dir)
  # The runtime the compiler runs with.
  set(own "")
  find_program(_gcpp_ldd ldd)
  if(_gcpp_ldd)
    file(REAL_PATH "${cxx}" cc)
    execute_process(COMMAND "${_gcpp_ldd}" "${cc}" OUTPUT_VARIABLE l ERROR_QUIET)
    string(REGEX REPLACE "([.+])" "\\\\\\1" librx "${lib}")
    string(REGEX MATCH "${librx} => ([^ \n]+)" m "${l}")
    if(CMAKE_MATCH_1)
      get_filename_component(own "${CMAKE_MATCH_1}" DIRECTORY)
      file(REAL_PATH "${own}" own)
    endif()
  endif()
  if(dir STREQUAL own)
    return()
  endif()
  set(env "${CMAKE_COMMAND};-E;env;--modify;${var}=path_list_prepend:${dir}")
  set_property(GLOBAL PROPERTY _GCPP_RUNTIME_ENV_${key} "${env}")
  set(${out} "${env}" PARENT_SCOPE)
endfunction()

# The native requirements of <kind> that apply to <t>'s native code: its own
# (PRIVATE and PUBLIC), then the INTERFACE ones of everything it links,
# through the interface link items of what it links.
function(_gcpp_native_reqs t kind out)
  get_target_property(r ${t} GCPP_NATIVE_${kind})
  set(items "")
  if(r)
    list(APPEND items ${r})
  endif()
  set(seen "${t}")
  _gcpp_link_items(${t} todo)
  while(todo)
    list(POP_FRONT todo i)
    if(i MATCHES "^\\$<LINK_ONLY:(.*)>$")
      set(i "${CMAKE_MATCH_1}")
    endif()
    _gcpp_real_target("${i}" x)
    if(NOT x OR x IN_LIST seen)
      continue()
    endif()
    list(APPEND seen ${x})
    get_target_property(v ${x} GCPP_NATIVE_INTERFACE_${kind})
    if(v)
      _gcpp_genex_items(v ${v})
      list(APPEND items "${v}")
    endif()
    get_target_property(more ${x} INTERFACE_LINK_LIBRARIES)
    if(more)
      list(APPEND todo ${more})
    endif()
  endwhile()
  list(REMOVE_DUPLICATES items)
  set(${out} "${items}" PARENT_SCOPE)
endfunction()

# A JSON string from a CMake value (which may hold generator expressions:
# what they give, paths as CMake writes them, is not escaped again).
function(_gcpp_json out s)
  string(REPLACE "\\" "\\\\" s "${s}")
  string(REPLACE "\"" "\\\"" s "${s}")
  string(REPLACE "\n" "\\n" s "${s}")
  string(REPLACE "\r" "\\r" s "${s}")
  string(REPLACE "\t" "\\t" s "${s}")
  set(${out} "\"${s}\"" PARENT_SCOPE)
endfunction()

# The items of the CMake list ARGN, a generator expression with ';' in it one
# item (a list splits it, as Qt's $<...:-Zc:__cplusplus;-permissive-> is
# split): items are joined again, by $<SEMICOLON>, until their $< and >
# balance.
function(_gcpp_genex_items out)
  set(r "")
  set(cur "")
  set(open 0)
  foreach(s IN LISTS ARGN)
    if(open GREATER 0)
      string(APPEND cur "$<SEMICOLON>${s}")
    else()
      set(cur "${s}")
    endif()
    string(REGEX MATCHALL "[$]<" o "${s}")
    string(REGEX MATCHALL ">" c "${s}")
    list(LENGTH o no)
    list(LENGTH c nc)
    math(EXPR open "${open} + ${no} - ${nc}")
    if(open LESS_EQUAL 0)
      list(APPEND r "${cur}")
      set(open 0)
    endif()
  endforeach()
  if(open GREATER 0)
    list(APPEND r "${cur}")
  endif()
  set(${out} "${r}" PARENT_SCOPE)
endfunction()

# A JSON string from a CMake list item, as an argument: an item that holds a
# generator expression, which may give a list, is one string per element
# (file(GENERATE) evaluates them); one that gives nothing is "", which the
# plan step skips.
function(_gcpp_json_arg out s)
  _gcpp_json(q "${s}")
  if(s MATCHES "[$]<")
    string(REGEX REPLACE "^\"(.*)\"$" "\\1" q "${q}")
    set(q "\"$<JOIN:${q},\"$<COMMA> \">\"")
  endif()
  set(${out} "${q}" PARENT_SCOPE)
endfunction()

# <prefix><v> for each item v of ARGN (an option and its value, such as -D
# and a definition): of each element when the item is a generator expression
# that gives a list.
function(_gcpp_prefixed out prefix)
  _gcpp_genex_items(items ${ARGN})
  set(r "")
  foreach(v IN LISTS items)
    if(v MATCHES "[$]<")
      list(APPEND r "$<LIST:TRANSFORM,${v},PREPEND,${prefix}>")
    else()
      list(APPEND r "${prefix}${v}")
    endif()
  endforeach()
  set(${out} "${r}" PARENT_SCOPE)
endfunction()

function(_gcpp_json_list out)
  _gcpp_genex_items(items ${ARGN})
  set(words "")
  foreach(s IN LISTS items)
    _gcpp_json_arg(q "${s}")
    list(APPEND words "${q}")
  endforeach()
  list(JOIN words ", " j)
  set(${out} "[${j}]" PARENT_SCOPE)
endfunction()

# The linkable file of a library target for a link line, or nothing.
function(_gcpp_linker_file x out)
  set(${out} "" PARENT_SCOPE)
  get_target_property(type ${x} TYPE)
  if(type MATCHES "^(SHARED|STATIC|MODULE|UNKNOWN)_LIBRARY$")
    set(${out} "$<TARGET_LINKER_FILE:${x}>" PARENT_SCOPE)
  endif()
endfunction()

# The runtime file of an imported shared library target that is not the
# file it links with (a DLL beside its import library, IMPORTED_LOCATION and
# IMPORTED_IMPLIB), per configuration, or nothing: native-link names it so
# that the compiler finds it (4.6, -fnative-library-dir=).
function(_gcpp_runtime_file x out)
  set(${out} "" PARENT_SCOPE)
  get_target_property(type ${x} TYPE)
  get_target_property(imported ${x} IMPORTED)
  if(imported AND type STREQUAL "SHARED_LIBRARY")
    set(f "$<TARGET_FILE:${x}>")
    set(${out} "$<$<AND:$<BOOL:${f}>,$<NOT:$<STREQUAL:${f},$<TARGET_LINKER_FILE:${x}>>>>:${f}>" PARENT_SCOPE)
  endif()
endfunction()

# A link item as CMake stores it, for a link line: the target or library it
# names, or nothing. CMake's markers of the directory an item was added in
# (::@(id), ::@) name nothing; $<LINK_ONLY:x> and $<BUILD_INTERFACE:x> are x
# (for this build); $<INSTALL_INTERFACE:x> is nothing. Another generator
# expression stays, for file(GENERATE) to evaluate.
function(_gcpp_link_item i out)
  if(i MATCHES "^::@")
    set(i "")
  endif()
  while(i MATCHES "^\\$<(LINK_ONLY|BUILD_INTERFACE):(.*)>$")
    set(i "${CMAKE_MATCH_2}")
  endwhile()
  if(i MATCHES "^\\$<INSTALL_INTERFACE:")
    set(i "")
  endif()
  set(${out} "${i}" PARENT_SCOPE)
endfunction()

# A link item that is not a target, for a link line: a library name (not a
# path, a flag or a generator expression) is linked by name, as CMake links it
# (-l<name>, which the driver gives a Windows linker as <name>.lib).
function(_gcpp_link_name i out)
  if(NOT i MATCHES "^-|[$]<|/|\\\\" AND NOT IS_ABSOLUTE "${i}")
    set(i "-l${i}")
  endif()
  set(${out} "${i}" PARENT_SCOPE)
endfunction()

# The usage requirements of the library target <x> that is not a target of
# targets.json (an imported target, or one of this project that does not use
# gcpp), and of the targets it links, for a native build: include
# directories (as -isystem for an imported target, as CMake does), compile
# definitions and options, the files and items to link, and the targets of
# targets.json it links (by name). With a seventh argument, also the runtime
# files of the imported shared libraries (_gcpp_runtime_file).
function(_gcpp_usage x listed opts_out link_out lopts_out targets_out)
  set(opts "")
  set(link "")
  set(runtime "")
  set(targets "")
  set(lopts "")
  set(seen "")
  set(todo "${x}")
  while(todo)
    list(POP_FRONT todo i)
    _gcpp_link_item("${i}" i)
    if(NOT i)
      continue()
    endif()
    _gcpp_real_target("${i}" r)
    if(NOT r)
      _gcpp_link_name("${i}" i)
      list(APPEND link "${i}")
      continue()
    endif()
    if(r IN_LIST seen)
      continue()
    endif()
    list(APPEND seen ${r})
    if(r IN_LIST listed)
      list(APPEND targets ${r})
      continue()
    endif()
    get_target_property(imported ${r} IMPORTED)
    get_target_property(v ${r} INTERFACE_INCLUDE_DIRECTORIES)
    if(v)
      if(imported)
        _gcpp_prefixed(d "-isystem" ${v})
      else()
        _gcpp_prefixed(d "-I" ${v})
      endif()
      list(APPEND opts ${d})
    endif()
    get_target_property(v ${r} INTERFACE_COMPILE_DEFINITIONS)
    if(v)
      _gcpp_prefixed(d "-D" ${v})
      list(APPEND opts ${d})
    endif()
    get_target_property(v ${r} INTERFACE_COMPILE_OPTIONS)
    if(v)
      list(APPEND opts ${v})
    endif()
    get_target_property(v ${r} INTERFACE_LINK_OPTIONS)
    if(v)
      list(APPEND lopts ${v})
    endif()
    _gcpp_linker_file(${r} lf)
    if(lf)
      list(APPEND link "${lf}")
    endif()
    _gcpp_runtime_file(${r} rf)
    if(rf)
      list(APPEND runtime "${rf}")
    endif()
    get_target_property(v ${r} INTERFACE_LINK_LIBRARIES)
    if(v)
      list(APPEND todo ${v})
    endif()
  endwhile()
  set(${opts_out} "${opts}" PARENT_SCOPE)
  set(${link_out} "${link}" PARENT_SCOPE)
  set(${lopts_out} "${lopts}" PARENT_SCOPE)
  set(${targets_out} "${targets}" PARENT_SCOPE)
  if(ARGC GREATER 6)
    set(${ARGV6} "${runtime}" PARENT_SCOPE)
  endif()
endfunction()

# <t>'s entry of targets.json.
function(_gcpp_target_json t listed out)
  get_target_property(type ${t} TYPE)
  if(type STREQUAL "EXECUTABLE")
    set(kind executable)
  elseif(type MATCHES "^(SHARED|MODULE)_LIBRARY$")
    set(kind shared)
  elseif(type STREQUAL "STATIC_LIBRARY")
    set(kind static)
  elseif(type STREQUAL "OBJECT_LIBRARY")
    set(kind object)
  else()
    set(kind interface)
  endif()

  # Units: the target's objects, without their files (4.6: the plan step
  # finds each one's database entry by its object).
  set(sources "")
  if(NOT kind STREQUAL "interface")
    set(objs "$<TARGET_OBJECTS:${t}>")
    list(APPEND sources
      "$<$<BOOL:${objs}>:{ \"object\": \"$<JOIN:${objs},\" }$<COMMA>\n        { \"object\": \">\" }>")
  endif()
  list(JOIN sources ",\n        " sources_j)

  # links (project targets, directly) and link (everything else).
  _gcpp_link_items(${t} items)
  set(links "")
  set(link "")
  foreach(i IN LISTS items)
    _gcpp_link_item("${i}" i)
    if(NOT i OR i MATCHES "^gcpp::")
      continue()
    endif()
    _gcpp_real_target("${i}" x)
    if(x AND x IN_LIST listed)
      list(APPEND links "${x}")
    elseif(x)
      _gcpp_usage(${x} "${listed}" unused_opts xlink unused_lopts xtargets)
      list(APPEND link ${xlink})
      list(APPEND links ${xtargets})
    else()
      _gcpp_link_name("${i}" i)
      list(APPEND link "${i}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES links)
  _gcpp_json_list(links_j ${links})
  _gcpp_json_list(link_j ${link})

  if(kind MATCHES "^(shared|static)$")
    set(file_j "\"$<TARGET_LINKER_FILE:${t}>\"")
  else()
    set(file_j "null")
  endif()

  # Native requirements, resolved.
  _gcpp_native_reqs(${t} COMPILE_OPTIONS opts)
  _gcpp_native_reqs(${t} COMPILE_DEFINITIONS defs)
  _gcpp_native_reqs(${t} INCLUDE_DIRECTORIES incs)
  set(nco ${opts})
  _gcpp_prefixed(d "-D" ${defs})
  list(APPEND nco ${d})
  _gcpp_prefixed(d "-I" ${incs})
  list(APPEND nco ${d})

  # Native link requirements: a target of targets.json by name; any other
  # library target with its usage requirements (the native compiles get its
  # include directories, definitions and options).
  _gcpp_native_reqs(${t} LINK_LIBRARIES nlibs)
  _gcpp_native_reqs(${t} LINK_OPTIONS nlo)
  set(nl "")
  set(nrt "")
  foreach(l IN LISTS nlibs)
    _gcpp_link_item("${l}" l)
    if(NOT l)
      continue()
    endif()
    _gcpp_real_target("${l}" x)
    if(x AND x IN_LIST listed)
      list(APPEND nl "{ \"target\": \"${x}\" }")
    elseif(x)
      _gcpp_usage(${x} "${listed}" xopts xlink xlopts xtargets xruntime)
      list(APPEND nco ${xopts})
      list(APPEND nlo ${xlopts})
      foreach(xt IN LISTS xtargets)
        list(APPEND nl "{ \"target\": \"${xt}\" }")
      endforeach()
      foreach(lf IN LISTS xlink)
        _gcpp_json_arg(q "${lf}")
        list(APPEND nl "${q}")
      endforeach()
      list(APPEND nrt ${xruntime})
    else()
      _gcpp_link_name("${l}" l)
      _gcpp_json_arg(q "${l}")
      list(APPEND nl "${q}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES nl)
  list(JOIN nl ", " nl_j)
  # A runtime file, after the files to link (one of them is its import
  # library): the item, or nothing in a configuration that has none.
  list(REMOVE_DUPLICATES nrt)
  foreach(rf IN LISTS nrt)
    _gcpp_json(q "${rf}")
    string(APPEND nl_j "$<$<BOOL:${rf}>:$<COMMA> ${q}>")
  endforeach()
  _gcpp_json_list(nco_j ${nco})
  _gcpp_json_list(nlo_j ${nlo})

  # Modules of imported targets, for native code.
  _gcpp_imported_modules(${t} imods)
  set(im "")
  foreach(x IN LISTS imods)
    get_target_property(pairs ${x} IMPORTED_CXX_MODULES_NOCONFIG)
    if(NOT pairs)
      foreach(c IN LISTS CMAKE_CONFIGURATION_TYPES CMAKE_BUILD_TYPE)
        string(TOUPPER "${c}" C)
        get_target_property(pairs ${x} IMPORTED_CXX_MODULES_${C})
        if(pairs)
          break()
        endif()
      endforeach()
    endif()
    foreach(p IN LISTS pairs)
      if(p MATCHES "^([^=]+)=(.*)$")
        _gcpp_json(n "${CMAKE_MATCH_1}")
        _gcpp_json(s "${CMAKE_MATCH_2}")
        list(APPEND im "{ \"name\": ${n}, \"source\": ${s} }")
      endif()
    endforeach()
  endforeach()
  list(JOIN im ",\n        " im_j)

  _gcpp_json(name_j "${t}")
  set(${out} "    {
      \"name\": ${name_j},
      \"kind\": \"${kind}\",
      \"sources\": [
        ${sources_j}
      ],
      \"links\": ${links_j},
      \"link\": ${link_j},
      \"file\": ${file_j},
      \"native-compile-options\": ${nco_j},
      \"native-link\": [${nl_j}],
      \"native-link-options\": ${nlo_j},
      \"imported-modules\": [
        ${im_j}
      ]
    }" PARENT_SCOPE)
endfunction()

# The C++ sources of <t> with full paths: its sources and the files of its C++
# module sets. One given by a generator expression is not among them.
function(_gcpp_cxx_sources t out)
  get_target_property(dir ${t} SOURCE_DIR)
  get_target_property(srcs ${t} SOURCES)
  if(NOT srcs)
    set(srcs "")
  endif()
  get_target_property(sets ${t} CXX_MODULE_SETS)
  foreach(s IN LISTS sets)
    get_target_property(files ${t} CXX_MODULE_SET_${s})
    if(files)
      list(APPEND srcs ${files})
    endif()
  endforeach()
  list(REMOVE_DUPLICATES srcs)
  set(found "")
  foreach(s IN LISTS srcs)
    if(s MATCHES "^\\$<")
      continue()
    endif()
    get_filename_component(ext "${s}" LAST_EXT)
    string(SUBSTRING "${ext}" 1 -1 ext)
    if(NOT ext IN_LIST CMAKE_CXX_SOURCE_FILE_EXTENSIONS AND
       NOT ext MATCHES "^(cppm|ixx|mpp|cxxm|c\\+\\+m|ccm)$")
      continue()
    endif()
    get_filename_component(abs "${s}" ABSOLUTE BASE_DIR "${dir}")
    list(APPEND found "${abs}")
  endforeach()
  set(${out} "${found}" PARENT_SCOPE)
endfunction()

# Gives the C++ sources of <t> what its compiles load, @<dir>/load/<t>.rsp,
# and names that file in their dependency files, so a change in what the
# target loads reruns them. These are options of the sources, not of the
# target: CMake (4.4 and later) compiles a module interface once more for
# every importing target whose options differ from its own target's, and an
# option that names the target differs for all of them. The name is the
# compiling target's, so a source of two targets loads each one's; in such a
# copy of a module interface (<t>@synth_<n>) it is the interface's own target.
function(_gcpp_load_arguments t dir)
  set(rsp "${dir}/load/$<LIST:TRANSFORM,$<TARGET_PROPERTY:NAME>,REPLACE,@synth_[0-9a-f]+$,>.rsp")
  _gcpp_cxx_sources(${t} srcs)
  foreach(s IN LISTS srcs)
    get_property(given SOURCE "${s}" TARGET_DIRECTORY ${t} PROPERTY _GCPP_LOAD)
    if(NOT given)
      set_property(SOURCE "${s}" TARGET_DIRECTORY ${t} PROPERTY _GCPP_LOAD TRUE)
      set_property(SOURCE "${s}" TARGET_DIRECTORY ${t} APPEND PROPERTY
        COMPILE_OPTIONS "@${rsp}" "-Xclang=-fdepfile-entry=${rsp}")
    endif()
  endforeach()
endfunction()

# GCPP_PRINT_GENERATED: each C++ source of the targets <users> writes its
# view with -fprint-generated (a property of the source in the target's
# directory), and gcpp/generated/.clangd keeps clangd's diagnostics off the
# views (they are not compiled). A source outside the source directory is
# named from it with __ for each "..".
function(_gcpp_print_generated users)
  set(out "${CMAKE_BINARY_DIR}/gcpp/generated")
  file(MAKE_DIRECTORY "${out}")
  file(WRITE "${out}/.clangd"
    "# The generated views of GCPP_PRINT_GENERATED: for reading, not compiled.\n"
    "Diagnostics:\n  Suppress: '*'\n")
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    _gcpp_cxx_sources(${t} srcs)
    foreach(abs IN LISTS srcs)
      file(RELATIVE_PATH rel "${CMAKE_SOURCE_DIR}" "${abs}")
      string(REPLACE "../" "__/" rel "${rel}")
      set_property(SOURCE "${abs}" TARGET_DIRECTORY ${t} APPEND PROPERTY
        COMPILE_OPTIONS "-fprint-generated=${out}/${rel}.gen.cpp")
    endforeach()
  endforeach()
endfunction()

# The native side of the build, made at the end of the configuration:
# targets.json, the plan step and the converter, the native step, and for
# each target that uses gcpp its load arguments and its order after the
# native step.
function(_gcpp_setup)
  get_property(done GLOBAL PROPERTY _GCPP_SETUP_DONE)
  if(done)
    return()
  endif()
  set_property(GLOBAL PROPERTY _GCPP_SETUP_DONE TRUE)

  _gcpp_targets_in("${CMAKE_SOURCE_DIR}" all)
  set(listed "")
  set(users "")
  foreach(t IN LISTS all)
    get_target_property(type ${t} TYPE)
    get_target_property(imported ${t} IMPORTED)
    if(imported OR NOT type MATCHES
       "^(EXECUTABLE|SHARED_LIBRARY|MODULE_LIBRARY|STATIC_LIBRARY|OBJECT_LIBRARY|INTERFACE_LIBRARY)$")
      continue()
    endif()
    list(APPEND listed ${t})
    _gcpp_uses(${t} u)
    if(u)
      list(APPEND users ${t})
    endif()
  endforeach()
  if(NOT users)
    return()
  endif()
  if(GCPP_PRINT_GENERATED)
    _gcpp_print_generated("${users}")
  endif()

  get_property(multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  if(multi)
    set(dir "${CMAKE_BINARY_DIR}/gcpp/$<CONFIG>")
  else()
    set(dir "${CMAKE_BINARY_DIR}/gcpp")
  endif()

  # Each target's entry is evaluated with that target as the head target: a
  # usage requirement copied from what it links may name the consumer
  # ($<TARGET_PROPERTY:prop>, as Qt's targets do), which file(GENERATE) alone
  # cannot evaluate.
  set(entries "")
  foreach(t IN LISTS listed)
    set_property(TARGET ${t} PROPERTY EXPORT_COMPILE_COMMANDS ON)
    _gcpp_target_json(${t} "${listed}" e)
    set_property(TARGET ${t} PROPERTY _GCPP_TARGET_JSON "${e}")
    list(APPEND entries
         "$<TARGET_GENEX_EVAL:${t},$<TARGET_PROPERTY:${t},_GCPP_TARGET_JSON>>")
  endforeach()
  list(JOIN entries ",\n" entries_j)
  # A compiler driver that runs clang (em++): the plan step reads its
  # commands as the clang's, with the flags it adds.
  set(wrapper_j "")
  if(EMSCRIPTEN)
    _gcpp_cxx(cxx)
    _gcpp_wrapper_flags(wf)
    set(words "")
    foreach(w IN LISTS wf)
      _gcpp_json(q "${w}")
      list(APPEND words "${q}")
    endforeach()
    list(JOIN words ", " words_j)
    _gcpp_json(wrapper_q "${CMAKE_CXX_COMPILER}")
    _gcpp_json(driver_q "${cxx}")
    set(wrapper_j "  \"compiler\": {\"wrapper\": ${wrapper_q}, \"driver\": ${driver_q}, \"arguments\": [${words_j}]},\n")
  endif()
  # file(GENERATE) evaluates the content for each enabled language: native
  # compiles are C++ ones, so a requirement for a language
  # ($<COMPILE_LANGUAGE:CXX>, in Qt's) is evaluated for C++.
  file(GENERATE OUTPUT "${dir}/targets.json" CONTENT
    "{\n  \"version\": 1,\n${wrapper_j}  \"targets\": [\n${entries_j}\n  ]\n}\n"
    CONDITION "$<COMPILE_LANGUAGE:CXX>")

  # The compiler stamp, checked on every build and written only when the
  # compiler's version changed (gcppCompiler.cmake): what the old compiler
  # made depends on it (the compiles through -fdepfile-entry= above, the plan
  # step and the actions of native.ninja here). Its byproduct makes Ninja look
  # at the file again after the check, so an unchanged compiler reruns
  # nothing.
  # A package has a VERSION file beside bin/, which names its revision: its
  # content is compared with the shell's own commands (gcppCompiler.bat,
  # gcppCompiler.sh), with no process but the one the build starts for every
  # custom command. A compiler without one (a development tree) is asked for
  # its version (gcppCompiler.cmake).
  get_property(pkg GLOBAL PROPERTY GCPP_PACKAGE_DIR)
  set(stamp "${CMAKE_BINARY_DIR}/gcpp/compiler")
  _gcpp_cxx(cxx)
  get_filename_component(version "${cxx}" DIRECTORY)
  get_filename_component(version "${version}/../VERSION" ABSOLUTE)
  if(EXISTS "${version}" AND CMAKE_HOST_WIN32)
    file(TO_NATIVE_PATH "${pkg}/gcppCompiler.bat" check)
    file(TO_NATIVE_PATH "${version}" version_n)
    file(TO_NATIVE_PATH "${stamp}" stamp_n)
    set(check_cmd "${check}" "${version_n}" "${stamp_n}")
  elseif(EXISTS "${version}")
    set(check_cmd /bin/sh "${pkg}/gcppCompiler.sh" "${version}" "${stamp}")
  else()
    set(check_cmd "${CMAKE_COMMAND}" "-DGCPP_CXX=${cxx}"
                  "-DGCPP_STAMP=${stamp}" -P "${pkg}/gcppCompiler.cmake")
  endif()
  add_custom_target(gcpp-compiler
    COMMAND ${check_cmd}
    BYPRODUCTS "${stamp}"
    VERBATIM)
  # Also now: the compiles that do not wait for gcpp-compiler (CMake's module
  # scans) find the stamp they depend on from the first build on.
  execute_process(COMMAND ${check_cmd})

  # The plan step, then the converter.
  # With Emscripten, CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS is emscan-deps, which
  # adds em++'s flags to its own command line: the package's clang-scan-deps.
  if(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS AND NOT EMSCRIPTEN)
    set(scan "${CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS}")
  else()
    get_filename_component(bin "${cxx}" DIRECTORY)
    set(scan "${bin}/clang-scan-deps")
  endif()
  # One response file per target and configuration. They exist from configure
  # on, empty until the plan step writes them: a compile that does not wait
  # for the plan step finds its file, such as the copy of a module interface
  # that CMake compiles for an importing target with other options.
  set(rsps "")
  foreach(t IN LISTS listed)
    list(APPEND rsps "${dir}/load/${t}.rsp")
    if(multi)
      list(TRANSFORM CMAKE_CONFIGURATION_TYPES
           REPLACE "(.+)" "${CMAKE_BINARY_DIR}/gcpp/\\1/load/${t}.rsp"
           OUTPUT_VARIABLE now)
    else()
      set(now "${dir}/load/${t}.rsp")
    endif()
    foreach(f IN LISTS now)
      if(NOT EXISTS "${f}")
        file(WRITE "${f}" "")
      endif()
    endforeach()
  endforeach()
  add_custom_command(
    OUTPUT "${dir}/plan.json"
    BYPRODUCTS "${dir}/native.ninja" ${rsps}
    COMMAND "${scan}" -format=gcpp-plan
            "-compilation-database=${CMAKE_BINARY_DIR}/compile_commands.json"
            "-gcpp-targets=${dir}/targets.json" "-gcpp-dir=${dir}"
    COMMAND "${CMAKE_COMMAND}" "-DGCPP_PLAN=${dir}/plan.json"
            "-DGCPP_STAMP=${stamp}" -P "${pkg}/gcppNinja.cmake"
    DEPENDS "${CMAKE_BINARY_DIR}/compile_commands.json" "${dir}/targets.json"
            "${stamp}"
    DEPFILE "${dir}/plan.d"
    COMMENT "gcpp: planning the native side"
    VERBATIM)

  # The native step, run on every build; the nested Ninja decides.
  set(jobs "")
  if(GCPP_NATIVE_JOBS)
    set(jobs "-j${GCPP_NATIVE_JOBS}")
  endif()
  # The native libraries the step may write (4.6: <dir>/native/lib<name>.
  # native.so, .dylib, <name>.native.dll), named as its byproducts: the
  # program's compiles that load one list it in their dependency files, and
  # Ninja looks at it again after the step only when an edge of this build
  # writes it. Otherwise a relinked library leaves those compiles out of date
  # until the next build.
  set(nlibs "")
  foreach(t IN LISTS listed)
    if(CMAKE_HOST_WIN32)
      list(APPEND nlibs "${dir}/native/${t}.native.dll")
    elseif(CMAKE_HOST_APPLE)
      list(APPEND nlibs "${dir}/native/lib${t}.native.dylib")
    else()
      list(APPEND nlibs "${dir}/native/lib${t}.native.so")
    endif()
  endforeach()
  # Holding ${dir}/build.lock, which clangd takes when it builds native code
  # after a save.
  add_custom_target(gcpp-native
    COMMAND "${CMAKE_COMMAND}" "-DGCPP_LOCK=${dir}/build.lock"
            "-DGCPP_COMMAND=${CMAKE_MAKE_PROGRAM};-f;${dir}/native.ninja;${jobs}"
            -P "${pkg}/gcppLock.cmake"
    DEPENDS "${dir}/plan.json"
    BYPRODUCTS ${nlibs}
    COMMENT "gcpp: building native code"
    USES_TERMINAL
    VERBATIM)
  # What links gcpp::gcpp waits for the native step. This reaches the copy of
  # a module interface that CMake compiles for an importing target with other
  # options: the copy takes what its target links, not the dependencies added
  # to the target below.
  add_dependencies(gcpp::gcpp gcpp-native)
  # After the targets whose files native links use, also those an imported
  # target brings. A target that uses gcpp waits for the native step itself:
  # native links use its native copy, built in the step.
  foreach(t IN LISTS listed)
    _gcpp_native_reqs(${t} LINK_LIBRARIES reqs)
    foreach(l IN LISTS reqs)
      _gcpp_link_item("${l}" l)
      _gcpp_real_target("${l}" x)
      if(x AND x IN_LIST users)
        continue()
      elseif(x AND x IN_LIST listed)
        add_dependencies(gcpp-native ${x})
      elseif(x)
        _gcpp_usage(${x} "${listed}" unused_opts unused_link unused_lopts xts)
        foreach(xt IN LISTS xts)
          add_dependencies(gcpp-native ${xt})
        endforeach()
      endif()
    endforeach()
  endforeach()

  foreach(t IN LISTS users)
    # An INTERFACE library compiles nothing: the targets that link it use
    # gcpp through it and get these.
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    add_dependencies(${t} gcpp-native)
    _gcpp_load_arguments(${t} "${dir}")
    _gcpp_runtime_env(${t} env)
    if(env)
      get_target_property(l ${t} CXX_COMPILER_LAUNCHER)
      if(NOT l)
        set(l "")
      endif()
      set_property(TARGET ${t} PROPERTY CXX_COMPILER_LAUNCHER ${env} ${l})
    endif()
  endforeach()
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gcpp_setup)
