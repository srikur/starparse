#include "test_support.hpp"

#include <string>

using namespace StarParse;

namespace {
    struct Args {
        [[=Positional{0}]] std::string first;
        [[=Opt{'p', "num processes"}]] int procs;
        [[=Opt{'t', "num threads"}]] int threads;
    };

    constexpr Settings settings{.allow_response_files = true};
}  // namespace

TEST_CASE("response files: non-resp file args are still considered") {
    const auto args = parse_from<Args, settings>({"first", "@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "-p=5"});
    REQUIRE(args);
    CHECK(args->first == "first");
    CHECK(args->threads == 3);
    CHECK(args->procs == 5);
}

TEST_CASE("response files: multiple arg files at once") {
    const auto args = parse_from<Args, settings>(
        {"@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "@" STARPARSE_TEST_DATA_DIR "/resp1.txt"});
    REQUIRE(args);
}

TEST_CASE("response files: setting is honored") {
    const auto args =
        parse_from<Args, {.allow_response_files = false}>({"first", "@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "-p=5"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::UNKNOWN_OPTION);
    CHECK(args.error_message() == "Unexpected argument '@" STARPARSE_TEST_DATA_DIR "/resp0.txt'");
}

TEST_CASE("response files: @@ serves as escape when enabled") {
    const auto args =
        parse_from<Args, {.allow_response_files = true}>({"first", "@@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "-p=5"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::UNKNOWN_OPTION);
    CHECK(args.error_message() == "Unexpected argument '@" STARPARSE_TEST_DATA_DIR "/resp0.txt'");
}
