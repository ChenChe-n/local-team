cmake_minimum_required(VERSION 3.25)

project(CFS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 CONFIG REQUIRED COMPONENTS Core Widgets)
find_package(FFMPEG REQUIRED)
find_package(asio CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

if(WIN32)
    qt_add_executable(cfs WIN32 src/main.cpp src/config/config_store.cpp src/ui/main_window.cpp)
else()
    qt_add_executable(cfs src/main.cpp src/config/config_store.cpp src/ui/main_window.cpp)
endif()

target_compile_definitions(cfs PRIVATE CFS_VERSION="${PROJECT_VERSION}")

target_include_directories(cfs PRIVATE ${FFMPEG_INCLUDE_DIRS})
target_link_directories(cfs PRIVATE ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(cfs PRIVATE
    Qt6::Widgets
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
