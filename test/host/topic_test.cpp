// Host-side test for the MQTT topics built with the run-time prefix.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/topic_test test/host/topic_test.cpp && /tmp/topic_test

#include <cstdio>
#include <cstring>
#include "../../src/mqtt/topic.h"

using namespace comfoair;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

int main() {
  char buf[topic::SIZE];

  TEST("default prefix: the topics the firmware always used");
  {
    CHECK(strcmp(topic::prefix(), "comfoair") == 0);
    CHECK(strcmp(topic::state(buf, sizeof(buf), "fan_speed"), "comfoair/fan_speed") == 0);
    CHECK(strcmp(topic::state(buf, sizeof(buf), "remaining_days_filter_replacement"),
                 "comfoair/remaining_days_filter_replacement") == 0);
    CHECK(strcmp(topic::command(buf, sizeof(buf), "ventilation_level_2"),
                 "comfoair/commands/ventilation_level_2") == 0);
    CHECK(strcmp(topic::command(buf, sizeof(buf), "publish_performance"),
                 "comfoair/commands/publish_performance") == 0);
    CHECK(topic::state(buf, sizeof(buf), "x") == buf);
  }

  TEST("setPrefix: copied, NULL / empty = default, cut at 32");
  {
    char src[16] = "home/mvhr";
    topic::setPrefix(src);
    src[0] = 'X';   // the prefix is a copy
    CHECK(strcmp(topic::prefix(), "home/mvhr") == 0);
    CHECK(strcmp(topic::state(buf, sizeof(buf), "fan_speed"), "home/mvhr/fan_speed") == 0);
    CHECK(strcmp(topic::command(buf, sizeof(buf), "auto"), "home/mvhr/commands/auto") == 0);

    topic::setPrefix(NULL);
    CHECK(strcmp(topic::prefix(), "comfoair") == 0);
    topic::setPrefix("other");
    topic::setPrefix("");
    CHECK(strcmp(topic::prefix(), "comfoair") == 0);

    char longp[60];
    memset(longp, 'p', 59);
    longp[59] = '\0';
    topic::setPrefix(longp);
    CHECK(strlen(topic::prefix()) == topic::PREFIX_LEN);
  }

  TEST("a 32-character prefix with the longest name fits in SIZE");
  {
    char p32[33];
    memset(p32, 'p', 32);
    p32[32] = '\0';
    topic::setPrefix(p32);
    char name[topic::NAME_LEN + 1];
    memset(name, 'n', topic::NAME_LEN);
    name[topic::NAME_LEN] = '\0';

    topic::command(buf, sizeof(buf), name);
    CHECK(strlen(buf) == 32 + strlen("/commands/") + topic::NAME_LEN);
    CHECK(strncmp(buf, p32, 32) == 0);
    CHECK(strcmp(buf + 32, "/commands/nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn") == 0);
    topic::state(buf, sizeof(buf), name);
    CHECK(strlen(buf) == 32 + 1 + topic::NAME_LEN);
    CHECK(strcmp(topic::nameOf(buf), name) == 0);
  }

  TEST("too small buffer: cut and terminated, nothing written past the end");
  {
    topic::setPrefix("comfoair");
    const size_t small = 12;   // the buffer size passed, 8 guard bytes after it
    char area[small + 8];
    memset(area, 'G', sizeof(area));
    topic::state(area, small, "fan_speed");
    CHECK(strcmp(area, "comfoair/fa") == 0);
    for (size_t i = small; i < sizeof(area); i++) CHECK(area[i] == 'G');

    memset(area, 'G', sizeof(area));
    topic::command(area, small, "ventilation_level_3");
    CHECK(strcmp(area, "comfoair/co") == 0);
    for (size_t i = small; i < sizeof(area); i++) CHECK(area[i] == 'G');

    char one[1] = { 'x' };
    topic::state(one, 1, "fan_speed");
    CHECK(one[0] == '\0');
    CHECK(strcmp(topic::state(NULL, 10, "a"), "") == 0);
    CHECK(strcmp(topic::command(buf, 0, "a"), "") == 0);
    CHECK(strcmp(topic::state(buf, sizeof(buf), NULL), "comfoair/") == 0);
  }

  TEST("nameOf: the part after '<prefix>/', NULL for another prefix");
  {
    topic::setPrefix("comfoair");
    CHECK(strcmp(topic::nameOf("comfoair/fan_speed"), "fan_speed") == 0);
    CHECK(strcmp(topic::nameOf("comfoair/commands/auto"), "commands/auto") == 0);
    CHECK(strcmp(topic::nameOf("comfoair/"), "") == 0);
    CHECK(topic::nameOf("comfoair") == NULL);
    CHECK(topic::nameOf("comfoairx/fan_speed") == NULL);
    CHECK(topic::nameOf("comfo/fan_speed") == NULL);
    CHECK(topic::nameOf("other/fan_speed") == NULL);
    CHECK(topic::nameOf("") == NULL);
    CHECK(topic::nameOf(NULL) == NULL);

    topic::setPrefix("home/mvhr");
    CHECK(strcmp(topic::nameOf("home/mvhr/supply_fan_duty"), "supply_fan_duty") == 0);
    CHECK(topic::nameOf("home/fan_speed") == NULL);
    CHECK(topic::nameOf("comfoair/fan_speed") == NULL);
    topic::setPrefix("comfoair");
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
