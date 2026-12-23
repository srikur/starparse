set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.5.3
        GIT_SHALLOW TRUE
        SYSTEM)
set(DOCTEST_WITH_TESTS OFF)
set(DOCTEST_WITH_MAIN_IN_STATIC_LIB OFF)
set(DOCTEST_NO_INSTALL ON)
FetchContent_MakeAvailable(doctest)
include("${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")

add_executable(starparse_tests
        main.cpp
        test_alias.cpp
        test_bare.cpp
        test_bundle.cpp
        test_container.cpp
        test_container_validation.cpp
        test_custom_parsing.cpp
        test_duplicate_policy.cpp
        test_entry_points.cpp
        test_enum.cpp
        test_errors.cpp
        test_groups.cpp
        test_help_and_version.cpp
        test_infer.cpp
        test_kebab.cpp
        test_name.cpp
        test_parse.cpp
        test_positional_named.cpp
        test_prefill.cpp
        test_separator.cpp
        test_settings.cpp
        test_subcommand_assertions.cpp
        test_subcommands.cpp
        test_validations.cpp
        test_response_files.cpp)
target_link_libraries(starparse_tests PRIVATE starparse::starparse doctest::doctest)
target_compile_definitions(starparse_tests PRIVATE
        STARPARSE_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

# Warning flags depend on the command-line dialect the compiler speaks (GCC/Clang vs
# MSVC/clang-cl), not on the vendor, so key off the frontend variant.
if (CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(starparse_tests PRIVATE /W4 /WX /permissive-)
else ()
    target_compile_options(starparse_tests PRIVATE
            -Wall
            -Wextra
            -Werror
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wdouble-promotion
            -Wcast-align
            -Wcast-qual
            -Wold-style-cast
            -Wzero-as-null-pointer-constant
            -Wnon-virtual-dtor
            -Woverloaded-virtual
            -Wnull-dereference
            -Wimplicit-fallthrough
            -Wswitch-enum
            -Wshadow
            -Wformat=2
            -Wextra-semi
            -Wmissing-declarations
            -Wundef)
endif ()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(starparse_tests PRIVATE
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op
            -Wuseless-cast
            -Wcast-align=strict
    )
    target_compile_options(starparse_tests PRIVATE
            $<$<CONFIG:Debug>:-fanalyzer>
    )

    # MinGW-w64 GCC ships without libasan/libubsan, so the sanitizers are POSIX-only.
    if (NOT WIN32)
        target_compile_options(starparse_tests PRIVATE
                $<$<CONFIG:Debug>:-fsanitize=address,undefined>
                $<$<CONFIG:Debug>:-fno-omit-frame-pointer>
        )

        target_link_options(starparse_tests PRIVATE
                $<$<CONFIG:Debug>:-fsanitize=address,undefined>
        )
    endif ()
endif ()

doctest_discover_tests(starparse_tests)
