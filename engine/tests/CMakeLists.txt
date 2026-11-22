include(FetchContent)

# Pinned release, downloaded once on the first configure into build/_deps.
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# One executable for all engine tests. Add each new test file here.
add_executable(engine_tests
    test_types.cpp
    test_order_book.cpp
    test_book_sync.cpp
)
target_link_libraries(engine_tests PRIVATE engine GTest::gtest_main)
target_compile_options(engine_tests PRIVATE ${ENGINE_WARNINGS})

include(GoogleTest)
gtest_discover_tests(engine_tests)
