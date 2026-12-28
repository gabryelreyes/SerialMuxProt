cmake_minimum_required(VERSION 3.15...3.31)
project(SerialMuxProt LANGUAGES CXX)

# Builds the native Python module "SerialMuxProt._core".
# Usually driven by pip through scikit-build-core, see pyproject.toml.

set(SMP_MAX_CHANNELS 255 CACHE STRING "Maximum number of channels of the Python server (1..255)")
set(SMP_MAX_DATA_LEN 251 CACHE STRING "Maximum payload length in bytes, MAX_DATA_LEN of the library (16..251)")

if(SMP_MAX_CHANNELS LESS 1 OR SMP_MAX_CHANNELS GREATER 255)
    message(FATAL_ERROR "SMP_MAX_CHANNELS must be in 1..255, got ${SMP_MAX_CHANNELS}")
endif()

if(SMP_MAX_DATA_LEN LESS 16 OR SMP_MAX_DATA_LEN GREATER 251)
    message(FATAL_ERROR "SMP_MAX_DATA_LEN must be in 16..251, got ${SMP_MAX_DATA_LEN}")
endif()

set(CMAKE_CXX_STANDARD 14 CACHE STRING "C++ version selection")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python 3.10 COMPONENTS Interpreter Development.Module REQUIRED)

# Without pip, pybind11 is located through its Python package.
if(NOT pybind11_DIR AND NOT SKBUILD)
    execute_process(
        COMMAND ${Python_EXECUTABLE} -m pybind11 --cmakedir
        OUTPUT_VARIABLE pybind11_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
endif()

find_package(pybind11 3.0 CONFIG REQUIRED)
message(STATUS "Using pybind11 found at: ${pybind11_DIR}")

pybind11_add_module(_core MODULE bind/src/bind_wrapper.cpp)

target_include_directories(_core
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/bind/include"
)

target_compile_definitions(_core
    PRIVATE
        SMP_MAX_CHANNELS=${SMP_MAX_CHANNELS}
        MAX_DATA_LEN=${SMP_MAX_DATA_LEN}U
)

# The MinGW runtime is linked statically, so that the module does not depend on
# DLLs which Python cannot find outside of the MinGW installation.
if(MINGW)
    target_link_options(_core PRIVATE -static)
endif()

install(TARGETS _core DESTINATION SerialMuxProt)
