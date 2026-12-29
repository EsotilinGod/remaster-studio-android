cmake_minimum_required(VERSION 3.22.1)
project("remasterdsp")

add_library(remasterdsp SHARED dsp_engine.cpp)

find_library(log-lib log)
target_link_libraries(remasterdsp ${log-lib})
