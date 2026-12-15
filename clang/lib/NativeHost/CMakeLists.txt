# The host table every clang executable exports (clang/Sema/NativeHost.h):
# an object library, added to each one by add_clang_executable.
add_library(clangNativeHost OBJECT NativeHost.cpp)
