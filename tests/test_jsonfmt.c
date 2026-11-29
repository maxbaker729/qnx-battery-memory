#include <math.h>
#include <string.h>

#include "jsonfmt.h"
#include "test.h"

TEST(json_number_finite) {
    char b[32];
    json_num(b, sizeof b, 3.14159, 2);
    CHECK(strcmp(b, "3.14") == 0);
}

TEST(json_number_not_finite_is_null) {
    char b[32];
    json_num(b, sizeof b, NAN, 3);
    CHECK(strcmp(b, "null") == 0);
    json_num(b, sizeof b, INFINITY, 3);
    CHECK(strcmp(b, "null") == 0);
}

TEST(json_string_escapes) {
    char b[64];
    json_str(b, sizeof b, "say \"hi\"\\ \n");
    CHECK(strcmp(b, "\"say \\\"hi\\\"\\\\ \\n\"") == 0);
}
