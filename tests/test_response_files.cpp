#include "test_support.hpp"

#include <string>

using namespace StarParse;

namespace {
    struct Args {
        [[=Positional{0}]] std::string first;
        [[=Opt{'p', "num processes"}]] int procs;
        [[=Opt{'t', "num threads"}]] int threads;
    };
}  // namespace

TEST_CASE("response files: non-resp file args are still considered") {
    const auto args = parse_from<Args>({"first", "@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "-p=5"});
    REQUIRE(args);
    CHECK(args->first == "first");
    CHECK(args->threads == 3);
    CHECK(args->procs == 5);
}

TEST_CASE("response files: multiple arg files at once") {
    const auto args =
        parse_from<Args>({"@" STARPARSE_TEST_DATA_DIR "/resp0.txt", "@" STARPARSE_TEST_DATA_DIR "/resp1.txt"});
    REQUIRE(args);
}
