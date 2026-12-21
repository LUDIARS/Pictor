cmake_minimum_required(VERSION 3.20)
project(pictor_partition_query LANGUAGES CXX)
add_library(pictor_partition_query SHARED query_native.cpp shot_raster.cpp)
target_compile_features(pictor_partition_query PRIVATE cxx_std_17)
