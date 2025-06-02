cmake_minimum_required(VERSION 3.12)
project(usbmuxd C CXX)  # Enable both C and C++ languages

# Option to build as framework on macOS
option(BUILD_FRAMEWORK "Build as macOS framework" OFF)

# Framework destination (only used when BUILD_FRAMEWORK is ON)
set(FRAMEWORK_DESTINATION "/Library/Frameworks" CACHE STRING "Framework installation destination")

set(libplist_DIR libs/libplist)

# Configure libplist to always build as static when we're building framework
if(APPLE AND BUILD_FRAMEWORK)
    # Force libplist to be static
    set(LIBPLIST_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory(${libplist_DIR})
    set(BUILD_SHARED_LIBS ${LIBPLIST_BUILD_SHARED_LIBS})
else()
    add_subdirectory(${libplist_DIR})
endif()

include(CheckSymbolExists)
include(CheckIncludeFile)
include(CheckIncludeFiles)

check_symbol_exists(stpncpy string.h HAVE_STPNCPY)
check_symbol_exists(sleep string.h HAVE_SLEEP)
check_symbol_exists(pselect sys/select.h HAVE_PSELECT)
check_include_file(sys/inotify.h HAVE_INOTIFY_H)

if (HAVE_STPNCPY)
    add_compile_definitions(HAVE_STPNCPY)
endif()
if (HAVE_INOTIFY_H)
    add_compile_definitions(HAVE_INOTIFY)
endif()
if (HAVE_PSELECT)
    add_compile_definitions(HAVE_PSELECT)
endif()

include_directories(${libplist_DIR}/include)

# Create the library - always as SHARED when building framework
if(APPLE AND BUILD_FRAMEWORK)
    add_library(usbmuxd SHARED
            src/libusbmuxd.c
            src/collection.c
            src/socket.c
            src/thread.c)
else()
    add_library(usbmuxd
            src/libusbmuxd.c
            src/collection.c
            src/socket.c
            src/thread.c)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(usbmuxd pthread)
endif()

# Link libplist differently for framework builds
if(APPLE AND BUILD_FRAMEWORK)
    # For framework: link libplist normally (let linker decide what to include)
    target_link_libraries(usbmuxd plist)
    
    # If you need to force inclusion of specific symbols, use this instead:
    # target_link_libraries(usbmuxd "-Wl,-force_load,$<TARGET_FILE:plist>")
else()
    # For regular builds: normal linking
    target_link_libraries(usbmuxd plist)
endif()

# Framework configuration for macOS
if(APPLE AND BUILD_FRAMEWORK)
    set_target_properties(usbmuxd PROPERTIES
        FRAMEWORK TRUE
        FRAMEWORK_VERSION A
        MACOSX_FRAMEWORK_IDENTIFIER com.libmobiledevice.usbmuxd
        VERSION 1.0.0
        SOVERSION 1.0.0
        PUBLIC_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/usbmuxd.h;${CMAKE_CURRENT_SOURCE_DIR}/include/usbmuxd-proto.h"
        MACOSX_FRAMEWORK_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
        MACOSX_FRAMEWORK_BUNDLE_VERSION 1.0.0
        MACOSX_FRAMEWORK_SHORT_VERSION_STRING 1.0.0
    )
    
    # Set the framework install name
    set_target_properties(usbmuxd PROPERTIES
        INSTALL_NAME_DIR "@rpath"
        BUILD_WITH_INSTALL_RPATH TRUE
    )
    
    # Optional: Copy the static library for reference/debugging
    add_custom_command(TARGET usbmuxd POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory 
            "$<TARGET_FILE_DIR:usbmuxd>/Libraries"
        COMMAND ${CMAKE_COMMAND} -E copy 
            "$<TARGET_FILE:plist>" 
            "$<TARGET_FILE_DIR:usbmuxd>/Libraries/libplist.a"
        COMMENT "Copying libplist.a for reference"
    )
endif()

# Installation
if(APPLE AND BUILD_FRAMEWORK)
    install(TARGETS usbmuxd
        FRAMEWORK DESTINATION ${FRAMEWORK_DESTINATION}
        COMPONENT Runtime
    )
else()
    install(TARGETS usbmuxd
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib
        RUNTIME DESTINATION bin
    )
    
    # Install headers for non-framework builds
    install(FILES 
        include/usbmuxd.h
        include/usbmuxd-proto.h
        DESTINATION include
    )
endif()