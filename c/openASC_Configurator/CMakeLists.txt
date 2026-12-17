cmake_minimum_required(VERSION 3.16)
project(openASC_Configurator LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/ui")
find_package(Qt6 REQUIRED COMPONENTS Widgets Network SerialPort Test)
add_library(configurator_ui STATIC
    appearance.qrc
    src/appearance.cpp src/appearance.h
    src/serialports.cpp src/serialports.h
    src/mainwindowimpl.cpp src/mainwindowimpl.h
    src/generic.cpp src/generic.h
    src/bandclass.cpp src/bandclass.h
    src/sequencerclass.cpp src/sequencerclass.h
    src/radiointerfaceclass.cpp src/radiointerfaceclass.h
    src/commclass.cpp src/commclass.h
    src/firmwareupdate.cpp src/firmwareupdate.h
    src/busupdate.cpp src/busupdate.h src/busprogress.h
    src/busscan.cpp src/busscan.h
    src/rxantennaclass.cpp src/rxantennaclass.h
    src/submenuimpl.cpp src/submenuimpl.h
    src/external_input.cpp src/external_input.h
    src/settings.cpp src/settings.h
    src/rotatorclass.cpp src/rotatorclass.h
    src/configdocument.cpp src/configdocument.h
    src/readback.cpp src/readback.h
)
target_include_directories(configurator_ui PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/configurator_ui_autogen/include")
target_link_libraries(configurator_ui PUBLIC Qt6::Widgets Qt6::Network Qt6::SerialPort)
if(MINGW)
    target_compile_options(configurator_ui PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
set_property(SOURCE src/mainwindowimpl.cpp src/submenuimpl.cpp src/main.cpp tests/configurator_test.cpp APPEND PROPERTY
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/mainwindow.ui;${CMAKE_CURRENT_SOURCE_DIR}/ui/submenu.ui")
add_executable(openASC_Configurator WIN32 src/main.cpp)
target_link_libraries(openASC_Configurator PRIVATE configurator_ui)
add_executable(configurator_preview EXCLUDE_FROM_ALL tools/preview.cpp)
target_link_libraries(configurator_preview PRIVATE configurator_ui)
file(GLOB CONFIGURATOR_ICONS "${CMAKE_CURRENT_SOURCE_DIR}/bin/*.ico")
foreach(icon ${CONFIGURATOR_ICONS})
    add_custom_command(TARGET openASC_Configurator POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${icon}" "$<TARGET_FILE_DIR:openASC_Configurator>")
endforeach()
enable_testing()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/configurator_test.cpp")
    enable_language(C)
    add_library(gateway_sim STATIC ../../uC/front_panel/gateway.c ../../uC/wmv_bus/protocol.c
        ../../uC/bootloader/general_io.c ../../uC/bootloader/bus_pages.c ../../uC/bootloader/update.c
        ../../tests/wmv_update/gateway_test.c ../../tests/wmv_update/scan_sim.c
        ../../uC/front_panel/bus_scan.c)
    target_include_directories(gateway_sim PRIVATE ../../uC)
    target_compile_definitions(gateway_sim PRIVATE OPENASC_GENERAL_IO=0x10 WMV_UPDATE_PROTOTYPE OPENASC_WMV_V2)
    add_executable(gateway_tests tests/busupdate_test.cpp)
    target_link_libraries(gateway_tests PRIVATE configurator_ui gateway_sim Qt6::Test)
    add_test(NAME bus_update COMMAND gateway_tests)
    set_tests_properties(bus_update PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    add_executable(firmware_tests tests/firmwareupdate_test.cpp tests/firmware_loader_sim.c
        ../../uC/bootloader/update.c ../../uC/bootloader/loader.c)
    target_compile_definitions(firmware_tests PRIVATE "$<$<COMPILE_LANGUAGE:C>:BOARD=FW_FRONT>")
    target_link_libraries(firmware_tests PRIVATE configurator_ui Qt6::Test)
    add_test(NAME firmware_update COMMAND firmware_tests)
    set_tests_properties(firmware_update PROPERTIES TIMEOUT 90)
    add_executable(configurator_tests tests/configurator_test.cpp)
    target_link_libraries(configurator_tests PRIVATE configurator_ui Qt6::Test)
    if(WIN32)
        target_link_libraries(configurator_tests PRIVATE advapi32)
    endif()
    target_compile_definitions(configurator_tests PRIVATE OPENASC_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/../..")
    add_test(NAME configurator COMMAND configurator_tests)
    set_tests_properties(configurator PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
    add_test(NAME configurator_ui_hidpi COMMAND configurator_tests compactFieldsAndCompletePages
        fullReadGuiIniAndWriteRoundTrip radioPowerAndStatusFeatures)
    set_tests_properties(configurator_ui_hidpi PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 60)
endif()
