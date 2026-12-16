# Increments the last number of kVersion in VERSION_FILE on every build,
# e.g. 0.0.38 -> 0.0.39 -> 0.0.40. The other numbers are left unchanged.
#
# Run in script mode at build time:
#   cmake -DVERSION_FILE=<path> -P IncrementVersion.cmake

if(NOT DEFINED VERSION_FILE)
    message(FATAL_ERROR "VERSION_FILE is not set.")
endif()

file(READ "${VERSION_FILE}" content)

set(pattern "kVersion = \"([0-9]+)\\.([0-9]+)\\.([0-9]+)\";")
if(NOT "${content}" MATCHES "${pattern}")
    message(FATAL_ERROR "${VERSION_FILE} must contain kVersion = \"N.N.N\";")
endif()

set(major "${CMAKE_MATCH_1}")
set(minor "${CMAKE_MATCH_2}")
set(patch "${CMAKE_MATCH_3}")
math(EXPR patch "${patch} + 1")

set(new_version "${major}.${minor}.${patch}")
string(REGEX REPLACE "${pattern}" "kVersion = \"${new_version}\";" content "${content}")
file(WRITE "${VERSION_FILE}" "${content}")
message(STATUS "Version: ${new_version}")
