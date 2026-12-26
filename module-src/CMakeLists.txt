cmake_minimum_required(VERSION 3.22)
project(standoffesp CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(standoffesp SHARED
    zygisk_module.cpp
    esp.cpp
    il2cpp_auto.cpp
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
    imgui/backends/imgui_impl_opengl3.cpp
)

target_include_directories(standoffesp PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends
)

target_compile_options(standoffesp PRIVATE
    -fvisibility=hidden
    -fno-exceptions
    -fno-rtti
    -O2
)

target_link_libraries(standoffesp
    log
    android
    EGL
    GLESv3
    dl
)

set_target_properties(standoffesp PROPERTIES
    LINK_FLAGS "-Wl,-z,max-page-size=16384"
)
