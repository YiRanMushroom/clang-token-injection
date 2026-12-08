# gcpp: the native project's side of native compile-time code
# (recon/spec/behavior.md 4.1, "Build systems"); included by gcppConfig.cmake.
#
#   native_library(<target>)
#     <target>, a SHARED library whose modules are given with
#     target_sources(... FILE_SET CXX_MODULES ...), is native code for the
#     compiler. It and the module libraries it uses are compiled with
#     gcpp::gcpp and without GNU extensions (-std=c++26), as the compiler
#     needs to read their module files.
#
# The program's project builds the native project with add_native_project()
# (gcppNativeProject.cmake), which installs it into its own build
# directory: for each native library <t>,
#   <prefix>/<t>/        the shared libraries of <t> and of those it uses
#   <prefix>/<t>/bmi/    the module files of <t> and of the module
#                        libraries it uses (a static one is linked into <t>
#                        whole)
#   <prefix>/<t>.rsp     the -fnative-module-file= and -fnative-macro-lib=
#                        options for a compile that uses <t>
#   <prefix>/native.stamp  changes whenever any of that changes

include_guard(GLOBAL)

function(native_library t)
  if(NOT TARGET ${t})
    message(FATAL_ERROR "native_library(${t}): no such target")
  endif()
  get_target_property(type ${t} TYPE)
  if(NOT type STREQUAL "SHARED_LIBRARY")
    message(FATAL_ERROR "native_library(${t}): not a SHARED library")
  endif()
  set_property(GLOBAL APPEND PROPERTY GCPP_NATIVE_LIBRARIES ${t})
  # Once the whole project is read: what the libraries use is known then.
  cmake_language(EVAL CODE "
    cmake_language(DEFER DIRECTORY [[${CMAKE_SOURCE_DIR}]] ID gcpp_native_finish
                   CALL _gcpp_native_finish)")
endfunction()

# The SHARED libraries <t> uses (directly or not), those first, then <t>:
# the order in which they are loaded.
function(_gcpp_native_closure t out)
  set(seen ${${out}})
  if(t IN_LIST seen)
    return()
  endif()
  list(APPEND seen ${t})
  set(${out} ${seen})
  get_target_property(aliased ${t} ALIASED_TARGET)
  if(aliased)
    set(t ${aliased})
  endif()
  set(deps)
  foreach(p LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(v ${t} ${p})
    if(v)
      list(APPEND deps ${v})
    endif()
  endforeach()
  foreach(d IN LISTS deps)
    if(TARGET ${d})
      _gcpp_native_closure(${d} ${out})
    endif()
  endforeach()
  list(APPEND ${out}_order ${t})
  set(${out} ${${out}} PARENT_SCOPE)
  set(${out}_order ${${out}_order} PARENT_SCOPE)
endfunction()

function(_gcpp_native_finish)
  get_property(done GLOBAL PROPERTY GCPP_NATIVE_FINISHED)
  if(done)
    return()
  endif()
  set_property(GLOBAL PROPERTY GCPP_NATIVE_FINISHED 1)
  get_property(natives GLOBAL PROPERTY GCPP_NATIVE_LIBRARIES)
  list(REMOVE_DUPLICATES natives)
  foreach(t IN LISTS natives)
    set(c)
    set(c_order)
    _gcpp_native_closure(${t} c)
    set(installed)   # built here: installed next to <t>
    set(libs)        # -fnative-macro-lib= values, in load order
    foreach(d IN LISTS c_order)
      get_target_property(type ${d} TYPE)
      get_target_property(imported ${d} IMPORTED)
      get_target_property(modules ${d} CXX_MODULE_SETS)
      if(modules AND NOT imported)
        target_link_libraries(${d} PRIVATE gcpp::gcpp)
        target_compile_features(${d} PUBLIC cxx_std_26)
        set_property(TARGET ${d} PROPERTY CXX_EXTENSIONS OFF)
      endif()
      if(type STREQUAL "STATIC_LIBRARY" AND modules AND NOT imported)
        # A static module library: its module files are installed like the
        # others', and all of its code is linked into <t>, since the compiler
        # may call any of its native functions, used by <t> or not.
        set_property(TARGET ${d} PROPERTY POSITION_INDEPENDENT_CODE ON)
        if(NOT d STREQUAL t)
          target_sources(${t} PRIVATE $<TARGET_OBJECTS:${d}>)
        endif()
        list(APPEND installed ${d})
        continue()
      endif()
      if(NOT type STREQUAL "SHARED_LIBRARY")
        continue()
      endif()
      if(imported)
        list(APPEND libs "$<TARGET_FILE:${d}>")
      else()
        list(APPEND installed ${d})
        # For the MSVC target: a DLL exports only what it declares.
        set_property(TARGET ${d} PROPERTY WINDOWS_EXPORT_ALL_SYMBOLS ON)
        list(APPEND libs "\${prefix}/${t}/$<TARGET_FILE_NAME:${d}>")
      endif()
    endforeach()
    # Module files only of what <t> uses now.
    install(CODE "file(REMOVE_RECURSE \"\${CMAKE_INSTALL_PREFIX}/${t}/bmi\")")
    install(TARGETS ${installed}
            RUNTIME DESTINATION ${t} LIBRARY DESTINATION ${t}
            ARCHIVE DESTINATION ${t}/lib
            FILE_SET CXX_MODULES DESTINATION ${t}/src
            CXX_MODULES_BMI DESTINATION ${t}/bmi)
    # The response file, from the module files as installed.
    list(JOIN libs "|" libs)
    install(CODE "
      set(prefix \"\${CMAKE_INSTALL_PREFIX}\")
      file(GLOB pcms \"\${prefix}/${t}/bmi/*.pcm\")
      list(SORT pcms)
      set(text \"\")
      foreach(p IN LISTS pcms)
        string(APPEND text \"\\\"-fnative-module-file=\${p}\\\"\\n\")
      endforeach()
      string(REPLACE \"|\" \";\" libs \"${libs}\")
      foreach(l IN LISTS libs)
        string(APPEND text \"\\\"-fnative-macro-lib=\${l}\\\"\\n\")
      endforeach()
      set(rsp \"\${prefix}/${t}.rsp\")
      set(old \"\")
      if(EXISTS \"\${rsp}\")
        file(READ \"\${rsp}\" old)
      endif()
      if(NOT old STREQUAL text)
        file(WRITE \"\${rsp}\" \"\${text}\")
      endif()")
  endforeach()
  # Last: the stamp, rewritten only when something installed changed, so the
  # program's compiles that use the native code are redone exactly then.
  install(CODE "set(natives [[${natives}]])")
  install(CODE [[
    set(prefix "${CMAKE_INSTALL_PREFIX}")
    set(files)
    foreach(t IN LISTS natives)
      file(GLOB_RECURSE f "${prefix}/${t}/*")
      list(APPEND files ${f} "${prefix}/${t}.rsp")
    endforeach()
    list(SORT files)
    set(text "")
    foreach(f IN LISTS files)
      file(SHA256 "${f}" h)
      string(APPEND text "${h} ${f}\n")
    endforeach()
    string(SHA256 text "${text}")
    set(old "")
    if(EXISTS "${prefix}/native.stamp")
      file(READ "${prefix}/native.stamp" old)
    endif()
    if(NOT old STREQUAL text)
      file(WRITE "${prefix}/native.stamp" "${text}")
    endif()]])
endfunction()
