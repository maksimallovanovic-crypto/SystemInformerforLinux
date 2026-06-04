cmake_minimum_required(VERSION 3.16)
project(LinuxProcessHacker VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(LinuxProcessHacker
    main.cpp
    mainwindow.h
    mainwindow.cpp
    processmodel.h
    processmodel.cpp
    injector.h
    injector.cpp
)

target_link_libraries(LinuxProcessHacker PRIVATE Qt6::Widgets)
