cmake_minimum_required(VERSION 3.22)
project(netpulse VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(core)

find_package(PcapPlusPlus CONFIG QUIET)
if(PcapPlusPlus_FOUND)
  include(cmake/Libhv.cmake)
  add_subdirectory(desktop)
else()
  message(STATUS "PcapPlusPlus/PCAP not found — desktop UI not built (install Npcap + vcpkg pcapplusplus)")
endif()
