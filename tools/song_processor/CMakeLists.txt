cmake_minimum_required(VERSION 3.31)
project(BandHeroSongProcessor LANGUAGES C CXX)

option(SONG_PROCESSOR_ENABLE_CUDA "Build CudaNetwork and CUDA commands" OFF)
option(SONG_PROCESSOR_ENABLE_VULKAN "Build VulkanNetwork from src/VULKAN" OFF)

if(APPLE AND SONG_PROCESSOR_ENABLE_CUDA)
    message(FATAL_ERROR "Build without SONG_PROCESSOR_ENABLE_CUDA on macOS")
endif()

if(SONG_PROCESSOR_ENABLE_CUDA)
    enable_language(CUDA)
    find_package(CUDAToolkit REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-freflection>")

function(add_network_library target output_name)
    add_library(${target} SHARED ${ARGN})
    target_include_directories(${target} PUBLIC include include/shared)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${output_name}"
        PREFIX ""
        BUILD_RPATH_USE_ORIGIN ON
        CXX_VISIBILITY_PRESET hidden
        CUDA_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
endfunction()

add_library(song_processor_cpu_nn STATIC
    src/CPU/CrossEntropy.cpp
    src/CPU/Linear.cpp
    src/CPU/Matmul.cpp
    src/CPU/ReLU.cpp
    src/CPU/Softmax.cpp
    src/CPU/Tensor.cpp
    src/CPU/Transpose.cpp
    src/shared/MNIST.cpp
)

find_package(Threads REQUIRED)
target_link_libraries(song_processor_cpu_nn PRIVATE Threads::Threads)
target_include_directories(song_processor_cpu_nn PUBLIC include include/shared)
set_target_properties(song_processor_cpu_nn PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(song_processor_kissfft STATIC
    third_party/kissfft/kiss_fft.c
    third_party/kissfft/kiss_fftr.c
)
target_include_directories(song_processor_kissfft PUBLIC third_party/kissfft)
if(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    # Preserve the upstream KissFFT floating-point behavior.
    target_compile_options(song_processor_kissfft PRIVATE -ffast-math -fomit-frame-pointer)
endif()
if(UNIX)
    target_link_libraries(song_processor_kissfft PRIVATE m)
endif()

add_library(song_processor_music STATIC
    src/music/Audio.cpp
    src/music/DetectOnsets.cpp
    src/music/FFT.cpp
    src/music/Spectrogram.cpp
    src/music/SpectralFlux.cpp
)
target_include_directories(song_processor_music
    PUBLIC include/music
    PRIVATE third_party/dr_wav
)
target_link_libraries(song_processor_music PUBLIC song_processor_cpu_nn PRIVATE song_processor_kissfft)

# Use the splitter environment when available, without requiring Python for native commands.
find_program(SONG_PROCESSOR_PYTHON NAMES python python3 NAMES_PER_DIR
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/python/.venv" "${CMAKE_CURRENT_SOURCE_DIR}/.venv"
    PATH_SUFFIXES bin Scripts)
if(NOT SONG_PROCESSOR_PYTHON)
    set(SONG_PROCESSOR_PYTHON "python")
endif()

add_executable(song_processor src/main.cpp src/shared/ExecutableDirectory.cpp
    src/shared/NetworkRuntime.cpp src/music/ProcessSong.cpp)
target_compile_definitions(song_processor PRIVATE
    NETWORK_PLUGIN_SUFFIX="${CMAKE_SHARED_LIBRARY_SUFFIX}"
    SONG_PROCESSOR_PYTHON="${SONG_PROCESSOR_PYTHON}")
target_link_libraries(song_processor PRIVATE song_processor_music ${CMAKE_DL_LIBS})

set(song_processor_cpp_targets song_processor song_processor_cpu_nn song_processor_music)

if(SONG_PROCESSOR_ENABLE_CUDA)
    add_network_library(song_processor_cuda_nn CudaNetwork
        src/CUDA/Plugin.cpp
        src/CUDA/CrossEntropy.cu
        src/CUDA/Linear.cu
        src/CUDA/Matmul.cu
        src/CUDA/MnistCommands.cpp
        src/CUDA/Model.cu
        src/CUDA/ReLU.cu
        src/CUDA/Softmax.cu
        src/CUDA/Tensor.cu
        src/CUDA/Transpose.cu
    )
    set_target_properties(song_processor_cuda_nn PROPERTIES
        CUDA_RUNTIME_LIBRARY Shared
        CUDA_STANDARD 20
        CUDA_STANDARD_REQUIRED ON
        CUDA_EXTENSIONS OFF
    )
    target_link_libraries(song_processor_cuda_nn PRIVATE song_processor_cpu_nn CUDA::cudart)
    list(APPEND song_processor_cpp_targets song_processor_cuda_nn)
endif()

if(SONG_PROCESSOR_ENABLE_VULKAN)
    find_package(Vulkan REQUIRED COMPONENTS glslc)
    set(shader "${CMAKE_CURRENT_BINARY_DIR}/DenseShader.inc")
    add_custom_command(OUTPUT "${shader}"
        COMMAND Vulkan::glslc -mfmt=c "${CMAKE_CURRENT_SOURCE_DIR}/src/VULKAN/Dense.comp" -o "${shader}"
        DEPENDS src/VULKAN/Dense.comp
        VERBATIM)
    add_network_library(song_processor_vulkan_nn VulkanNetwork src/VULKAN/Plugin.cpp "${shader}")
    target_include_directories(song_processor_vulkan_nn PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(song_processor_vulkan_nn PRIVATE Vulkan::Vulkan)
    list(APPEND song_processor_cpp_targets song_processor_vulkan_nn)
endif()

foreach(target IN LISTS song_processor_cpp_targets)
    if(MSVC)
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4>)
    else()
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>")
    endif()
endforeach()

if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_link_libraries(song_processor PRIVATE stdc++exp)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(song_processor_spectral_flux_test tests/SpectralFluxTest.cpp)
    target_link_libraries(song_processor_spectral_flux_test PRIVATE song_processor_music)
    add_test(NAME song_processor_spectral_flux COMMAND song_processor_spectral_flux_test)

    add_executable(song_processor_detect_onsets_test tests/DetectOnsetsTest.cpp)
    target_link_libraries(song_processor_detect_onsets_test PRIVATE song_processor_music)
    add_test(NAME song_processor_detect_onsets COMMAND song_processor_detect_onsets_test)

    add_executable(cpu_matmul_test tests/MatmulTest.cpp)
    target_link_libraries(cpu_matmul_test PRIVATE song_processor_cpu_nn)
    add_test(NAME cpu_matmul COMMAND cpu_matmul_test)

    add_test(NAME network_cpu COMMAND song_processor check --backend cpu)
    if(SONG_PROCESSOR_ENABLE_VULKAN)
        add_test(NAME network_vulkan COMMAND song_processor check --backend vulkan)
    endif()
    if(SONG_PROCESSOR_ENABLE_CUDA)
        add_test(NAME network_cuda COMMAND song_processor check --backend cuda)
        set_tests_properties(network_cuda PROPERTIES
            SKIP_REGULAR_EXPRESSION "No CUDA device available|CUDA driver version is insufficient|no CUDA-capable device")
    endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(portable_targets song_processor)
    foreach(plugin IN ITEMS song_processor_cuda_nn song_processor_vulkan_nn)
        if(TARGET ${plugin})
            list(APPEND portable_targets ${plugin})
        endif()
    endforeach()
    set(portable_files)
    foreach(target IN LISTS portable_targets)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "$ORIGIN/lib")
        endif()
        list(APPEND portable_files "$<TARGET_FILE:${target}>")
    endforeach()
    get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    add_custom_target(portable
        COMMAND "${SONG_PROCESSOR_PYTHON}" -I "${CMAKE_CURRENT_SOURCE_DIR}/python/package_portable.py"
                "${CMAKE_COMMAND}" "${CMAKE_CURRENT_BINARY_DIR}/portable"
                "${compiler_dir}" "${CUDAToolkit_BIN_DIR}" ${portable_files}
        DEPENDS ${portable_targets}
        COMMENT "Bundling the ${CMAKE_SYSTEM_NAME} song processor, Python runtime and Demucs model"
        VERBATIM)
    add_custom_target(portable-zip
        COMMAND "${CMAKE_COMMAND}" -E tar cf portable.zip --format=zip portable
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        DEPENDS portable
        COMMENT "Archiving portable.zip"
        VERBATIM)
endif()
