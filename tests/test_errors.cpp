#include "test_support.hpp"

using namespace StarParse;

namespace {
    struct Args {
        [[=Opt{'v', "Verbose mode"}]] bool verbose;
        [[=Positional{0}]] int arg1;
    };

    constexpr Settings settings{.allow_repeated_counts = false};
}  // namespace

TEST_CASE("errors: unknown option") {
    const auto args = parse_from<Args, settings>({"--nope"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::UNKNOWN_OPTION);
    CHECK(args.error_message() == "Unexpected argument 'nope'");
}

TEST_CASE("errors: option without value") {
    const auto args = parse_from<Args, settings>({"--arg1"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::MISSING_VALUE);
    CHECK(args.error_message() == "Missing value for argument 'arg1'");
}

TEST_CASE("errors: value that does not parse") {
    const auto args = parse_from<Args, settings>({"abc"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::INVALID_VALUE);
    CHECK(args.error_message() == "Could not parse input 'abc' for argument 'arg1'");
}
