cmake_minimum_required(VERSION 3.31...4.3)

# Resolve the processor and plugin DLLs using the same toolchain as the build.
set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL objdump)
set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${COMPILER}/objdump.exe")
file(GLOB plugins "${BUNDLE}/*Network.dll")
set(search_dirs "${COMPILER}")
if(CUDA)
    list(APPEND search_dirs "${CUDA}" "${CUDA}/x64")
endif()
file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${BUNDLE}/song_processor.exe"
    LIBRARIES ${plugins}
    DIRECTORIES ${search_dirs}
    PRE_EXCLUDE_REGEXES "^(api|ext)-ms-" "^[Vv]ulkan-1[.]dll$"
    POST_EXCLUDE_REGEXES ".*[/\\\\][Ww][Ii][Nn][Dd][Oo][Ww][Ss][/\\\\].*"
    RESOLVED_DEPENDENCIES_VAR dependencies)
foreach(dependency IN LISTS dependencies)
    file(COPY "${dependency}" DESTINATION "${BUNDLE}")
endforeach()
