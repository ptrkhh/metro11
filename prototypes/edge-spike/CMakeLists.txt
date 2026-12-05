add_library(edge_spike_core STATIC swipe.cpp)
target_include_directories(edge_spike_core PUBLIC .)

add_executable(swipe_test swipe_test.cpp)
target_link_libraries(swipe_test PRIVATE edge_spike_core)
target_include_directories(swipe_test PRIVATE ${PROJECT_SOURCE_DIR}/tests)
add_test(NAME swipe_test COMMAND swipe_test)
