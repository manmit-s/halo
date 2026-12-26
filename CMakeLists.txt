cmake_minimum_required(VERSION 3.22)

project(halo VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 Network DBus Test)
qt_standard_project_setup(REQUIRES 6.5)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3 libspa-0.2)

enable_testing()

add_library(loq_core STATIC
    src/core/Packet.h
    src/core/Packet.cpp
    src/core/State.h
    src/core/State.cpp
    src/core/StateStore.h
    src/core/StateStore.cpp
    src/core/HidTransport.h
    src/core/HidTransport.cpp
    src/core/RgbController.h
    src/core/RgbController.cpp
    src/core/AmbientSampler.h
    src/core/AmbientSampler.cpp
)
target_include_directories(loq_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(loq_core PUBLIC Qt6::Core PkgConfig::HIDAPI)
target_compile_options(loq_core PRIVATE -Wall -Wextra -Wpedantic)

add_library(loq_daemon STATIC
    src/daemon/DbusService.h
    src/daemon/DbusService.cpp
    src/daemon/SleepMonitor.h
    src/daemon/SleepMonitor.cpp
    src/daemon/AmbientSupervisor.h
    src/daemon/AmbientSupervisor.cpp
)
target_include_directories(loq_daemon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(loq_daemon PUBLIC loq_core Qt6::Core Qt6::DBus)
target_compile_options(loq_daemon PRIVATE -Wall -Wextra -Wpedantic)

qt_add_executable(halo
    src/main.cpp
    src/gui/DaemonClient.h
    src/gui/DaemonClient.cpp
    src/gui/TrayController.h
    src/gui/TrayController.cpp
)

set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(halo
    URI Halo
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/components/GlassCard.qml
        qml/components/PillButton.qml
        qml/components/KeyboardHero.qml
        qml/components/HsvColorWheel.qml
        qml/components/EffectGlyph.qml
        qml/components/AuroraBackdrop.qml
        qml/components/AmbientBars.qml
        qml/components/ProfilesBar.qml
    RESOURCES
        packaging/io.github.halo.png
)

target_link_libraries(halo PRIVATE
    loq_daemon
    loq_core
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::DBus
)
target_compile_options(halo PRIVATE -Wall -Wextra -Wpedantic)

qt_add_executable(halo-ambient
    src/ambient/main.cpp
    src/ambient/PortalCapture.h
    src/ambient/PortalCapture.cpp
)
target_include_directories(halo-ambient PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(halo-ambient PRIVATE
    loq_core
    Qt6::Core
    Qt6::DBus
    PkgConfig::PIPEWIRE
)
target_compile_options(halo-ambient PRIVATE -Wall -Wextra -Wpedantic)

qt_add_executable(tst_packet
    tests/tst_packet.cpp
)
target_link_libraries(tst_packet PRIVATE loq_core Qt6::Test Qt6::Core)
target_compile_options(tst_packet PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME tst_packet COMMAND tst_packet)

qt_add_executable(tst_state
    tests/tst_state.cpp
)
target_link_libraries(tst_state PRIVATE loq_core Qt6::Test Qt6::Core)
target_compile_options(tst_state PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME tst_state COMMAND tst_state)

qt_add_executable(tst_controller
    tests/tst_controller.cpp
)
target_link_libraries(tst_controller PRIVATE loq_core Qt6::Test Qt6::Core)
target_compile_options(tst_controller PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME tst_controller COMMAND tst_controller)

qt_add_executable(tst_ambient
    tests/tst_ambient.cpp
)
target_link_libraries(tst_ambient PRIVATE loq_core Qt6::Test Qt6::Core)
target_compile_options(tst_ambient PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME tst_ambient COMMAND tst_ambient)
