# clang-native-helper: runs native compile-time code in a process of its own
# (-fnative-calls=isolated); found next to clang and clangd.
set(LLVM_LINK_COMPONENTS
  Support
  )

# NativeQuiet.cpp has no dependencies: compiled in, not clangSema linked.
add_clang_tool(clang-native-helper
  ClangNativeHelper.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../../lib/Sema/NativeQuiet.cpp
  )
