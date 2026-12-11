add_executable(metro11 WIN32 main.cpp app.cpp tray.cpp watchdog.cpp maximizer.cpp)
target_link_libraries(metro11 PRIVATE metro11_core dwmapi)

target_sources(metro11 PRIVATE keys.cpp)
