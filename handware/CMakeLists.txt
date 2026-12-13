# =============================================================================
#  handware/CMakeLists.txt  —— 硬件驱动目录汇总
#
#  作用：把本目录（含所有子目录，例如 st7789/）下的 .c / .cpp 源文件
#        统一编成一个静态库 handware，上层直接链接即可：
#
#            add_subdirectory(handware)
#            add_executable(app main.cpp)
#            target_link_libraries(app PRIVATE handware)
#
#  新增驱动：把 .c/.cpp 丢进 handware/ 或它的子目录就行，
#            不需要再改任何 CMakeLists（CONFIGURE_DEPENDS 会自动重新收集）。
#            子目录名会自动加入头文件搜索路径，所以 #include "ST7789_TFT.hpp"
#            这种同目录写法可以直接用。
#
#  注意：如果以后某个子目录想自己写 CMakeLists.txt 单独管理，请把它的路径
#        从下面的 GLOB_RECURSE 里排除，避免源文件被加入两次。
# =============================================================================

# 1. 收集本目录及所有子目录下的源文件
file(GLOB_RECURSE HANDWARE_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/*.c"
        "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

# 2. 头文件搜索路径：本目录 + 所有一级子目录
set(HANDWARE_INCLUDE_DIRS ${CMAKE_CURRENT_LIST_DIR})
file(GLOB HANDWARE_SUBDIRS LIST_DIRECTORIES true "${CMAKE_CURRENT_LIST_DIR}/*")
foreach(_subdir ${HANDWARE_SUBDIRS})
    if(IS_DIRECTORY "${_subdir}")
        list(APPEND HANDWARE_INCLUDE_DIRS "${_subdir}")
    endif()
endforeach()

# 3. 生成静态库 handware
add_library(handware STATIC ${HANDWARE_SOURCES})

target_include_directories(handware PUBLIC ${HANDWARE_INCLUDE_DIRS})

# 4. 依赖 Pico SDK：pico_stdlib（GPIO/延时）+ hardware_spi（SPI）+ hardware_flash（片内 Flash）
target_link_libraries(handware PUBLIC
        pico_stdlib
        hardware_spi
        hardware_flash)

message(STATUS "handware: ${HANDWARE_SOURCES}")
