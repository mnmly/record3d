cmake_minimum_required(VERSION 3.13)
project(record3d)
set(CMAKE_CXX_STANDARD 14)

if (APPLE)
    # Build for native architecture only to match Homebrew libraries
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE INTERNAL "" FORCE)
endif()

if(UNIX AND NOT APPLE)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Add LZFSE (not needed on Apple - uses compression.h instead)
if(NOT APPLE)
    if(WIN32)
        set(LZFSE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/win/lzfse-lzfse-1.0)
    else()
        set(LZFSE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/unix/lzfse-lzfse-1.0)
    endif()
    add_subdirectory(${LZFSE_DIR})
    include_directories(${LZFSE_DIR}/src/lzfse)
endif()

# Add libusbmuxd
if (APPLE)
    # Try to use system libusbmuxd first
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(USBMUXD REQUIRED IMPORTED_TARGET libusbmuxd-2.0)
    
    # Create an alias for the PkgConfig target
    add_library(usbmuxd ALIAS PkgConfig::USBMUXD)
    
    message(STATUS "Using system libusbmuxd: ${USBMUXD_VERSION}")
else()
    if(WIN32)
        set(libusbmuxd_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/win/libusbmuxd)
    else()
        set(libusbmuxd_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs/unix/libusbmuxd)
    endif()
    add_subdirectory(${libusbmuxd_DIR})
    include_directories(${libusbmuxd_DIR}/include)
endif()

# Add OpenCV if available
find_package(OpenCV)
if (OpenCV_FOUND)
    include_directories(${OpenCV_INCLUDE_DIR})
    add_compile_definitions(HAS_OPENCV)
endif ()


########################################################################
### Create C++ library
########################################################################
include(GNUInstallDirs)
include_directories(include)
if(APPLE)
    add_library(record3d_cpp STATIC src/Record3DStream.cpp)
    target_link_libraries(record3d_cpp PUBLIC usbmuxd)
else()
    add_library(record3d_cpp STATIC src/Record3DStream.cpp src/JPEGDecoder.cpp)
    target_link_libraries(record3d_cpp PUBLIC lzfse usbmuxd)
endif()

########################################################################
### Create macOS Framework
########################################################################
if(APPLE)
    # Create framework target
    add_library(Record3D SHARED 
        src/Record3DStream.cpp
        src/apple/record3d_wrapper.cpp
    )
    
    # Set framework properties
    set_target_properties(Record3D PROPERTIES
        FRAMEWORK TRUE
        FRAMEWORK_VERSION A
        MACOSX_FRAMEWORK_IDENTIFIER com.record3d.Record3D
        MACOSX_FRAMEWORK_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
        MACOSX_FRAMEWORK_SHORT_VERSION_STRING 1.0
        MACOSX_FRAMEWORK_BUNDLE_VERSION 1.0.0
        PUBLIC_HEADER "include/record3d/Record3DStream.h;include/record3d/Record3DStructs.h;include/record3d/apple/record3d_wrapper.h"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Apple Development"
        XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ""
    )
    
    # Link dependencies
    target_link_libraries(Record3D PUBLIC usbmuxd)
    
    # Add system frameworks
    find_library(FOUNDATION_FRAMEWORK Foundation)
    find_library(COMPRESSION_FRAMEWORK Compression)
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics)
    find_library(IMAGEIO_FRAMEWORK ImageIO)
    target_link_libraries(Record3D PUBLIC 
        ${FOUNDATION_FRAMEWORK} 
        ${COMPRESSION_FRAMEWORK}
        ${COREGRAPHICS_FRAMEWORK}
        ${IMAGEIO_FRAMEWORK}
    )
    
    # Set include directories
    target_include_directories(Record3D PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    )
    
    # Install framework
    install(TARGETS Record3D
        FRAMEWORK DESTINATION ${CMAKE_INSTALL_LIBDIR}
        PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/record3d
    )
    
    # Add custom target for bundling dependencies
    add_custom_target(BundleDependencies
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries
        COMMAND ${CMAKE_COMMAND} -E echo "Bundling libusbmuxd..."
        COMMAND cp /opt/homebrew/lib/libusbmuxd-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/
        COMMAND install_name_tool -change /opt/homebrew/opt/libusbmuxd/lib/libusbmuxd-2.0.7.dylib @rpath/Record3D.framework/Libraries/libusbmuxd-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Record3D
        COMMAND ${CMAKE_COMMAND} -E echo "Bundling libplist..."
        COMMAND cp /opt/homebrew/lib/libplist-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/
        COMMAND ${CMAKE_COMMAND} -E echo "Bundling libimobiledevice-glue..."
        COMMAND cp /opt/homebrew/lib/libimobiledevice-glue-1.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/
        COMMAND ${CMAKE_COMMAND} -E echo "Fixing internal library references..."
        COMMAND install_name_tool -change /opt/homebrew/opt/libplist/lib/libplist-2.0.4.dylib @rpath/Record3D.framework/Libraries/libplist-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libusbmuxd-2.0.dylib
        COMMAND install_name_tool -change /opt/homebrew/opt/libimobiledevice-glue/lib/libimobiledevice-glue-1.0.0.dylib @rpath/Record3D.framework/Libraries/libimobiledevice-glue-1.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libusbmuxd-2.0.dylib
        COMMAND ${CMAKE_COMMAND} -E echo "Fixing libimobiledevice-glue references..."
        COMMAND install_name_tool -change /opt/homebrew/opt/libplist/lib/libplist-2.0.4.dylib @rpath/Record3D.framework/Libraries/libplist-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libimobiledevice-glue-1.0.dylib
        COMMAND ${CMAKE_COMMAND} -E echo "Fixing library self-references..."
        COMMAND install_name_tool -id @rpath/Record3D.framework/Libraries/libplist-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libplist-2.0.dylib
        COMMAND install_name_tool -id @rpath/Record3D.framework/Libraries/libimobiledevice-glue-1.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libimobiledevice-glue-1.0.dylib
        COMMAND install_name_tool -id @rpath/Record3D.framework/Libraries/libusbmuxd-2.0.dylib ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Libraries/libusbmuxd-2.0.dylib
        COMMAND ln -sf Versions/A/Libraries ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Libraries
        COMMAND ${CMAKE_COMMAND} -E echo "Framework bundling complete - ready for distribution!"
        COMMENT "Bundling Homebrew dependencies for distribution"
        DEPENDS Record3D
    )
    
    # Copy headers to framework
    add_custom_command(TARGET Record3D POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Headers
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Headers/apple
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/Record3DStream.h
            ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Headers/
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/Record3DStructs.h
            ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Headers/
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/apple/record3d_wrapper.h
            ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Versions/A/Headers/apple/
        COMMAND ln -sf Versions/A/Headers ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Headers
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/include/record3d/module.modulemap
            ${CMAKE_CURRENT_BINARY_DIR}/Record3D.framework/Modules/module.modulemap
    )

    # Add convenient target that builds everything for distribution
    add_custom_target(DistributionFramework
        COMMAND ${CMAKE_COMMAND} -E echo "Building Record3D framework for distribution..."
        COMMENT "Build complete distribution-ready framework"
        DEPENDS BundleDependencies
    )
endif()

if(APPLE)
    # Only install record3d_cpp for Apple (usbmuxd is system-installed)
    install(TARGETS record3d_cpp EXPORT Record3DConfig
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
else()
    install(TARGETS record3d_cpp lzfse usbmuxd plist EXPORT Record3DConfig
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT Record3DConfig DESTINATION share/Record3D/cmake)


########################################################################
### Create Python module (using pybind11)
########################################################################
if(BUILD_PYTHON_BINDINGS)
    include(python-bindings/pybind11/tools/FindPythonLibsNew.cmake)
    include_directories(python-bindings/pybind11/include)

    include_directories(${PYTHON_INCLUDE_DIRS})
    add_library(record3d_py STATIC src/Record3DStream.cpp src/JPEGDecoder.cpp)
    target_compile_definitions(record3d_py PRIVATE PYTHON_BINDINGS_BUILD)
    target_link_libraries(record3d_py lzfse usbmuxd)

    add_subdirectory(python-bindings/pybind11)
    pybind11_add_module(record3d python-bindings/src/PythonBindings.cpp)
    target_compile_definitions(record3d PRIVATE PYTHON_BINDINGS_BUILD)
    target_link_libraries(record3d PRIVATE record3d_py)
endif()


########################################################################
### Create demo project that uses the library
########################################################################
add_executable(demo src/DemoMain.cpp)
target_link_libraries(demo record3d_cpp)
if (OpenCV_FOUND)
    target_link_libraries(demo ${OpenCV_LIBS})
endif ()

set(CMAKE_SKIP_INSTALL_ALL_DEPENDENCY true)
