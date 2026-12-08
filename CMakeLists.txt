cmake_minimum_required(VERSION 3.25)

project(CFS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 CONFIG REQUIRED COMPONENTS Core Widgets)

if(WIN32)
    qt_add_executable(cfs WIN32 src/main.cpp)
else()
    qt_add_executable(cfs src/main.cpp)
endif()

target_link_libraries(cfs PRIVATE Qt6::Widgets)

if(WIN32)
    add_custom_command(TARGET cfs POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:cfs>/platforms"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
            "$<TARGET_FILE_DIR:cfs>/platforms"
        VERBATIM
    )
endif()
