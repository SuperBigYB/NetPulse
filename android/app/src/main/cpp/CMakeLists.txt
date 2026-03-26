cmake_minimum_required(VERSION 3.22)
project(netpulse_jni LANGUAGES CXX)

add_library(netpulse_jni SHARED netpulse_jni.cpp)
target_compile_features(netpulse_jni PRIVATE cxx_std_20)

find_library(log-lib log)
target_link_libraries(netpulse_jni PRIVATE ${log-lib})
