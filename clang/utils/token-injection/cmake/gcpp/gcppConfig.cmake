# Generative C++ (gcpp): the CMake package. find_package(gcpp REQUIRED) provides
#
#   gcpp::gcpp                an INTERFACE target with the options of the
#                             language extensions; link it to every target
#                             that uses them
#   target_native_link_libraries(), target_native_link_options(),
#   target_native_compile_options(), target_native_compile_definitions(),
#   target_native_include_directories()
#                             usage requirements of the native build only
#                             (recon/spec/behavior.md 4.1)
#
# It is found as <package>/lib/cmake/gcpp: with the package's bin directory on
# the PATH, CMAKE_PREFIX_PATH=<package> or gcpp_DIR=<package>/lib/cmake/gcpp.
#
# Native code is the native versions of the program's modules (4.5). Each
# target T that uses gcpp gets a twin, T.gcpp-native, made at the end of the
# configuration: the native build of T. It has T's sources and options and is
# compiled for the native target; the dependency scanner tells each of its
# compiles which versions are needed (a unit nobody needs natively is compiled
# empty). It links what target_native_link_libraries names and the twins of
# the targets T links; T's other link libraries are not native code. The
# twin of a library is a shared library, loaded by the compiler when T is
# compiled; the twin of an INTERFACE library is an INTERFACE library, so
# native usage requirements propagate as any usage requirements do.
#
# A target whose GCPP_NATIVE_TARGET is set has a native target of its own: one
# build tree has one toolchain, so the twins are built by a sub-build of the
# same project for that target (ExternalProject, gcpp/host-<target>,
# GCPP_NATIVE_ONLY=ON, the same compiler with CMAKE_CXX_COMPILER_TARGET; more
# arguments in GCPP_NATIVE_CMAKE_ARGS). The sub-build builds only the twins and
# writes, for each target, the options that load them (a response file).

include_guard(GLOBAL)

# The target of native builds (-fnative-target=), per target, initialized from
# the variable of the same name, so a toolchain file can set it.
define_property(TARGET PROPERTY GCPP_NATIVE_TARGET
  INITIALIZE_FROM_VARIABLE GCPP_NATIVE_TARGET
  BRIEF_DOCS "The target of native builds (-fnative-target=)")

# The scanner reads the compile commands of every source of the project to
# know which versions each unit is needed in (-fgcpp-scan-sources).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# A unit's one compile command produces every version the scanner gives it,
# so its module map lists several modules: CMake's gcc format can say that
# (its clang format cannot).
set(CMAKE_CXX_MODULE_MAP_FORMAT gcc)
set(CMAKE_CXX_MODULE_MAP_FLAG "-fgcpp-module-map=<MODULE_MAP_FILE>")

set(_gcpp_main "${CMAKE_BINARY_DIR}")
if(GCPP_NATIVE_ONLY AND GCPP_MAIN_BINARY_DIR)
  # The sub-build of the native target: it reads the main build's compile
  # commands and shares its module files.
  set(_gcpp_main "${GCPP_MAIN_BINARY_DIR}")
endif()
set_property(GLOBAL PROPERTY GCPP_PACKAGE_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(GCPP_COMPILE_OPTIONS -std=c++26 -freflection -ftoken-injection -fdecorators)
set(_gcpp_nt "$<TARGET_PROPERTY:GCPP_NATIVE_TARGET>")
list(APPEND GCPP_COMPILE_OPTIONS
  "$<$<BOOL:${_gcpp_nt}>:-fnative-target=${_gcpp_nt}>"
  "-fgcpp-scan-sources=${_gcpp_main}/compile_commands.json"
  "-fgcpp-bmi-dir=${_gcpp_main}/gcpp/bmi")
unset(_gcpp_nt)
unset(_gcpp_main)
if(NOT TARGET gcpp::gcpp)
  add_library(gcpp::gcpp INTERFACE IMPORTED GLOBAL)
  set_target_properties(gcpp::gcpp PROPERTIES
    INTERFACE_COMPILE_OPTIONS "${GCPP_COMPILE_OPTIONS}"
    INTERFACE_COMPILE_FEATURES cxx_std_26)
endif()

# target_native_<kind>(<target> <PRIVATE|PUBLIC|INTERFACE> <item>... ...):
# recorded on <target>, applied to its twin with the same visibility.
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

# The link items of <t> (both link properties), aliases resolved.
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
  if(GCPP_NATIVE_ONLY)
    foreach(t IN LISTS all)
      get_target_property(imported ${t} IMPORTED)
      if(NOT imported)
        set_property(TARGET ${t} PROPERTY EXCLUDE_FROM_ALL ON)
      endif()
    endforeach()
  endif()
  foreach(t IN LISTS carriers)
    add_library(${t}.gcpp-native INTERFACE)
    _gcpp_apply_requirements(${t} ${t}.gcpp-native INTERFACE_LIBRARY)
  endforeach()
  set(twinned ${users} ${carriers})

  foreach(t IN LISTS users)
    set(twin "${t}.gcpp-native")
    get_target_property(type ${t} TYPE)
    get_target_property(src ${t} SOURCE_DIR)
    if(type STREQUAL "INTERFACE_LIBRARY")
      add_library(${twin} INTERFACE)
    else()
      add_library(${twin} SHARED)
      # The sources of <t>: plain sources and module file sets.
      get_target_property(sources ${t} SOURCES)
      set(abs)
      foreach(s IN LISTS sources)
        if(NOT s MATCHES "^\\$<" AND NOT IS_ABSOLUTE "${s}")
          set(s "${src}/${s}")
        endif()
        list(APPEND abs "${s}")
      endforeach()
      if(abs)
        target_sources(${twin} PRIVATE ${abs})
      endif()
      # Each module file set with its visibility: the native version of a
      # PUBLIC module is imported by the native builds of the targets that
      # link <t> (their twins link this one).
      get_target_property(sets ${t} CXX_MODULE_SETS)
      get_target_property(isets ${t} INTERFACE_CXX_MODULE_SETS)
      if(NOT sets)
        set(sets "")
      endif()
      if(NOT isets)
        set(isets "")
      endif()
      set(all_sets ${sets} ${isets})
      list(REMOVE_DUPLICATES all_sets)
      foreach(set IN LISTS all_sets)
        if(set IN_LIST sets AND set IN_LIST isets)
          set(vis PUBLIC)
        elseif(set IN_LIST sets)
          set(vis PRIVATE)
        else()
          set(vis INTERFACE)
        endif()
        get_target_property(files ${t} CXX_MODULE_SET_${set})
        get_target_property(dirs ${t} CXX_MODULE_DIRS_${set})
        target_sources(${twin} ${vis} FILE_SET ${set} TYPE CXX_MODULES
          BASE_DIRS ${dirs} FILES ${files})
      endforeach()
      # <t>'s options, its usage requirements included (not the native code
      # <t> loads: that is this twin), then the native build's own.
      set_property(TARGET ${twin} PROPERTY COMPILE_OPTIONS
        "$<LIST:FILTER,$<TARGET_PROPERTY:${t},COMPILE_OPTIONS>,EXCLUDE,^(-fnative-(macro-lib|library-dir)=|@)>"
        -fgcpp-native-twin)
      set_property(TARGET ${twin} PROPERTY COMPILE_DEFINITIONS
        "$<TARGET_PROPERTY:${t},COMPILE_DEFINITIONS>")
      set_property(TARGET ${twin} PROPERTY INCLUDE_DIRECTORIES
        "$<TARGET_PROPERTY:${t},INCLUDE_DIRECTORIES>")
      get_target_property(nt ${t} GCPP_NATIVE_TARGET)
      if(nt)
        set_property(TARGET ${twin} PROPERTY GCPP_NATIVE_TARGET "${nt}")
      endif()
      set_target_properties(${twin} PROPERTIES
        CXX_SCAN_FOR_MODULES ON
        CXX_EXTENSIONS OFF
        POSITION_INDEPENDENT_CODE ON
        WINDOWS_EXPORT_ALL_SYMBOLS ON
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gcpp/native")
      target_compile_features(${twin} PRIVATE cxx_std_26)
    endif()
    _gcpp_apply_requirements(${t} ${twin} ${type})
  endforeach()

  # The twins link the twins of what their targets link.
  foreach(t IN LISTS twinned)
    set(twin "${t}.gcpp-native")
    get_target_property(type ${t} TYPE)
    set(props INTERFACE_LINK_LIBRARIES)
    if(NOT type STREQUAL "INTERFACE_LIBRARY" AND t IN_LIST users)
      list(APPEND props LINK_LIBRARIES)
    endif()
    foreach(p IN LISTS props)
      get_target_property(v ${t} ${p})
      foreach(i IN LISTS v)
        _gcpp_real_target("${i}" r)
        if(r AND r IN_LIST twinned)
          set_property(TARGET ${twin} APPEND PROPERTY ${p} "${r}.gcpp-native")
        endif()
      endforeach()
    endforeach()
  endforeach()

  # A target that compiles program code loads its twin and the twins its twin
  # links (dependencies first); other libraries they need are found by the
  # system loader (-fnative-library-dir= on Windows).
  foreach(t IN LISTS users)
    get_target_property(type ${t} TYPE)
    if(type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    set(twin "${t}.gcpp-native")
    set(order "")
    _gcpp_twin_closure(${twin} order)
    get_target_property(nt ${t} GCPP_NATIVE_TARGET)
    if(GCPP_NATIVE_ONLY)
      # The sub-build: the options that load <t>'s twins, for the main build.
      set(args "")
      foreach(l IN LISTS order)
        string(APPEND args "\"-fnative-macro-lib=$<TARGET_FILE:${l}>\"\n")
      endforeach()
      string(APPEND args
        "$<$<BOOL:$<TARGET_RUNTIME_DLL_DIRS:${twin}>>:\"-fnative-library-dir=$<JOIN:$<TARGET_RUNTIME_DLL_DIRS:${twin}>,\"\n\"-fnative-library-dir=>\"\n>")
      file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/gcpp/load/$<CONFIG>/${t}.rsp"
        CONTENT "${args}")
      continue()
    elseif(nt)
      # A native target of its own: the twins are built by its sub-build.
      set_property(TARGET ${twin} PROPERTY EXCLUDE_FROM_ALL ON)
      _gcpp_host_build("${nt}" ep dir)
      set(stamp "${CMAKE_BINARY_DIR}/gcpp/stamps/${t}.native-built")
      add_custom_command(OUTPUT "${stamp}"
        COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
        DEPENDS ${ep}
        COMMENT "")
      target_sources(${t} PRIVATE "${stamp}")
      target_compile_options(${t} PRIVATE "@${dir}/gcpp/load/$<CONFIG>/${t}.rsp")
      continue()
    endif()
    add_dependencies(${t} ${twin})
    # The compiles of <t> load the native libraries: with Ninja, a target
    # dependency orders only the link, so a file of <t>'s own, made after the
    # libraries, orders the compiles.
    if(order)
      set(stamp "${CMAKE_BINARY_DIR}/gcpp/stamps/${t}.native-built")
      add_custom_command(OUTPUT "${stamp}"
        COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
        DEPENDS ${order}
        COMMENT "")
      target_sources(${t} PRIVATE "${stamp}")
    endif()
    foreach(l IN LISTS order)
      target_compile_options(${t} PRIVATE "-fnative-macro-lib=$<TARGET_FILE:${l}>")
    endforeach()
    target_compile_options(${t} PRIVATE
      "$<$<BOOL:$<TARGET_RUNTIME_DLL_DIRS:${twin}>>:-fnative-library-dir=$<JOIN:$<TARGET_RUNTIME_DLL_DIRS:${twin}>,$<SEMICOLON>-fnative-library-dir=>>")
  endforeach()
endfunction()

# The sub-build of the main build for the native target <nt>: <ep> its
# target, <dir> its binary directory.
function(_gcpp_host_build nt ep_out dir_out)
  string(MAKE_C_IDENTIFIER "${nt}" id)
  set(ep "gcpp_native_${id}")
  set(dir "${CMAKE_BINARY_DIR}/gcpp/host-${id}")
  if(NOT TARGET ${ep})
    get_property(pkg GLOBAL PROPERTY GCPP_PACKAGE_DIR)
    set(args
      -DGCPP_NATIVE_ONLY=ON
      "-DGCPP_MAIN_BINARY_DIR=${CMAKE_BINARY_DIR}"
      "-Dgcpp_DIR=${pkg}"
      "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
      "-DCMAKE_CXX_COMPILER_TARGET=${nt}"
      "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
    get_property(langs GLOBAL PROPERTY ENABLED_LANGUAGES)
    if("C" IN_LIST langs)
      list(APPEND args "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
                       "-DCMAKE_C_COMPILER_TARGET=${nt}")
    endif()
    if(CMAKE_GENERATOR MATCHES "Ninja")
      # Run only when a file the sub-build depends on changed: the script
      # lists them in a depfile, so a build with no change does nothing.
      set(stamp "${dir}/gcpp-host.stamp")
      set(all ${args} ${GCPP_NATIVE_CMAKE_ARGS})
      string(REPLACE ";" "$<SEMICOLON>" all "${all}")
      add_custom_command(OUTPUT "${stamp}"
        COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_SOURCE_DIR}" "-DBINARY=${dir}"
                "-DGENERATOR=${CMAKE_GENERATOR}" "-DMAKE=${CMAKE_MAKE_PROGRAM}"
                "-DCONFIG=$<CONFIG>" "-DARGS=${all}" "-DSTAMP=${stamp}"
                "-DDEPFILE=${dir}/gcpp-host.d" -P "${pkg}/gcppHostBuild.cmake"
        DEPFILE "${dir}/gcpp-host.d"
        USES_TERMINAL
        VERBATIM
        COMMENT "Building the native code for ${nt}")
      add_custom_target(${ep} DEPENDS "${stamp}")
    else()
      include(ExternalProject)
      ExternalProject_Add(${ep}
        SOURCE_DIR "${CMAKE_SOURCE_DIR}"
        BINARY_DIR "${dir}"
        CMAKE_GENERATOR "${CMAKE_GENERATOR}"
        CMAKE_ARGS ${args} ${GCPP_NATIVE_CMAKE_ARGS}
        BUILD_ALWAYS ON
        INSTALL_COMMAND ""
        USES_TERMINAL_BUILD ON)
    endif()
  endif()
  set(${ep_out} "${ep}" PARENT_SCOPE)
  set(${dir_out} "${dir}" PARENT_SCOPE)
endfunction()

# The shared twins <twin> needs, itself last (a library after those it needs).
function(_gcpp_twin_closure twin out)
  set(order "${${out}}")
  if("${twin}" IN_LIST order)
    return()
  endif()
  foreach(p LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(v ${twin} ${p})
    foreach(i IN LISTS v)
      if(i MATCHES "\\.gcpp-native$" AND TARGET ${i})
        _gcpp_twin_closure(${i} order)
      endif()
    endforeach()
  endforeach()
  get_target_property(type ${twin} TYPE)
  if(type STREQUAL "SHARED_LIBRARY" AND NOT "${twin}" IN_LIST order)
    list(APPEND order ${twin})
  endif()
  set(${out} "${order}" PARENT_SCOPE)
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gcpp_make_twins)
