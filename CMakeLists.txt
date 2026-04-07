cmake_minimum_required(VERSION 3.0) #指定cmake版本
project(HC_SVDF_Demo) #指定项目名称
set(CMAKE_CXX_STANDARD 11) #指定C++版本
set(CMAKE_BUILD_TYPE Debug)  



include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include) 
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/Socket) #指定头文件
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/DB) 
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/http) 
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/thread)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/Server)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/logger)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/process)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/public)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/hcsvdf)

set(EXECUTABLE_OUTPUT_PATH ${CMAKE_CURRENT_SOURCE_DIR}/bin) #指定生成可执行文件存储目录

#使用搜索方式2，指定文件类型

file(GLOB SRC_main ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c*) 
set(SRC_db
    ${CMAKE_CURRENT_SOURCE_DIR}/src/DB/DatabaseHelper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/DB/MysqlClient.cpp
)
file(GLOB SRC_http ${CMAKE_CURRENT_SOURCE_DIR}/src/http/*.c*)
file(GLOB SRC_socket ${CMAKE_CURRENT_SOURCE_DIR}/src/Socket/*.cpp)
file(GLOB SRC_thread ${CMAKE_CURRENT_SOURCE_DIR}/src/thread/*.c*)
set(SRC_server
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Server/CServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Server/HcSvdfBusiness.cpp
)
file(GLOB SRC_logger ${CMAKE_CURRENT_SOURCE_DIR}/src/logger/*.c*)
file(GLOB SRC_process ${CMAKE_CURRENT_SOURCE_DIR}/src/process/*.c*)
file(GLOB SRC_hcsvdf ${CMAKE_CURRENT_SOURCE_DIR}/src/hcsvdf/*.cpp)

#
# 说明：
# - 最小可运行版只保留 MySQL（删除 SQLite/encrypt 相关模块的编译入口）
# - src/hcsvdf 目录为本次新项目新增的“诊断/台账/报警/SSE”等业务模块
#
add_executable(hcsvdf_server
    ${SRC_process}
    ${SRC_main}
    ${SRC_db}
    ${SRC_http}
    ${SRC_socket}
    ${SRC_thread}
    ${SRC_logger}
    ${SRC_server}
    ${SRC_hcsvdf}
) #执行命令

# 链接：
# - pthread：线程
# - mysqlclient：MySQL C API
target_link_libraries(hcsvdf_server pthread mysqlclient)

#
# 边缘端模拟器（可选）
#
option(BUILD_EDGE_SIM "Build edge device simulator" ON)
if(BUILD_EDGE_SIM)
    add_executable(edge_sim
        ${CMAKE_CURRENT_SOURCE_DIR}/src/edge_sim/edge_sim.cpp
    )
    target_link_libraries(edge_sim pthread)
endif()
