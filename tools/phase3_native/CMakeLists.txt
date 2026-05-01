cmake_minimum_required(VERSION 3.18)
project(cura_phase3_native LANGUAGES CXX)

find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module)

execute_process(
    COMMAND "${Python3_EXECUTABLE}" -c "import numpy; print(numpy.get_include())"
    OUTPUT_VARIABLE NUMPY_INCLUDE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

Python3_add_library(_phase3_helper MODULE phase3_helper.cpp WITH_SOABI)
target_compile_features(_phase3_helper PRIVATE cxx_std_17)
target_include_directories(_phase3_helper PRIVATE "${NUMPY_INCLUDE_DIR}")
set_target_properties(_phase3_helper PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
)

Python3_add_library(_phase4_core MODULE phase4_core.cpp WITH_SOABI)
target_compile_features(_phase4_core PRIVATE cxx_std_17)
target_include_directories(_phase4_core PRIVATE "${NUMPY_INCLUDE_DIR}")
set_target_properties(_phase4_core PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
)
