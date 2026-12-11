set(LLVM_LINK_COMPONENTS
  Option
  Support
  TargetParser
  )

# The builds of native compile-time code for Sema (NativeUnitBuilder): above
# Sema, since they use the driver.
add_clang_library(clangNativeBuild
  DriverNativeUnitBuilder.cpp

  LINK_LIBS
  clangBasic
  clangDriver
  clangFrontend
  clangSema
  )
