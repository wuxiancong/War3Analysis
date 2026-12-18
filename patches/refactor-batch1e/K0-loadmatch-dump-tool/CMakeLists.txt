cmake_minimum_required(VERSION 3.16)

# 独立控制台工具，编译工作树里的 matchstatsprovider.cpp，不进入 War3Bot 目标。
if(WIN32)
    set(CMAKE_SYSTEM_VERSION "10.0.26100.0" CACHE STRING "Windows SDK Version" FORCE)
    if(MSVC)
        set(CMAKE_MAKE_PROGRAM "D:/Qt/Tools/Ninja/ninja.exe" CACHE FILEPATH "Program used to build from makefiles" FORCE)
        set(CMAKE_RC_COMPILER "C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x86/rc.exe" CACHE FILEPATH "Resource Compiler" FORCE)
        set(CMAKE_MT "C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x86/mt.exe" CACHE FILEPATH "Manifest Tool" FORCE)
    endif()
endif()

project(loadmatch_dump LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED BOT_SOURCE_DIR)
    message(FATAL_ERROR "需要 -DBOT_SOURCE_DIR=War3Bot 工作树根目录")
endif()

find_package(Qt5 REQUIRED COMPONENTS Core Gui Network Sql Concurrent)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_executable(loadmatch_dump
    main.cpp
    bot_stubs.cpp
    "${BOT_SOURCE_DIR}/src/matchstatsprovider.cpp"
    "${BOT_SOURCE_DIR}/src/matchstatsprovider_load.cpp"
    "${BOT_SOURCE_DIR}/include/matchstatsprovider.h"
    "${BOT_SOURCE_DIR}/resources.qrc"
)

target_include_directories(loadmatch_dump PRIVATE
    "${BOT_SOURCE_DIR}"
    "${BOT_SOURCE_DIR}/include"
)

if(MSVC)
    target_compile_options(loadmatch_dump PRIVATE /utf-8)
endif()

target_link_libraries(loadmatch_dump PRIVATE Qt5::Core Qt5::Gui Qt5::Network Qt5::Sql Qt5::Concurrent)
