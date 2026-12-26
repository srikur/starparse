#include "test_support.hpp"

#include <array>
#include <string>
#include <vector>

using namespace StarParse;

namespace {
    struct Args {
        [[=Opt{'v', "Vector test"}]] std::vector<std::string> vec;
        [[=Opt{'a', "Array test"}, =Separator{','}]] std::array<std::string, 4> arr;
    };

    struct RequiredArr {
        [[=Opt{'v', "Vector test"}]] std::vector<std::string> vec;
        [[=Opt{'a', "Array test"}, =Separator{','}, =Required]] std::array<std::string, 4> arr;
    };
}  // namespace

TEST_CASE("container: delimited values fill vectors and arrays") {
    const auto args = parse_from<Args>({"--vec=1,2,3,4", "--arr=1,2,3,4"});
    REQUIRE(args);
    const std::vector<std::string> expected_vec{"1", "2", "3", "4"};
    const std::array<std::string, 4> expected_arr{"1", "2", "3", "4"};
    CHECK(args->vec == expected_vec);
    CHECK(args->arr == expected_arr);
}

TEST_CASE("container: Settings::value_separator sets the default delimiter") {
    constexpr Settings settings{.value_separator = ';'};
    const auto args = parse_from<Args, settings>({"--vec=1;2;3;4", "--arr=1,2,3,4"});
    REQUIRE(args);
    const std::vector<std::string> expected_vec{"1", "2", "3", "4"};
    const std::array<std::string, 4> expected_arr{"1", "2", "3", "4"};
    CHECK(args->vec == expected_vec);
    CHECK(args->arr == expected_arr);
}

TEST_CASE("container: partly filled arrays yield missing value errors") {
    SUBCASE("zero elements specified") {
        constexpr Settings settings{.value_separator = ';'};
        const auto args = parse_from<RequiredArr, settings>({"--vec=1;2;3;4"});
        REQUIRE_FALSE(args);
        const std::vector<std::string> expected_vec{"1", "2", "3", "4"};
        CHECK(args->vec == expected_vec);
        REQUIRE(args.errors().size() == 1uz);
        CHECK(args.errors()[0].kind == ErrorKind::MISSING_REQUIRED);
        CHECK(args.error_message() == "Missing value for required option 'arr'");
    }

    SUBCASE("fewer than capacity elements specified") {
        constexpr Settings settings{.value_separator = ';'};
        const auto args = parse_from<RequiredArr, settings>({"--vec=1;2;3;4", "--arr=1,2"});
        REQUIRE_FALSE(args);
        const std::vector<std::string> expected_vec{"1", "2", "3", "4"};
        CHECK(args->vec == expected_vec);
        REQUIRE(args.errors().size() == 1uz);
        CHECK(args.errors()[0].kind == ErrorKind::MISSING_VALUE);
        CHECK(args.error_message() == "Missing value for argument 'arr'");
    }
}
