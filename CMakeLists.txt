cmake_minimum_required(VERSION 3.13)
project(record3d)
set(CMAKE_CXX_STANDARD 14)

# Set policy for generator expressions in install CODE
if(POLICY CMP0087)
    cmake_policy(SET CMP0087 NEW)
endif()

if (APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE INTERNAL "" FORCE)
endif()

if(UNIX AND NOT APPLE)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Build options
option(BUILD_FRAMEWORK "Build as framework (Apple platforms)" OFF)
option(BUILD_DEMO "Build demo application" ON)
set(FRAMEWORK_DESTINATION "${CMAKE_INSTALL_PREFIX}/lib" CACHE PATH "Framework installation directory")

# Framework configuration for Apple platforms
if(APPLE AND BUILD_FRAMEWORK)
    # Dynamic framework configuration
    set(CMAKE_FRAMEWORK_INSTALL_NAME_DIR "@rpath")
    set(CMAKE_INSTALL_NAME_DIR "@rpath")
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
    set(CMAKE_INSTALL_RPATH "@loader_path/../Frameworks")
    
    # Force shared libraries for dynamic framework
    if(NOT BUILD_SHARED_LIBS)
        message(STATUS "BUILD_FRAMEWORK=ON requires BUILD_SHARED_LIBS=ON for dynamic framework, enabling automatically")
        set(BUILD_SHARED_LIBS ON CACHE BOOL "Build shared libraries" FORCE)
    endif()
    
    # Additional dynamic framework settings
    set(CMAKE_MACOSX_RPATH ON)
    set(CMAKE_SKIP_BUILD_RPATH FALSE)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
endif()

# Add LZFSE
if(WIN32)
    set(LZFSE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/win/lzfse-lzfse-1.0)
else()
    if (APPLE)
    else()
        set(LZFSE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/unix/lzfse-lzfse-1.0)
    endif()
endif()

# Force lzfse to respect BUILD_SHARED_LIBS if building framework
if(APPLE AND BUILD_FRAMEWORK AND BUILD_SHARED_LIBS)
    set(BUILD_SHARED_LIBS_BACKUP ${BUILD_SHARED_LIBS})
    message(STATUS "Attempting to build lzfse as shared library for framework")
endif()

if (LZFSE_DIR)
    add_subdirectory(${LZFSE_DIR})
    include_directories(${LZFSE_DIR}/src/lzfse)
endif()

# Add libusbmuxd
if(WIN32)
    set(libusbmuxd_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/win/libusbmuxd)
else()
    set(libusbmuxd_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/unix/libusbmuxd)
endif()

# Force usbmuxd to respect BUILD_SHARED_LIBS if building framework
if(APPLE AND BUILD_FRAMEWORK AND BUILD_SHARED_LIBS)
    message(STATUS "Attempting to build usbmuxd as shared library for framework")
endif()

add_subdirectory(${libusbmuxd_DIR})
include_directories(${libusbmuxd_DIR}/include)

# Add OpenCV if available
find_package(OpenCV)
if (OpenCV_FOUND)
    include_directories(${OpenCV_INCLUDE_DIR})
    add_compile_definitions(HAS_OPENCV)
endif ()


########################################################################
### Create C++ library (with framework support)
########################################################################
include(GNUInstallDirs)

# Determine library type based on BUILD_SHARED_LIBS
if(BUILD_SHARED_LIBS)
    set(LIB_TYPE SHARED)
else()
    set(LIB_TYPE STATIC)
endif()

add_library(record3d_cpp ${LIB_TYPE} src/Record3DStream.cpp src/JPEGDecoder.cpp)
include_directories(include)

if (APPLE)
    find_library(CORE_FOUNDATION CoreFoundation)
    find_library(CORE_GRAPHICS CoreGraphics)
    find_library(IMAGE_IO ImageIO)
    find_library(COMPRESSION Compression)

    target_link_libraries(record3d_cpp PUBLIC
        usbmuxd
        ${COMPRESSION}
        ${CORE_FOUNDATION}
        ${CORE_GRAPHICS}
        ${IMAGE_IO}
    )
else()
    target_link_libraries(record3d_cpp PUBLIC lzfse usbmuxd)
endif()



# Configure as framework if requested (Apple only)
if(APPLE AND BUILD_FRAMEWORK)

    set_target_properties(record3d_cpp PROPERTIES
        FRAMEWORK TRUE
        FRAMEWORK_VERSION A
        MACOSX_FRAMEWORK_IDENTIFIER com.record3d.record3d
        MACOSX_FRAMEWORK_BUNDLE_VERSION 1.0.0
        MACOSX_FRAMEWORK_SHORT_VERSION_STRING 1.0.0
        MACOSX_FRAMEWORK_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
        VERSION 1.0.0
        SOVERSION 1.0.0
        OUTPUT_NAME "Record3D"
        INSTALL_NAME_DIR "@rpath"
        MACOSX_RPATH ON
        BUILD_WITH_INSTALL_RPATH FALSE
        INSTALL_RPATH_USE_LINK_PATH TRUE
    )
    
    # Install headers manually to framework using absolute paths
    install(FILES 
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/Record3DStream.h
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/Record3DStructs.h
        DESTINATION ${FRAMEWORK_DESTINATION}/Record3D.framework/Versions/A/Headers/)
    
    # Install framework first
    install(TARGETS record3d_cpp
            FRAMEWORK DESTINATION ${FRAMEWORK_DESTINATION}
            LIBRARY DESTINATION ${FRAMEWORK_DESTINATION}
            ARCHIVE DESTINATION ${FRAMEWORK_DESTINATION})
    
    # Handle shared library embedding in framework
    if(BUILD_SHARED_LIBS)
        # Set up proper rpath for embedded libraries
        set_target_properties(record3d_cpp PROPERTIES
            INSTALL_RPATH "@loader_path/Libraries"
        )
        
        # Create a post-install script to handle dylib embedding
        configure_file(${CMAKE_CURRENT_SOURCE_DIR}/embed_dylibs.cmake.in
                      ${CMAKE_CURRENT_BINARY_DIR}/embed_dylibs.cmake @ONLY)
        
        # Run the script after installation
        install(SCRIPT ${CMAKE_CURRENT_BINARY_DIR}/embed_dylibs.cmake)
    endif()
else()
    # Standard library installation for non-framework builds
    install(TARGETS record3d_cpp lzfse usbmuxd plist EXPORT Record3DConfig
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT Record3DConfig DESTINATION share/Record3D/cmake)
endif()


########################################################################
### Create Python module (using pybind11)
########################################################################
if(BUILD_PYTHON_BINDINGS)
    include(python-bindings/pybind11/tools/FindPythonLibsNew.cmake)
    include_directories(python-bindings/pybind11/include)

    include_directories(${PYTHON_INCLUDE_DIRS})
    add_library(record3d_py ${LIB_TYPE} src/Record3DStream.cpp src/JPEGDecoder.cpp)
    target_compile_definitions(record3d_py PRIVATE PYTHON_BINDINGS_BUILD)
    target_link_libraries(record3d_py lzfse usbmuxd)

    add_subdirectory(python-bindings/pybind11)
    pybind11_add_module(record3d python-bindings/src/PythonBindings.cpp)
    target_compile_definitions(record3d PRIVATE PYTHON_BINDINGS_BUILD)
    target_link_libraries(record3d PRIVATE record3d_py)
endif()


########################################################################
### Create demo project that uses the library (optional)
########################################################################
if(BUILD_DEMO)
    add_executable(demo src/DemoMain.cpp)
    target_link_libraries(demo record3d_cpp)
    if (OpenCV_FOUND)
        target_link_libraries(demo ${OpenCV_LIBS})
    endif ()
    
    message(STATUS "Demo application will be built")
else()
    message(STATUS "Demo application disabled (BUILD_DEMO=OFF)")
endif()

set(CMAKE_SKIP_INSTALL_ALL_DEPENDENCY true)

# Print configuration summary
message(STATUS "Record3D Configuration Summary:")
message(STATUS "  Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  Architecture: ${CMAKE_OSX_ARCHITECTURES}")
message(STATUS "  Shared Libraries: ${BUILD_SHARED_LIBS}")
message(STATUS "  Framework Build: ${BUILD_FRAMEWORK}")
if(APPLE AND BUILD_FRAMEWORK)
    message(STATUS "  Framework Destination: ${FRAMEWORK_DESTINATION}")
endif()
message(STATUS "  Demo Application: ${BUILD_DEMO}")
message(STATUS "  Python Bindings: ${BUILD_PYTHON_BINDINGS}")
message(STATUS "  OpenCV Found: ${OpenCV_FOUND}")