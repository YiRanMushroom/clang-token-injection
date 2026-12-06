# clang-native-helper: runs native compile-time code in a process of its own
# (-fnative-calls=isolated); found next to clang and clangd.
set(LLVM_LINK_COMPONENTS
  Support
  )

add_clang_tool(clang-native-helper
  ClangNativeHelper.cpp
  )
