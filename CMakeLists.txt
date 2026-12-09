cmake_minimum_required(VERSION 3.25)

project(LocalTeam VERSION 0.1.0 LANGUAGES CXX)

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

set(LOCAL_TEAM_SOURCES
    src/main.cpp
    src/config/config_store.cpp
    src/media/image_file.cpp
    src/network/friends_service.cpp
    src/network/interface_addresses.cpp
    src/network/public_server_service.cpp
    src/settings/preferences_service.cpp
    src/ui/account_settings_page.cpp
    src/ui/appearance_settings_page.cpp
    src/ui/background_canvas.cpp
    src/ui/floating_gear_button.cpp
    src/ui/friends_settings_page.cpp
    src/ui/main_window.cpp
    src/ui/settings_panel.cpp
    src/ui/window_controls.cpp
)

if(WIN32)
    qt_add_executable(local-team WIN32 ${LOCAL_TEAM_SOURCES})
else()
    qt_add_executable(local-team ${LOCAL_TEAM_SOURCES})
endif()

target_compile_definitions(local-team PRIVATE LOCAL_TEAM_VERSION="${PROJECT_VERSION}")
target_include_directories(local-team PRIVATE ${FFMPEG_INCLUDE_DIRS})
target_link_directories(local-team PRIVATE ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(local-team PRIVATE
    Qt6::Widgets
    FluentQt::FluentQt
    asio::asio
    OpenSSL::SSL
    OpenSSL::Crypto
    unofficial::sqlite3::sqlite3
    ${FFMPEG_LIBRARIES}
)

if(WIN32)
    target_link_libraries(local-team PRIVATE iphlpapi crypt32)
endif()

if(WIN32)
    add_custom_command(TARGET local-team POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:local-team>/platforms"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
            "$<TARGET_FILE_DIR:local-team>/platforms"
        VERBATIM
    )
endif()
