add_library(edge_spike_core STATIC swipe.cpp edgy.cpp strip_geometry.cpp pose.cpp)
target_include_directories(edge_spike_core PUBLIC .)
target_link_libraries(edge_spike_core PUBLIC advapi32)

foreach(t swipe_test edgy_test strip_geometry_test pose_test)
    add_executable(${t} ${t}.cpp)
    target_link_libraries(${t} PRIVATE edge_spike_core)
    target_include_directories(${t} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

add_executable(edge-spike main.cpp overlay.cpp)
target_link_libraries(edge-spike PRIVATE edge_spike_core user32 shcore windowsapp CoreMessaging hid)
