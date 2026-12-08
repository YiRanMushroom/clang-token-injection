# Generative C++ (gcpp): the CMake package. find_package(gcpp REQUIRED) provides
#
#   gcpp::gcpp                an INTERFACE target with the options of the
#                             language extensions; link it to every target
#                             that uses them
#   add_native_project(), target_native_libraries()   in the program's project
#                             (gcppNativeProject.cmake)
#   native_library()          in a native project (gcppNativeLibrary.cmake)
#
# It is found as <package>/lib/cmake/gcpp: with the package's bin directory on
# the PATH, CMAKE_PREFIX_PATH=<package> or gcpp_DIR=<package>/lib/cmake/gcpp.

include_guard(GLOBAL)

# Options of the native builds (recon/spec/behavior.md 4.5), per target:
#   GCPP_NATIVE_TARGET    -fnative-target=<value>
#   GCPP_NATIVE_OPTIONS   a list; each item becomes -Xnative <item>
# Both are initialized from the variables of the same name when a target is
# created, so a toolchain file can set them.
define_property(TARGET PROPERTY GCPP_NATIVE_TARGET
  INITIALIZE_FROM_VARIABLE GCPP_NATIVE_TARGET
  BRIEF_DOCS "The target of native builds (-fnative-target=)")
define_property(TARGET PROPERTY GCPP_NATIVE_OPTIONS
  INITIALIZE_FROM_VARIABLE GCPP_NATIVE_OPTIONS
  BRIEF_DOCS "Arguments of native builds (-Xnative <item> each)")

set(GCPP_COMPILE_OPTIONS -std=c++26 -freflection -ftoken-injection -fdecorators)
set(_gcpp_nt "$<TARGET_PROPERTY:GCPP_NATIVE_TARGET>")
set(_gcpp_no "$<TARGET_PROPERTY:GCPP_NATIVE_OPTIONS>")
# SHELL: keeps each "-Xnative <item>" pair whole (no de-duplication of the
# repeated -Xnative); the item is quoted, so it may contain spaces.
list(APPEND GCPP_COMPILE_OPTIONS
  "$<$<BOOL:${_gcpp_nt}>:-fnative-target=${_gcpp_nt}>"
  "$<$<BOOL:${_gcpp_no}>:SHELL:-Xnative \"$<JOIN:${_gcpp_no},\"$<SEMICOLON>SHELL:-Xnative \">\">")
unset(_gcpp_nt)
unset(_gcpp_no)
if(NOT TARGET gcpp::gcpp)
  add_library(gcpp::gcpp INTERFACE IMPORTED GLOBAL)
  set_target_properties(gcpp::gcpp PROPERTIES
    INTERFACE_COMPILE_OPTIONS "${GCPP_COMPILE_OPTIONS}")
endif()

# The module sources of the program (recon/spec/behavior.md 4.5): `native
# import m;` builds the native version of m from them. At the end of the
# configuration, each target that links gcpp::gcpp gets
# -fnative-module-sources=<a file listing the module sources of it and of the
# targets it links>.
function(_gcpp_targets_in dir out)
  get_property(t DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(d IN LISTS subdirs)
    _gcpp_targets_in("${d}" more)
    list(APPEND t ${more})
  endforeach()
  set(${out} "${t}" PARENT_SCOPE)
endfunction()

function(_gcpp_linked_targets tgt out)
  set(seen "${tgt}")
  set(todo "${tgt}")
  while(todo)
    list(POP_FRONT todo cur)
    get_target_property(type ${cur} TYPE)
    set(libs "")
    if(NOT type STREQUAL "INTERFACE_LIBRARY")
      get_target_property(l ${cur} LINK_LIBRARIES)
      if(l)
        list(APPEND libs ${l})
      endif()
    endif()
    get_target_property(l ${cur} INTERFACE_LINK_LIBRARIES)
    if(l)
      list(APPEND libs ${l})
    endif()
    foreach(lib IN LISTS libs)
      if(TARGET "${lib}" AND NOT lib IN_LIST seen)
        get_target_property(imported "${lib}" IMPORTED)
        if(NOT imported)
          list(APPEND seen "${lib}")
          list(APPEND todo "${lib}")
        endif()
      endif()
    endforeach()
  endwhile()
  set(${out} "${seen}" PARENT_SCOPE)
endfunction()

function(_gcpp_module_sources)
  _gcpp_targets_in("${CMAKE_SOURCE_DIR}" targets)
  foreach(t IN LISTS targets)
    get_target_property(type ${t} TYPE)
    if(NOT type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$")
      continue()
    endif()
    get_target_property(libs ${t} LINK_LIBRARIES)
    if(NOT libs OR NOT "gcpp::gcpp" IN_LIST libs)
      continue()
    endif()
    _gcpp_linked_targets(${t} owners)
    set(content "")
    foreach(o IN LISTS owners)
      get_target_property(sets ${o} CXX_MODULE_SETS)
      if(NOT sets)
        continue()
      endif()
      foreach(set IN LISTS sets)
        string(APPEND content "$<JOIN:$<PATH:ABSOLUTE_PATH,NORMALIZE,$<TARGET_PROPERTY:${o},CXX_MODULE_SET_${set}>,$<TARGET_PROPERTY:${o},SOURCE_DIR>>,
>
")
      endforeach()
    endforeach()
    if(content STREQUAL "")
      continue()
    endif()
    set(file "${CMAKE_BINARY_DIR}/gcpp/${t}-$<CONFIG>.module-sources")
    file(GENERATE OUTPUT "${file}" CONTENT "${content}")
    target_compile_options(${t} PRIVATE "-fnative-module-sources=${file}")
  endforeach()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gcpp_module_sources)

include("${CMAKE_CURRENT_LIST_DIR}/gcppNativeProject.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/gcppNativeLibrary.cmake")
