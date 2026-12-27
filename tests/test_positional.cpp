#include "test_support.hpp"

#include <string>

using namespace StarParse;

namespace {
    struct Args {
        [[=Positional{0}]] std::string arg1;
        [[=Opt{'v', "Verbose mode"}]] bool verbose;
        [[=Positional{1}]] int arg2;
    };

    struct Positionals {
        [[=Positional{0}]] std::string arg1;
        [[=Positional{1}]] int arg2;
        [[=Positional{2}]] float arg3;
        [[=Positional{3}]] std::optional<std::string> arg4;
        [[=Positional{4}]] uint8_t arg5;
    };
}  // namespace

TEST_CASE("positional: filled in order around options") {
    const auto args = parse_from<Args>({"hello", "-v", "42"});
    REQUIRE(args);
    CHECK(args->arg1 == "hello");
    CHECK(args->verbose);
    CHECK(args->arg2 == 42);
}

TEST_CASE("positional: also addressable by field name") {
    const auto args = parse_from<Args>({"--arg1", "hello", "--arg2", "42"});
    REQUIRE(args);
    CHECK(args->arg1 == "hello");
    CHECK_FALSE(args->verbose);
    CHECK(args->arg2 == 42);
}

TEST_CASE("positional: correct assignment when another positional is set by option name") {
    SUBCASE("second by name, followed by first by position") {
        const auto args = parse_from<Positionals>({"--arg2=35", "hello"});
        REQUIRE(args);
        CHECK(args->arg1 == "hello");
        CHECK(args->arg2 == 35);
    }

    SUBCASE("two by name, followed by one by position") {
        const auto args = parse_from<Positionals>({"--arg2=35", "--arg3", "3.4", "hello"});
        REQUIRE(args);
        CHECK(args->arg1 == "hello");
        CHECK(args->arg2 == 35);
        CHECK(args->arg3 == 3.4f);
    }

    SUBCASE("first and last by name, second and third by position") {
        const auto args = parse_from<Positionals>({"--arg5=128", "--arg1=hello", "42", "3.14"});
        REQUIRE(args);
        CHECK(args->arg1 == "hello");
        CHECK(args->arg2 == 42);
        CHECK(args->arg3 == 3.14f);
        CHECK(args->arg5 == 128);
    }
}
