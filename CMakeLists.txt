cmake_minimum_required(VERSION 3.20)
project(op-autoclicker VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(PkgConfig QUIET)

set(HAVE_X11 OFF)
if(PkgConfig_FOUND)
    pkg_check_modules(X11_DEPS QUIET x11 xtst)
    if(X11_DEPS_FOUND)
        set(HAVE_X11 ON)
    endif()
endif()

add_library(autoclicker_core STATIC
    src/types.hpp
    src/input_backend.hpp
    src/input_backend.cpp
    src/click_engine.hpp
    src/click_engine.cpp
    src/hotkey_manager.hpp
    src/hotkey_manager.cpp
)

target_include_directories(autoclicker_core PUBLIC src)
target_link_libraries(autoclicker_core PUBLIC Qt6::Core Qt6::Gui)

if(HAVE_X11)
    target_compile_definitions(autoclicker_core PUBLIC HAVE_X11=1)
    target_include_directories(autoclicker_core PRIVATE ${X11_DEPS_INCLUDE_DIRS})
    target_link_libraries(autoclicker_core PRIVATE ${X11_DEPS_LIBRARIES})
endif()

target_compile_options(autoclicker_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(op-autoclicker
    src/main.cpp
    src/mainwindow.hpp
    src/mainwindow.cpp
    src/hotkey_dialog.hpp
    src/hotkey_dialog.cpp
    src/help_dialog.hpp
    src/help_dialog.cpp
    src/location_picker.hpp
    src/location_picker.cpp
)

target_link_libraries(op-autoclicker PRIVATE
    autoclicker_core
    Qt6::Widgets
    Qt6::Network
)
target_compile_options(op-autoclicker PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(autoclicker_tests
    tests/test_engine.cpp
)
target_link_libraries(autoclicker_tests PRIVATE autoclicker_core)
target_compile_options(autoclicker_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME autoclicker_tests COMMAND autoclicker_tests)

install(TARGETS op-autoclicker RUNTIME DESTINATION bin)
install(FILES op-autoclicker.desktop DESTINATION share/applications)
install(FILES assets/op-autoclicker.svg DESTINATION share/icons/hicolor/scalable/apps)
