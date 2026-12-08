cmake_minimum_required(VERSION 3.25)

project(CFS VERSION 0.1.0 LANGUAGES CXX)

if(WIN32 AND NOT MSVC)
    message(FATAL_ERROR "Windows builds require MSVC. Configure with the windows-msvc CMake preset.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.12 CONFIG REQUIRED COMPONENTS Core Widgets)
find_package(FFMPEG REQUIRED)
find_package(asio CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

include(FetchContent)
set(FLUENT_QT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FLUENT_QT_BUILD_GALLERY OFF CACHE BOOL "" FORCE)
set(FLUENT_QT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FLUENT_QT_BUILD_PLUGINS OFF CACHE BOOL "" FORCE)
set(FLUENT_QT_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(FluentQt
    URL https://codeload.github.com/calvinhxx/Fluent-Qt/zip/refs/tags/v1.13.1
    URL_HASH SHA256=7ce5b4a8d2267b9a3f9003f4c860cd7b8bf9ad343f395c6f91823cc472b95953
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(FluentQt)

if(WIN32)
    qt_add_executable(cfs WIN32 src/main.cpp src/config/config_store.cpp src/media/image_file.cpp src/ui/main_window.cpp src/ui/resources.qrc)
else()
    qt_add_executable(cfs src/main.cpp src/config/config_store.cpp src/media/image_file.cpp src/ui/main_window.cpp src/ui/resources.qrc)
endif()

target_compile_definitions(cfs PRIVATE CFS_VERSION="${PROJECT_VERSION}")

target_include_directories(cfs PRIVATE ${FFMPEG_INCLUDE_DIRS})
target_link_directories(cfs PRIVATE ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(cfs PRIVATE
    Qt6::Widgets
    FluentQt::FluentQt
    asio::asio
    OpenSSL::SSL
    OpenSSL::Crypto
    unofficial::sqlite3::sqlite3
    ${FFMPEG_LIBRARIES}
)

if(WIN32)
    add_custom_command(TARGET cfs POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:cfs>/platforms"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
            "$<TARGET_FILE_DIR:cfs>/platforms"
        VERBATIM
    )
endif()
