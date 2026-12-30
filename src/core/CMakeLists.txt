add_library(metro11_core STATIC files.cpp)
target_include_directories(metro11_core PUBLIC .)

# A unit test: <name>.cpp beside the code, linked to metro11_core, run by CTest.
function(metro11_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE metro11_core)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

metro11_test(files_test)

target_sources(metro11_core PRIVATE settings.cpp)
target_link_libraries(metro11_core PUBLIC windowsapp)
metro11_test(settings_test)

target_sources(metro11_core PRIVATE stock.cpp mode.cpp)
metro11_test(stock_test)
metro11_test(mode_test)

target_sources(metro11_core PRIVATE search_look.cpp)
metro11_test(search_look_test)
find_program(NODE node)   # the script inside the Windhawk mod: only where there is a Node.js, as on GitHub
if(NODE)
    add_test(NAME search_look_script_test COMMAND ${NODE} ${PROJECT_SOURCE_DIR}/src/mod/search-look.test.js)
endif()

target_sources(metro11_core PRIVATE system.cpp taskbar.cpp)
add_executable(system_check system_check.cpp)
target_link_libraries(system_check PRIVATE metro11_core)

target_sources(metro11_core PRIVATE crash_loop.cpp)
metro11_test(crash_loop_test)

target_sources(metro11_core PRIVATE window_rules.cpp)
metro11_test(window_rules_test)

target_sources(metro11_core PRIVATE edge_swipe.cpp edge_geometry.cpp)
metro11_test(edge_swipe_test)
metro11_test(edge_geometry_test)

target_sources(metro11_core PRIVATE hot_corner.cpp)
metro11_test(hot_corner_test)

metro11_test(key_hold_test)   # all of it is in key_hold.h

target_sources(metro11_core PRIVATE charms_layout.cpp)
metro11_test(charms_layout_test)

target_sources(metro11_core PRIVATE start_palette.cpp)
metro11_test(start_palette_test)

target_sources(metro11_core PRIVATE start_layout.cpp)
metro11_test(start_layout_test)

target_sources(metro11_core PRIVATE layout_edit.cpp)
metro11_test(layout_edit_test)

target_sources(metro11_core PRIVATE start_grid.cpp)
metro11_test(start_grid_test)

target_sources(metro11_core PRIVATE tile_color.cpp)
metro11_test(tile_color_test)

target_sources(metro11_core PRIVATE pan_velocity.cpp)
metro11_test(pan_velocity_test)

target_sources(metro11_core PRIVATE start_corner.cpp)
metro11_test(start_corner_test)

target_sources(metro11_core PRIVATE launch_wait.cpp)
metro11_test(launch_wait_test)
metro11_test(search_opening_test)   # all of it is in search_opening.h

target_sources(metro11_core PRIVATE drop_target.cpp)
metro11_test(drop_target_test)

target_sources(metro11_core PRIVATE zoom_layout.cpp)
metro11_test(zoom_layout_test)

target_sources(metro11_core PRIVATE app_order.cpp)
metro11_test(app_order_test)

target_sources(metro11_core PRIVATE page_swipe.cpp)
metro11_test(page_swipe_test)

target_sources(metro11_core PRIVATE seen_apps.cpp)
metro11_test(seen_apps_test)

target_sources(metro11_core PRIVATE recent_windows.cpp)
metro11_test(recent_windows_test)

target_sources(metro11_core PRIVATE drop_place.cpp)
metro11_test(drop_place_test)

target_sources(metro11_core PRIVATE glide.cpp)
metro11_test(glide_test)

target_sources(metro11_core PRIVATE tray_icons.cpp)
metro11_test(tray_icons_test)

target_sources(metro11_core PRIVATE icon_box.cpp)
metro11_test(icon_box_test)

metro11_test(win_tap_test)   # all of it is in win_tap.h
metro11_test(network_speed_test)   # all of it is in network_speed.h
metro11_test(icon_asking_test)   # all of it is in icon_asking.h
metro11_test(foreground_news_test)   # the same

target_sources(metro11_core PRIVATE toast.cpp tile_turns.cpp)
metro11_test(toast_test)
metro11_test(tile_turns_test)

target_sources(metro11_core PRIVATE menu_rows.cpp)
metro11_test(menu_rows_test)
