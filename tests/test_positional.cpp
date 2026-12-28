#include "test_support.hpp"

#include <string>
#include <vector>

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

    struct TrailingContainer {
        [[=Positional{0}]] std::string first;
        [[=Positional{1}]] int second;
        [[=Positional{2}]] std::vector<std::string> rest;
    };

    struct BareFields {
        std::string arg1;
        int arg2;
        std::string arg3;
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

    SUBCASE("third and fourth by name, all others by position") {
        const auto args = parse_from<Positionals>({"--arg3=2.5", "--arg4=hello", "string", "5", "255"});
        REQUIRE(args);
        CHECK(args->arg1 == "string");
        CHECK(args->arg2 == 5);
        CHECK(args->arg3 == 2.5f);
        CHECK(args->arg4 == "hello");
        CHECK(args->arg5 == 255);
    }
}

TEST_CASE("positional: option name after the same field was filled by position") {
    const auto args = parse_from<Args>({"hello", "--arg1=bye", "42"});
    REQUIRE(args);
    CHECK(args->arg1 == "bye");
    CHECK(args->arg2 == 42);
}

TEST_CASE("positional: trailing container absorbs remaining values") {
    const std::vector<std::string> expected{"a", "b", "c"};

    SUBCASE("all by position") {
        const auto args = parse_from<TrailingContainer>({"hello", "5", "a", "b", "c"});
        REQUIRE(args);
        CHECK(args->first == "hello");
        CHECK(args->second == 5);
        CHECK(args->rest == expected);
    }

    SUBCASE("preceding field by name") {
        const auto args = parse_from<TrailingContainer>({"--second=5", "hello", "a", "b", "c"});
        REQUIRE(args);
        CHECK(args->first == "hello");
        CHECK(args->second == 5);
        CHECK(args->rest == expected);
    }
}

TEST_CASE("positional: bare fields set by name are skipped") {
    const auto args = parse_from<BareFields>({"--arg2=5", "hello", "world"});
    REQUIRE(args);
    CHECK(args->arg1 == "hello");
    CHECK(args->arg2 == 5);
    CHECK(args->arg3 == "world");
}

TEST_CASE("positional: surplus values are rejected") {
    const auto args = parse_from<Args>({"--arg2=5", "hello", "extra"});
    REQUIRE_FALSE(args);
    REQUIRE(args.errors().size() == 1uz);
    CHECK(args.errors()[0].kind == ErrorKind::UNKNOWN_OPTION);
}
