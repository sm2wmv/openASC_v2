cmake_minimum_required(VERSION 3.16)
project(openASC_Controller_v2 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/ui")
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network Test)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network Test)
add_library(controller_ui STATIC
    ../common/powermeter.cpp ../common/powerbar.cpp ../common/analyzerpower.cpp ../common/analyzerpower.h
    src/appearance.cpp src/appearance.h appearance.qrc
    src/windowcontrols.cpp src/windowcontrols.h
    src/mainwindowimpl.cpp src/mainwindowimpl.h src/generic.cpp
    src/rotatordialog.cpp src/rotatordialog.h src/settingsdialog.cpp src/settingsdialog.h
    src/headinganimation.h
    src/terminaldialog.cpp src/terminaldialog.h src/tcpclass.cpp src/tcpclass.h
    src/hostsocket.cpp src/hostsocket.h
    src/nativeview.cpp src/nativeview.h src/boxclient.cpp src/boxclient.h src/boxmenu.cpp src/boxmenu.h
    src/keypad.cpp src/keypad.h src/powermeterdialog.cpp src/powermeterdialog.h
    src/wmvbusclient.cpp src/wmvbusclient.h)
target_include_directories(controller_ui PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/controller_ui_autogen/include")
target_link_libraries(controller_ui PUBLIC Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)
# These sources include the main-window form, directly or through generic.h.
# On the MinGW/Ninja toolchain, AUTOUIC's changed header can otherwise be noticed
# only on the next build, leaving an older inlined setupUi in the executable.
set_property(SOURCE src/mainwindowimpl.cpp src/generic.cpp src/rotatordialog.cpp
    src/settingsdialog.cpp src/main.cpp tests/ui_test.cpp APPEND PROPERTY
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/mainwindow.ui")

enable_testing()
add_executable(controller_native_tests tests/native_test.cpp)
target_link_libraries(controller_native_tests PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_native COMMAND controller_native_tests)
set_tests_properties(controller_native PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
add_executable(tcp_tests tests/tcp_test.cpp src/tcpclass.cpp src/tcpclass.h src/wmvbusclient.cpp src/hostsocket.cpp src/hostsocket.h)
target_include_directories(tcp_tests PRIVATE src)
target_link_libraries(tcp_tests PRIVATE Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_tcp COMMAND tcp_tests)

add_executable(openASC_Controller_v2 WIN32 src/main.cpp)
target_link_libraries(openASC_Controller_v2 PRIVATE controller_ui)
add_executable(controller_ui_tests tests/ui_test.cpp)
target_link_libraries(controller_ui_tests PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_ui COMMAND controller_ui_tests)
set_tests_properties(controller_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 45)
add_test(NAME controller_ui_hidpi COMMAND controller_ui_tests connectedLayout indicatorStatesAndSettingsLayout radioStatusRowsAndColumns)
set_tests_properties(controller_ui_hidpi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 30)
set_tests_properties(controller_tcp PROPERTIES TIMEOUT 45)
add_executable(controller_rotator_tests tests/rotator_test.cpp)
target_link_libraries(controller_rotator_tests PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_rotator COMMAND controller_rotator_tests)
set_tests_properties(controller_rotator PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
add_test(NAME controller_rotator_hidpi COMMAND controller_rotator_tests)
set_tests_properties(controller_rotator_hidpi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 30)
add_executable(controller_preview EXCLUDE_FROM_ALL tests/preview.cpp)
target_link_libraries(controller_preview PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_executable(controller_power_tests tests/power_test.cpp)
target_link_libraries(controller_power_tests PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_power COMMAND controller_power_tests)
set_tests_properties(controller_power PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 40)
add_test(NAME controller_power_hidpi COMMAND controller_power_tests meterWindowAndFreshness legacySettingsRemainLegacy)
set_tests_properties(controller_power_hidpi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 30)
add_executable(controller_window_tests tests/window_test.cpp)
target_link_libraries(controller_window_tests PRIVATE controller_ui Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME controller_windows COMMAND controller_window_tests)
set_tests_properties(controller_windows PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
add_test(NAME controller_windows_hidpi COMMAND controller_window_tests)
set_tests_properties(controller_windows_hidpi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 60)
foreach(runtime_target openASC_Controller_v2 controller_ui_tests controller_rotator_tests controller_preview)
    foreach(asset_directory leds maps)
        add_custom_command(TARGET ${runtime_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/bin/${asset_directory}"
                "$<TARGET_FILE_DIR:${runtime_target}>/${asset_directory}")
    endforeach()
endforeach()
