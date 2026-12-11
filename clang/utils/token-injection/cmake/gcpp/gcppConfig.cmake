# Generative C++ (gcpp): the CMake package. find_package(gcpp REQUIRED) provides
#
#   gcpp::gcpp                an INTERFACE target with the options of the
#                             language extensions; link it to every target
#                             that uses them
#   gcpp::gtl                 the gtl modules (import gtl.syntax; ...), compiled
#                             in the consumer's build; it links gcpp::gcpp
#   target_native_link_libraries(), target_native_link_options(),
#   target_native_compile_options(), target_native_compile_definitions(),
#   target_native_include_directories()
#                             usage requirements of the native code only
#                             (recon/spec/behavior.md 4.1)
#
# It is found as <package>/lib/cmake/gcpp: with the package's bin directory on
# the PATH, CMAKE_PREFIX_PATH=<package> or gcpp_DIR=<package>/lib/cmake/gcpp.
#
# The build follows recon/spec/behavior.md 4.6 and uses only its interface:
# every compile is one version of one unit for one machine
# (-fmodule-version=native, -fnative-machine); one plan step (clang-scan-deps
# -format=gcpp-plan) on compile_commands.json says which compiles are needed;
# the others are empty (-fgcpp-plan=). For each target t that uses gcpp, made
# at the end of the configuration:
#
#   t                          the first compiles (target version, for the
#                              program); they load the native libraries
#   t.gcpp-native              shared library: the native library; t's sources
#                              compiled -fmodule-version=native -fnative-machine
#   t.gcpp-for-native          object library: t's sources, -fnative-machine;
#                              its objects go into t.gcpp-native
#   t.gcpp-native-for-program  object library: t's sources,
#                              -fmodule-version=native; linked into t
#
# A compile that reads the plan lists its plan entry in its dependency file,
# so a change in the plan reruns exactly the compiles whose entries changed.
# Native code needs a Ninja generator.
#
# In a cross build (the native machine is not the program's: the compiler says
# so) t.gcpp-native is an object library and the native library is linked by
# the documented link step, a custom command; the project's targets named in
# native link requirements are compiled again for the native machine.

include_guard(GLOBAL)

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
  message(FATAL_ERROR
    "gcpp: a gcpp project is built with a Ninja generator (Ninja or Ninja "
    "Multi-Config): CMake builds C++ modules with Clang only there "
    "(recon/spec/behavior.md 4.6). This build uses '${CMAKE_GENERATOR}'.")
endif()

# The target of native code (-fnative-target=), per target, initialized from
# the variable of the same name, so a toolchain file can set it.
define_property(TARGET PROPERTY GCPP_NATIVE_TARGET
  INITIALIZE_FROM_VARIABLE GCPP_NATIVE_TARGET
  BRIEF_DOCS "The target of native code (-fnative-target=)")

# The plan step reads the program's ordinary compiles.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(GCPP_COMPILE_OPTIONS -std=c++26 -freflection -ftoken-injection -fdecorators)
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

# gcpp::gtl: the gtl headers as named modules (spec 17), import gtl.syntax; and
# the like. As for import std;, the package ships their sources,
# <package>/share/gtl/<module>.cppm, beside the compiler's bin directory, and
# CMake compiles them in the consumer's build: an imported target with a
# CXX_MODULES file set gets a module compile per set of consumer settings.
if(NOT TARGET gcpp::gtl)
  get_filename_component(_gcpp_gtl "${CMAKE_CXX_COMPILER}" DIRECTORY)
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

set_property(GLOBAL PROPERTY GCPP_PACKAGE_DIR "${CMAKE_CURRENT_LIST_DIR}")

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
      if(i STREQUAL "gcpp::gcpp")
        set(${out} TRUE PARENT_SCOPE)
        return()
      endif()
      _gcpp_real_target("${i}" r)
      if(r AND NOT r IN_LIST seen)
        get_target_property(imported ${r} IMPORTED)
        if(NOT imported)
          list(APPEND seen ${r})
          list(APPEND todo ${r})
        endif()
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

# The C++ sources of <t>, absolute, and its module file sets as
# "<set>|<visibility>".
function(_gcpp_sources t sources_out sets_out)
  get_target_property(src ${t} SOURCE_DIR)
  get_target_property(sources ${t} SOURCES)
  set(abs)
  foreach(s IN LISTS sources)
    if(s MATCHES "^\\$<")
      continue()
    endif()
    if(NOT IS_ABSOLUTE "${s}")
      set(s "${src}/${s}")
    endif()
    cmake_path(NORMAL_PATH s)
    if(s MATCHES "\\.(cpp|cc|cxx|c\\+\\+|C|cppm|ccm|cxxm|c\\+\\+m|ixx|mpp)$")
      list(APPEND abs "${s}")
    endif()
  endforeach()
  get_target_property(sets ${t} CXX_MODULE_SETS)
  get_target_property(isets ${t} INTERFACE_CXX_MODULE_SETS)
  if(NOT sets)
    set(sets "")
  endif()
  if(NOT isets)
    set(isets "")
  endif()
  set(all ${sets} ${isets})
  list(REMOVE_DUPLICATES all)
  set(out_sets)
  foreach(set IN LISTS all)
    if(set IN_LIST sets AND set IN_LIST isets)
      list(APPEND out_sets "${set}|PUBLIC")
    elseif(set IN_LIST sets)
      list(APPEND out_sets "${set}|PRIVATE")
    else()
      list(APPEND out_sets "${set}|INTERFACE")
    endif()
  endforeach()
  set(${sources_out} "${abs}" PARENT_SCOPE)
  set(${sets_out} "${out_sets}" PARENT_SCOPE)
endfunction()

# The plan entry of a compile of <file> (4.6: <dir>/<key>.json).
function(_gcpp_plan_entry file version machine out)
  string(MD5 key "${file}\n${version}\n${machine}")
  set(${out} "${CMAKE_BINARY_DIR}/gcpp/plan/${key}.json" PARENT_SCOPE)
endfunction()

# The program's target options as the compiler sees them on every compile.
function(_gcpp_program_flags out)
  separate_arguments(f NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
  if(CMAKE_CXX_COMPILER_TARGET)
    list(APPEND f "--target=${CMAKE_CXX_COMPILER_TARGET}")
  endif()
  if(CMAKE_SYSROOT)
    list(APPEND f "--sysroot=${CMAKE_SYSROOT}")
  endif()
  set(${out} "${f}" PARENT_SCOPE)
endfunction()

# Whether native code for the native target <nt> (empty: the default) is a
# cross build, and the native triple: the compiler compares the triples of a
# compile with and without -fnative-machine.
function(_gcpp_cross nt cross_out triple_out)
  string(MAKE_C_IDENTIFIER "GCPP_CROSS_${nt}" key)
  get_property(known GLOBAL PROPERTY ${key} SET)
  if(NOT known)
    _gcpp_program_flags(f)
    if(nt)
      list(APPEND f "-fnative-target=${nt}")
    endif()
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" ${f} -print-effective-triple
      OUTPUT_VARIABLE program OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" ${f} -fnative-machine
      -print-effective-triple
      OUTPUT_VARIABLE native OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(program STREQUAL native)
      set_property(GLOBAL PROPERTY ${key} "0;${native}")
    else()
      set_property(GLOBAL PROPERTY ${key} "1;${native}")
    endif()
  endif()
  get_property(v GLOBAL PROPERTY ${key})
  list(GET v 0 c)
  list(GET v 1 triple)
  set(${cross_out} ${c} PARENT_SCOPE)
  set(${triple_out} "${triple}" PARENT_SCOPE)
endfunction()

# The file of a shared or static library <name> for the native triple.
function(_gcpp_native_lib_file name triple kind out)
  set(dir "${CMAKE_BINARY_DIR}/gcpp/native")
  if(kind STREQUAL "STATIC")
    if(triple MATCHES "msvc")
      set(f "${dir}/${name}.lib")
    else()
      set(f "${dir}/lib${name}.a")
    endif()
  elseif(triple MATCHES "windows|mingw|cygwin")
    set(f "${dir}/${name}.dll")
  elseif(triple MATCHES "apple|darwin|macos")
    set(f "${dir}/lib${name}.dylib")
  else()
    set(f "${dir}/lib${name}.so")
  endif()
  set(${out} "${f}" PARENT_SCOPE)
endfunction()

# The documented link step of a native shared library (4.6), as a custom
# command: <inputs> are objects, libraries and options, <deps> what it waits
# for.
function(_gcpp_native_link out triple inputs deps nt)
  _gcpp_program_flags(f)
  if(nt)
    list(APPEND f "-fnative-target=${nt}")
  endif()
  set(rpath)
  if(NOT triple MATCHES "windows|mingw|cygwin")
    set(rpath "-Wl,-rpath,${CMAKE_BINARY_DIR}/gcpp/native")
  endif()
  add_custom_command(OUTPUT "${out}"
    COMMAND "${CMAKE_CXX_COMPILER}" ${f} -fnative-machine -shared ${inputs}
            ${rpath} -o "${out}"
    DEPENDS ${deps}
    COMMAND_EXPAND_LISTS
    VERBATIM
    COMMENT "Linking native library ${out}")
endfunction()

# The native-machine copy of <r>, a target of the project named in native link
# requirements (directly or through what they link), in a cross build: <r>'s
# sources compiled with -fnative-machine, archived (static or object library)
# or linked (shared library). <items_out> is what links it, <deps_out> what
# that waits for.
function(_gcpp_native_copy r triple items_out deps_out)
  get_property(done TARGET ${r} PROPERTY GCPP_NATIVE_COPY_ITEMS SET)
  if(NOT done)
    set_property(TARGET ${r} PROPERTY GCPP_NATIVE_COPY_ITEMS "")
    get_target_property(type ${r} TYPE)
    set(items)
    set(deps)
    if(NOT type STREQUAL "INTERFACE_LIBRARY")
      set(copy "${r}.gcpp-machine")
      add_library(${copy} OBJECT)
      get_target_property(src ${r} SOURCE_DIR)
      get_target_property(sources ${r} SOURCES)
      foreach(x IN LISTS sources)
        if(NOT x MATCHES "^\\$<" AND NOT IS_ABSOLUTE "${x}")
          set(x "${src}/${x}")
        endif()
        target_sources(${copy} PRIVATE "${x}")
      endforeach()
      foreach(p COMPILE_OPTIONS COMPILE_DEFINITIONS INCLUDE_DIRECTORIES
                COMPILE_FEATURES)
        set_property(TARGET ${copy} PROPERTY ${p} "$<TARGET_PROPERTY:${r},${p}>")
      endforeach()
      foreach(p C_STANDARD CXX_STANDARD C_EXTENSIONS CXX_EXTENSIONS)
        get_target_property(v ${r} ${p})
        if(NOT v STREQUAL "v-NOTFOUND")
          set_property(TARGET ${copy} PROPERTY ${p} "${v}")
        endif()
      endforeach()
      target_compile_options(${copy} PRIVATE -fnative-machine)
      set_target_properties(${copy} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_SCAN_FOR_MODULES OFF
        EXPORT_COMPILE_COMMANDS OFF)
    endif()
    # What r links, for the native machine.
    _gcpp_link_items(${r} links)
    _gcpp_native_inputs("${links}" ${triple} link_items link_deps)
    if(type MATCHES "^(STATIC_LIBRARY|OBJECT_LIBRARY)$")
      _gcpp_native_lib_file(${r} ${triple} STATIC file)
      if(CMAKE_CXX_COMPILER_AR)
        set(ar "${CMAKE_CXX_COMPILER_AR}")
      else()
        set(ar "${CMAKE_AR}")
      endif()
      add_custom_command(OUTPUT "${file}"
        COMMAND "${CMAKE_COMMAND}" -E rm -f "${file}"
        COMMAND "${ar}" qcs "${file}" "$<TARGET_OBJECTS:${copy}>"
        DEPENDS ${copy} "$<TARGET_OBJECTS:${copy}>"
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Archiving native copy ${file}")
      set(items "${file}" ${link_items})
      set(deps "${file}" ${link_deps})
    elseif(type MATCHES "^(SHARED_LIBRARY|MODULE_LIBRARY)$")
      _gcpp_native_lib_file(${r} ${triple} SHARED file)
      _gcpp_native_link("${file}" ${triple}
        "$<TARGET_OBJECTS:${copy}>;${link_items}"
        "${copy};$<TARGET_OBJECTS:${copy}>;${link_deps}" "")
      set(items "${file}")
      set(deps "${file}")
    else()
      set(items ${link_items})
      set(deps ${link_deps})
    endif()
    set_property(TARGET ${r} PROPERTY GCPP_NATIVE_COPY_ITEMS "${items}")
    set_property(TARGET ${r} PROPERTY GCPP_NATIVE_COPY_DEPS "${deps}")
  endif()
  get_target_property(items ${r} GCPP_NATIVE_COPY_ITEMS)
  get_target_property(deps ${r} GCPP_NATIVE_COPY_DEPS)
  set(${items_out} "${items}" PARENT_SCOPE)
  set(${deps_out} "${deps}" PARENT_SCOPE)
endfunction()

# The inputs of a native link in a cross build, from link items <links>:
# objects of the third compiles, native libraries of the twins, native copies
# of the project's targets, imported libraries as they are (built for the
# native machine), anything else verbatim.
function(_gcpp_native_inputs links triple items_out deps_out)
  set(items)
  set(deps)
  foreach(i IN LISTS links)
    _gcpp_real_target("${i}" r)
    if(NOT r)
      if(NOT i MATCHES "^\\$<LINK_ONLY:")
        list(APPEND items "${i}")
      endif()
      continue()
    endif()
    get_target_property(type ${r} TYPE)
    get_target_property(imported ${r} IMPORTED)
    get_target_property(file ${r} GCPP_NATIVE_FILE)
    if(file)
      list(APPEND items "${file}")
      list(APPEND deps "${file}")
    elseif(r MATCHES "\\.gcpp-for-native$")
      if(NOT imported)
        list(APPEND items "$<TARGET_OBJECTS:${r}>")
        list(APPEND deps ${r} "$<TARGET_OBJECTS:${r}>")
      endif()
    elseif(r MATCHES "\\.gcpp-native$")
      get_target_property(v ${r} INTERFACE_LINK_LIBRARIES)
      if(v)
        _gcpp_native_inputs("${v}" ${triple} more more_deps)
        list(APPEND items ${more})
        list(APPEND deps ${more_deps})
      endif()
    elseif(imported)
      if(type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY)$")
        list(APPEND items "$<TARGET_LINKER_FILE:${r}>")
      elseif(type MATCHES "^(UNKNOWN_LIBRARY|MODULE_LIBRARY)$")
        list(APPEND items "$<TARGET_FILE:${r}>")
      endif()
      get_target_property(v ${r} INTERFACE_LINK_LIBRARIES)
      if(v)
        _gcpp_native_inputs("${v}" ${triple} more more_deps)
        list(APPEND items ${more})
        list(APPEND deps ${more_deps})
      endif()
    elseif(r STREQUAL "gcpp::gcpp" OR r STREQUAL "gcpp::gtl")
    else()
      _gcpp_native_copy(${r} ${triple} more more_deps)
      list(APPEND items ${more})
      list(APPEND deps ${more_deps})
    endif()
  endforeach()
  set(${items_out} "${items}" PARENT_SCOPE)
  set(${deps_out} "${deps}" PARENT_SCOPE)
endfunction()

# The version and machine of a twin kind, and its flags.
function(_gcpp_kind kind version_out machine_out flags_out)
  if(kind STREQUAL "native")
    set(${version_out} native PARENT_SCOPE)
    set(${machine_out} native PARENT_SCOPE)
    set(${flags_out} -fmodule-version=native -fnative-machine PARENT_SCOPE)
  elseif(kind STREQUAL "for-native")
    set(${version_out} target PARENT_SCOPE)
    set(${machine_out} native PARENT_SCOPE)
    set(${flags_out} -fnative-machine PARENT_SCOPE)
  else()
    set(${version_out} native PARENT_SCOPE)
    set(${machine_out} program PARENT_SCOPE)
    set(${flags_out} -fmodule-version=native PARENT_SCOPE)
  endif()
endfunction()

# The twins of one kind of every target that uses gcpp.
function(_gcpp_make_kind kind)
  get_property(users GLOBAL PROPERTY GCPP_USERS)
  _gcpp_kind(${kind} version machine flags)
  set(nm "${CMAKE_BINARY_DIR}/gcpp/native-modules")
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    set(twin "${t}.gcpp-${kind}")
    get_target_property(nt ${t} GCPP_NATIVE_TARGET)
    if(NOT nt)
      set(nt "")
    endif()
    _gcpp_cross("${nt}" cross triple)
    if(kind STREQUAL "native" AND NOT cross)
      add_library(${twin} SHARED)
    else()
      add_library(${twin} OBJECT)
    endif()
    if(kind STREQUAL "native" AND cross)
      _gcpp_native_lib_file(${twin} "${triple}" SHARED file)
      set_target_properties(${twin} PROPERTIES GCPP_NATIVE_FILE "${file}"
        GCPP_NATIVE_TRIPLE "${triple}")
    endif()
    _gcpp_sources(${t} sources sets)
    set(module_files)
    foreach(entry IN LISTS sets)
      string(REPLACE "|" ";" entry "${entry}")
      list(GET entry 0 set)
      get_target_property(files ${t} CXX_MODULE_SET_${set})
      get_target_property(dirs ${t} CXX_MODULE_DIRS_${set})
      set(abs_files)
      foreach(f IN LISTS files)
        cmake_path(NORMAL_PATH f)
        list(APPEND abs_files "${f}")
      endforeach()
      list(APPEND module_files ${abs_files})
      # The twins' module file sets are PUBLIC: the twin's modules are seen
      # by t (for -native-for-program), by t.gcpp-native (for -for-native) and
      # by the twins of the targets linking t.
      target_sources(${twin} PUBLIC FILE_SET ${set} TYPE CXX_MODULES
        BASE_DIRS ${dirs} FILES ${abs_files})
    endforeach()
    set(plain ${sources})
    if(module_files)
      list(REMOVE_ITEM plain ${module_files})
    endif()
    if(plain)
      target_sources(${twin} PRIVATE ${plain})
    endif()
    # t's options, its usage requirements included (not the native libraries
    # t loads), then the compile's own.
    set(extra -fgcpp-plan=${CMAKE_BINARY_DIR}/gcpp/plan)
    if(kind STREQUAL "native")
      list(APPEND extra -fnative-module-dir=${nm})
    endif()
    set_property(TARGET ${twin} PROPERTY COMPILE_OPTIONS
      "$<LIST:FILTER,$<TARGET_PROPERTY:${t},COMPILE_OPTIONS>,EXCLUDE,^(-fnative-(macro-lib|library-dir|module-dir)=|@)>"
      ${flags} ${extra})
    set_property(TARGET ${twin} PROPERTY COMPILE_DEFINITIONS
      "$<TARGET_PROPERTY:${t},COMPILE_DEFINITIONS>")
    set_property(TARGET ${twin} PROPERTY INCLUDE_DIRECTORIES
      "$<TARGET_PROPERTY:${t},INCLUDE_DIRECTORIES>")
    if(nt)
      set_property(TARGET ${twin} PROPERTY GCPP_NATIVE_TARGET "${nt}")
    endif()
    set_target_properties(${twin} PROPERTIES
      CXX_SCAN_FOR_MODULES ON
      CXX_EXTENSIONS OFF
      POSITION_INDEPENDENT_CODE ON
      EXPORT_COMPILE_COMMANDS OFF)
    target_compile_features(${twin} PRIVATE cxx_std_26)
    add_dependencies(${twin} gcpp-plan)
    if(kind STREQUAL "native" AND NOT cross)
      set_target_properties(${twin} PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native")
      target_link_options(${twin} PRIVATE -fnative-machine)
    endif()
  endforeach()
endfunction()

# Copies the native requirements recorded on <t> to <twin>.
function(_gcpp_apply_requirements t twin type)
  foreach(kind LINK_LIBRARIES LINK_OPTIONS COMPILE_OPTIONS COMPILE_DEFINITIONS
               INCLUDE_DIRECTORIES)
    get_target_property(v ${t} GCPP_NATIVE_INTERFACE_${kind})
    if(v)
      set_property(TARGET ${twin} APPEND PROPERTY INTERFACE_${kind} "${v}")
    endif()
    if(NOT type STREQUAL "INTERFACE_LIBRARY")
      get_target_property(v ${t} GCPP_NATIVE_${kind})
      if(v)
        set_property(TARGET ${twin} APPEND PROPERTY ${kind} "${v}")
      endif()
    endif()
  endforeach()
endfunction()

# The imported twin of the imported module target <x>: the same modules,
# compiled for the native machine (4.6, "Modules of imported targets").
function(_gcpp_imported_twin x out)
  set(twin "${x}.gcpp-for-native")
  if(NOT TARGET ${twin})
    add_library(${twin} INTERFACE IMPORTED GLOBAL)
    foreach(p IMPORTED_CONFIGURATIONS
              INTERFACE_LINK_LIBRARIES IMPORTED_CXX_MODULES_COMPILE_FEATURES
              IMPORTED_CXX_MODULES_COMPILE_DEFINITIONS
              IMPORTED_CXX_MODULES_INCLUDE_DIRECTORIES
              IMPORTED_CXX_MODULES_LINK_LIBRARIES)
      get_target_property(v ${x} ${p})
      if(v)
        set_property(TARGET ${twin} PROPERTY ${p} "${v}")
      endif()
    endforeach()
    get_target_property(sets ${x} INTERFACE_CXX_MODULE_SETS)
    foreach(set IN LISTS sets)
      get_target_property(files ${x} CXX_MODULE_SET_${set})
      get_target_property(dirs ${x} CXX_MODULE_DIRS_${set})
      target_sources(${twin} INTERFACE FILE_SET ${set} TYPE CXX_MODULES
        BASE_DIRS ${dirs} FILES ${files})
    endforeach()
    get_target_property(configs ${x} IMPORTED_CONFIGURATIONS)
    foreach(c IN LISTS configs)
      get_target_property(v ${x} IMPORTED_CXX_MODULES_${c})
      if(v)
        set_property(TARGET ${twin} PROPERTY IMPORTED_CXX_MODULES_${c} "${v}")
      endif()
    endforeach()
    get_target_property(o ${x} IMPORTED_CXX_MODULES_COMPILE_OPTIONS)
    if(NOT o)
      set(o "")
    endif()
    set_property(TARGET ${twin} PROPERTY IMPORTED_CXX_MODULES_COMPILE_OPTIONS
      ${o} -fnative-machine)
  endif()
  set(${out} "${twin}" PARENT_SCOPE)
endfunction()

# The shared native libraries <twin> needs, itself last (a library after
# those it needs).
function(_gcpp_native_closure twin out)
  set(order "${${out}}")
  if("${twin}" IN_LIST order)
    return()
  endif()
  foreach(p LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(v ${twin} ${p})
    foreach(i IN LISTS v)
      if(i MATCHES "\\.gcpp-native$" AND TARGET ${i})
        _gcpp_native_closure(${i} order)
      endif()
    endforeach()
  endforeach()
  get_target_property(type ${twin} TYPE)
  get_target_property(file ${twin} GCPP_NATIVE_FILE)
  if((type STREQUAL "SHARED_LIBRARY" OR file) AND NOT "${twin}" IN_LIST order)
    list(APPEND order ${twin})
  endif()
  set(${out} "${order}" PARENT_SCOPE)
endfunction()

function(_gcpp_make_twins)
  get_property(done GLOBAL PROPERTY GCPP_TWINS_MADE)
  if(done)
    return()
  endif()
  set_property(GLOBAL PROPERTY GCPP_TWINS_MADE 1)
  _gcpp_targets_in("${CMAKE_SOURCE_DIR}" all)
  set(users)
  set(carriers)
  foreach(t IN LISTS all)
    get_target_property(type ${t} TYPE)
    if(NOT type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY|INTERFACE_LIBRARY)$")
      continue()
    endif()
    _gcpp_uses(${t} uses)
    if(uses)
      list(APPEND users ${t})
    else()
      # A target that does not use gcpp but has native usage requirements
      # (target_native_*) gets an INTERFACE twin that carries them.
      foreach(kind LINK_LIBRARIES LINK_OPTIONS COMPILE_OPTIONS
                   COMPILE_DEFINITIONS INCLUDE_DIRECTORIES)
        get_target_property(v ${t} GCPP_NATIVE_INTERFACE_${kind})
        if(v AND NOT t IN_LIST carriers)
          list(APPEND carriers ${t})
        endif()
      endforeach()
    endif()
  endforeach()
  if(NOT users)
    return()
  endif()
  set_property(GLOBAL PROPERTY GCPP_USERS "${users}")

  # The plan step (4.6): one custom command on compile_commands.json. Every
  # plan entry a twin compile reads (and lists in its dependency file) is one
  # of its byproducts.
  set(g "${CMAKE_BINARY_DIR}/gcpp")
  set(entries)
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    _gcpp_sources(${t} sources sets)
    foreach(s IN LISTS sources)
      foreach(kind native for-native native-for-program)
        _gcpp_kind(${kind} version machine flags)
        _gcpp_plan_entry("${s}" ${version} ${machine} e)
        list(APPEND entries "${e}")
      endforeach()
    endforeach()
  endforeach()
  list(REMOVE_DUPLICATES entries)
  if(NOT CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS)
    message(FATAL_ERROR "gcpp: CMake found no clang-scan-deps beside the compiler")
  endif()
  add_custom_command(OUTPUT "${g}/plan.json"
    BYPRODUCTS ${entries}
    COMMAND "${CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS}" -format=gcpp-plan
            "-compilation-database=${CMAKE_BINARY_DIR}/compile_commands.json"
            -o "${g}/plan.json" "-gcpp-plan-dir=${g}/plan" -MF "${g}/plan.d"
            "-native-module-dir=${g}/native-modules"
    DEPENDS "${CMAKE_BINARY_DIR}/compile_commands.json"
    DEPFILE "${g}/plan.d"
    VERBATIM
    COMMENT "Planning the gcpp compiles")
  add_custom_target(gcpp-plan DEPENDS "${g}/plan.json")

  foreach(kind native for-native native-for-program)
    _gcpp_make_kind(${kind})
  endforeach()

  foreach(t IN LISTS carriers)
    add_library(${t}.gcpp-native INTERFACE)
    _gcpp_apply_requirements(${t} ${t}.gcpp-native INTERFACE_LIBRARY)
  endforeach()
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      add_library(${t}.gcpp-native INTERFACE)
    endif()
    _gcpp_apply_requirements(${t} ${t}.gcpp-native ${type})
  endforeach()
  set(twinned ${users} ${carriers})

  # The links of the twins.
  foreach(t IN LISTS twinned)
    get_target_property(type ${t} TYPE)
    set(props INTERFACE_LINK_LIBRARIES)
    if(NOT type STREQUAL "INTERFACE_LIBRARY" AND t IN_LIST users)
      list(APPEND props LINK_LIBRARIES)
    endif()
    foreach(p IN LISTS props)
      get_target_property(v ${t} ${p})
      foreach(i IN LISTS v)
        _gcpp_real_target("${i}" r)
        if(NOT r OR NOT r IN_LIST twinned)
          continue()
        endif()
        # The native library links the native libraries of what t links;
        # the third compiles see their modules too.
        set_property(TARGET ${t}.gcpp-native APPEND PROPERTY ${p} "${r}.gcpp-native")
        if(t IN_LIST users AND NOT type STREQUAL "INTERFACE_LIBRARY")
          set_property(TARGET ${t}.gcpp-for-native APPEND PROPERTY LINK_LIBRARIES
            "${r}.gcpp-native")
          if(TARGET ${r}.gcpp-native-for-program)
            set_property(TARGET ${t}.gcpp-native-for-program APPEND PROPERTY
              LINK_LIBRARIES "${r}.gcpp-native-for-program")
          endif()
        endif()
      endforeach()
    endforeach()
  endforeach()

  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    # The second and third compiles go into the native library; the fourth
    # into t. Their module files are seen across: PUBLIC.
    set_property(TARGET ${t}.gcpp-native APPEND PROPERTY LINK_LIBRARIES
      ${t}.gcpp-for-native)
    set_property(TARGET ${t}.gcpp-native APPEND PROPERTY INTERFACE_LINK_LIBRARIES
      ${t}.gcpp-for-native)
    set_property(TARGET ${t} APPEND PROPERTY LINK_LIBRARIES
      ${t}.gcpp-native-for-program)
    if(NOT type STREQUAL "EXECUTABLE")
      set_property(TARGET ${t} APPEND PROPERTY INTERFACE_LINK_LIBRARIES
        ${t}.gcpp-native-for-program)
    endif()
    # The fourth compiles see the modules of what t links.
    get_target_property(v ${t} LINK_LIBRARIES)
    foreach(i IN LISTS v)
      if(NOT i STREQUAL "${t}.gcpp-native-for-program")
        set_property(TARGET ${t}.gcpp-native-for-program APPEND PROPERTY
          LINK_LIBRARIES "${i}")
      endif()
    endforeach()
    # Imported modules: compiled for the native machine through a twin.
    _gcpp_imported_modules(${t} imported)
    foreach(x IN LISTS imported)
      _gcpp_imported_twin(${x} xt)
      set_property(TARGET ${t}.gcpp-native APPEND PROPERTY LINK_LIBRARIES ${xt})
      set_property(TARGET ${t}.gcpp-for-native APPEND PROPERTY LINK_LIBRARIES ${xt})
    endforeach()
  endforeach()

  # Cross builds: the link step of each native library.
  foreach(t IN LISTS users)
    if(NOT TARGET ${t}.gcpp-native)
      continue()
    endif()
    get_target_property(file ${t}.gcpp-native GCPP_NATIVE_FILE)
    if(NOT file)
      continue()
    endif()
    get_target_property(triple ${t}.gcpp-native GCPP_NATIVE_TRIPLE)
    get_target_property(nt ${t} GCPP_NATIVE_TARGET)
    if(NOT nt)
      set(nt "")
    endif()
    get_target_property(links ${t}.gcpp-native LINK_LIBRARIES)
    if(NOT links)
      set(links "")
    endif()
    set(objs "$<TARGET_OBJECTS:${t}.gcpp-native>")
    _gcpp_native_inputs("${links}" "${triple}" inputs deps)
    # Objects first, then the libraries that resolve them.
    set(items)
    set(libs)
    foreach(i IN LISTS inputs)
      if(i MATCHES "^\\$<TARGET_OBJECTS:")
        list(APPEND items "${i}")
      else()
        list(APPEND libs "${i}")
      endif()
    endforeach()
    list(APPEND items ${libs})
    _gcpp_native_link("${file}" "${triple}"
      "${objs};${items};$<TARGET_PROPERTY:${t}.gcpp-native,LINK_OPTIONS>"
      "${t}.gcpp-native;${objs};${deps}" "${nt}")
    # A custom command's output is built through a target that owns it.
    add_custom_target(${t}.gcpp-native-link DEPENDS "${file}")
    add_dependencies(${t} ${t}.gcpp-native-link)
  endforeach()

  # t and its fourth compiles load the native libraries (t's and its
  # dependencies'), find their module files in the native module directory,
  # and are ordered after them: with Ninja a target dependency orders only
  # the link, so a file of the target's own, made after the libraries, orders
  # its compiles.
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    set(order "")
    _gcpp_native_closure(${t}.gcpp-native order)
    set(stamp "${g}/stamps/${t}.native-built")
    set(load)
    set(order_files)
    set(cross_dirs)
    foreach(l IN LISTS order)
      get_target_property(file ${l} GCPP_NATIVE_FILE)
      if(file)
        list(APPEND load "-fnative-macro-lib=${file}")
        list(APPEND order_files "${file}")
        get_target_property(triple ${l} GCPP_NATIVE_TRIPLE)
        if(triple MATCHES "windows|mingw|cygwin" AND NOT cross_dirs)
          set(cross_dirs "-fnative-library-dir=${g}/native")
        endif()
      else()
        list(APPEND load "-fnative-macro-lib=$<TARGET_FILE:${l}>")
        list(APPEND order_files ${l})
      endif()
    endforeach()
    list(APPEND load ${cross_dirs})
    add_custom_command(OUTPUT "${stamp}"
      COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
      DEPENDS ${order_files}
      COMMENT "")
    get_target_property(ntype ${t}.gcpp-native TYPE)
    set(dll_dirs)
    if(ntype STREQUAL "SHARED_LIBRARY")
      set(dll_dirs "$<$<BOOL:$<TARGET_RUNTIME_DLL_DIRS:${t}.gcpp-native>>:-fnative-library-dir=$<JOIN:$<TARGET_RUNTIME_DLL_DIRS:${t}.gcpp-native>,$<SEMICOLON>-fnative-library-dir=>>")
    endif()
    list(APPEND load "-fnative-module-dir=${g}/native-modules" ${dll_dirs})
    foreach(x ${t} ${t}.gcpp-native-for-program)
      target_sources(${x} PRIVATE "${stamp}")
      target_compile_options(${x} PRIVATE ${load})
    endforeach()
  endforeach()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gcpp_make_twins)
