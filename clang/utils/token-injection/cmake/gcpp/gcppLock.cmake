# gcppLock.cmake: runs the native step of the gcpp CMake package
# (recon/spec/behavior.md 18.3) holding the build directory's lock, which
# clangd takes too when it builds native code after a save
# (clang-tools-extra/clangd/NativeBuild.cpp): the two never write the build
# directory at once, each waits for the other.
#   cmake -DGCPP_LOCK=<dir>/build.lock -DGCPP_COMMAND=<command;args> -P gcppLock.cmake
file(LOCK "${GCPP_LOCK}" GUARD PROCESS)
execute_process(COMMAND ${GCPP_COMMAND} COMMAND_ERROR_IS_FATAL ANY)
