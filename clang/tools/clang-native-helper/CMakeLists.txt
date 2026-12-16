# clang-native-helper: runs native compile-time code in a process of its own
# (-fnative-calls=isolated); found next to clang and clangd.
set(LLVM_LINK_COMPONENTS
  Support
  )

# NativeCallState.cpp, NativeLoad.cpp and NativeQuiet.cpp need only Support: compiled in, not
# clangSema linked.
add_clang_tool(clang-native-helper
  ClangNativeHelper.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../../lib/Sema/NativeCallState.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../../lib/Sema/NativeLoad.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../../lib/Sema/NativeQuiet.cpp
  )
