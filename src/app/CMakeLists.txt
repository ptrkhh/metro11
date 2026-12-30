add_executable(metro11 WIN32 main.cpp app.cpp tray.cpp watchdog.cpp maximizer.cpp)
target_link_libraries(metro11 PRIVATE metro11_core dwmapi)

target_sources(metro11 PRIVATE keys.cpp typing.cpp)

target_sources(metro11 PRIVATE ui.cpp status.cpp actions.cpp charms.cpp program_icons.cpp touch_keyboard.cpp)
target_link_libraries(metro11 PRIVATE d3d11 d2d1 dwrite CoreMessaging shcore iphlpapi)

target_sources(metro11 PRIVATE edges.cpp raw_touch.cpp)
target_link_libraries(metro11 PRIVATE hid)

target_sources(metro11 PRIVATE corners.cpp)

target_sources(metro11 PRIVATE pane.cpp)
target_compile_definitions(metro11 PRIVATE METRO11_VERSION="${PROJECT_VERSION}")

target_sources(metro11 PRIVATE power.cpp)
target_link_libraries(metro11 PRIVATE powrprof)

target_sources(metro11 PRIVATE apps.cpp new_apps.cpp)
target_link_libraries(metro11 PRIVATE propsys)

target_sources(metro11 PRIVATE start.cpp start_edit.cpp start_view.cpp start_zoom.cpp start_background.cpp start_tip.cpp name_box.cpp scroller.cpp turn.cpp apps_view.cpp apps_page.cpp)
target_sources(metro11 PRIVATE layout_files.cpp)

target_sources(metro11 PRIVATE launch.cpp splash.cpp window_picture.cpp search_flip.cpp panel_place.cpp)

target_sources(metro11 PRIVATE windows.cpp picture.cpp card.cpp switcher.cpp snap.cpp attention.cpp)
target_link_libraries(metro11 PRIVATE dcomp)

target_sources(metro11 PRIVATE menu.cpp account.cpp images.cpp tray_host.cpp)
target_link_libraries(metro11 PRIVATE windowscodecs shlwapi)

target_sources(metro11 PRIVATE notifications.cpp live_tiles.cpp)
target_link_libraries(metro11 PRIVATE winsqlite3)
