#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>
#include <sanitizer.h>

TEST_CASE("just_example") { CHECK(4 == 4); }
