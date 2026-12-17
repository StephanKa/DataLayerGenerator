cmake_minimum_required(VERSION 4.3)
project(DataLayerGeneratorConsumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(DataLayerGenerator CONFIG REQUIRED)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE DataLayerGenerator::DataLayerGenerator)
generate_datalayer(consumer MODEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/model")
