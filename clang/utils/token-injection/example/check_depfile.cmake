# cmake -DDEPFILE=<file> -DNEEDLE=<text> -P check_depfile.cmake
# Fails unless the dependency file names NEEDLE.
file(READ "${DEPFILE}" deps)
string(FIND "${deps}" "${NEEDLE}" at)
if(at EQUAL -1)
  message(FATAL_ERROR "${DEPFILE} does not name ${NEEDLE}:\n${deps}")
endif()
