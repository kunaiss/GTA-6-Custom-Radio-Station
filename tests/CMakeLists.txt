# Windows-only checks for code that needs Windows (Media Foundation, Windows' own tags): built and run by CI.
cmake_minimum_required(VERSION 3.20)
project(gta6cr_tests CXX)
add_executable(gta6cr_tests mf_test.cpp ../src/mf_audio.cpp ../src/loudness.cpp ../src/tags.cpp ../src/shell_tags.cpp)
target_compile_features(gta6cr_tests PRIVATE cxx_std_20)
target_compile_definitions(gta6cr_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_libraries(gta6cr_tests PRIVATE mfplat mfreadwrite mfuuid ole32 propsys shell32)

add_executable(gta6cr_menu_tests menu_test.cpp ../src/menu_settings.cpp ../src/menu_ui.cpp)
target_compile_features(gta6cr_menu_tests PRIVATE cxx_std_20)
target_compile_options(gta6cr_menu_tests PRIVATE /utf-8)
target_compile_definitions(gta6cr_menu_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(gta6cr_switch_raster menu_switch_raster_test.cpp)
target_compile_features(gta6cr_switch_raster PRIVATE cxx_std_20)
target_compile_definitions(gta6cr_switch_raster PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(gta6cr_menu_persistence menu_persistence_test.cpp)
target_compile_features(gta6cr_menu_persistence PRIVATE cxx_std_20)
target_compile_options(gta6cr_menu_persistence PRIVATE /utf-8)
target_compile_definitions(gta6cr_menu_persistence PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(gta6cr_menu_persistence PRIVATE user32 gdi32 ole32 windowscodecs)
