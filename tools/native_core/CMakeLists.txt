cmake_minimum_required(VERSION 3.18)
project(cura_native_core LANGUAGES CXX)

find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module)

execute_process(
    COMMAND "${Python3_EXECUTABLE}" -c "import numpy; print(numpy.get_include())"
    OUTPUT_VARIABLE NUMPY_INCLUDE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

execute_process(
    COMMAND "${Python3_EXECUTABLE}" -c "import pybind11; print(pybind11.get_cmake_dir())"
    OUTPUT_VARIABLE PYBIND11_CMAKE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

find_package(pybind11 REQUIRED CONFIG PATHS "${PYBIND11_CMAKE_DIR}" NO_DEFAULT_PATH)

Python3_add_library(_convex_hull_core MODULE convex_hull_core.cpp WITH_SOABI)
target_compile_features(_convex_hull_core PRIVATE cxx_std_17)
target_include_directories(_convex_hull_core PRIVATE "${NUMPY_INCLUDE_DIR}")
set_target_properties(_convex_hull_core PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
)

Python3_add_library(_container_registry MODULE container_registry_wrapper.cpp tree_nodes.cpp WITH_SOABI)
target_compile_features(_container_registry PRIVATE cxx_std_17)
target_include_directories(_container_registry PRIVATE "${NUMPY_INCLUDE_DIR}")
target_link_libraries(_container_registry PRIVATE pybind11::module)
set_target_properties(_container_registry PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
)

Python3_add_library(_cura_native_core MODULE cura_native_core.cpp WITH_SOABI)
target_compile_features(_cura_native_core PRIVATE cxx_std_17)
target_include_directories(_cura_native_core PRIVATE "${NUMPY_INCLUDE_DIR}")
target_sources(_cura_native_core PRIVATE
    cura_native_core/cura_native_core_shared.inc
    cura_native_core/cura_native_core_preview_buffers.inc
    cura_native_core/cura_native_core_data_utils.inc
    cura_native_core/cura_native_core_scene_settings.inc
    cura_native_core/cura_native_core_backend_control.inc
    cura_native_core/cura_native_core_preview_mesh.inc
    cura_native_core/cura_native_core_backend_runtime.inc
    cura_native_core/cura_native_core_slice_jobs.inc
    cura_native_core/cura_native_core_objects_visibility.inc
    cura_native_core/cura_native_core_network_devices.inc
    cura_native_core/cura_native_core_geometry.inc
    cura_native_core/cura_native_core_methods.inc
)
set_target_properties(_cura_native_core PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../../cura/Native"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../../cura/Native"
)
