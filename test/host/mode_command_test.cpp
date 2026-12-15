// Host-side test for the auto / manual mode command rules in ModeCommand.
//
// Build and run from the repository root (no PlatformIO needed):
//   g++ -std=c++11 -Wall -Wextra -o /tmp/mode_test test/host/mode_command_test.cpp && /tmp/mode_test

#include <cstdio>
#include "../../src/comfoair/mode_command.h"

using comfoair::ModeCommand;
typedef ModeCommand M;

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

// Sends the frames of an AUTO command starting at t; returns the time of the last frame.
static unsigned long sendAutoFrames(M& m, unsigned long t) {
  CHECK(m.tick(t) == M::SEND_MANUAL_MODE_OFF);
  CHECK(m.tick(t + 1) == M::NONE);
  CHECK(m.tick(t + M::FRAME_GAP_MS - 1) == M::NONE);
  CHECK(m.tick(t + M::FRAME_GAP_MS) == M::SEND_SPEED_OVERRIDE_OFF);
  return t + M::FRAME_GAP_MS;
}

int main() {
  TEST("idle: nothing to do");
  {
    M m;
    CHECK(m.tick(0) == M::NONE);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(!m.pending());
  }

  TEST("auto: manual mode off first, speed override off 300 ms later, then poll, confirmed");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 1000);
    CHECK(m.tick(last + M::POLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::POLL_AFTER_MS + 1) == M::NONE);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
    CHECK(!m.pending());
    CHECK(m.tick(last + M::DEADLINE_MS) == M::NONE);
  }

  TEST("auto: unit broadcasts auto before the poll - confirmed, no poll needed");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::NONE);
  }

  TEST("auto: a report between the two frames never confirms");
  {
    M m;
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);  // second frame still to send
    CHECK(m.pending());
    CHECK(m.tick(M::FRAME_GAP_MS) == M::SEND_SPEED_OVERRIDE_OFF);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
  }

  TEST("auto from manual mode: unit ends in a temporary speed -> re-sent, then confirmed");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);  // before the poll: transitional
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);  // the unit's answer to the poll
    CHECK(m.tick(last + M::DEADLINE_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
    CHECK(m.resends() == 1);
    CHECK(m.lastReport() == M::MODE_UNKNOWN);  // old report forgotten
    last = sendAutoFrames(m, last + M::DEADLINE_MS + 10);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
  }

  TEST("auto: a report from before the poll alone never triggers a re-send");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);  // no answer to either poll
    CHECK(!m.pending());
  }

  TEST("auto: still manual after 2 re-sends -> give up");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long t = 0;
    for (int i = 0; i < M::MAX_RESENDS; i++) {
      unsigned long last = sendAutoFrames(m, t);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
      t = last + M::DEADLINE_MS + 5;
    }
    unsigned long last = sendAutoFrames(m, t);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::GIVE_UP);
    CHECK(m.lastReport() == M::MODE_MANUAL);
    CHECK(!m.pending());
    CHECK(m.tick(last + M::DEADLINE_MS + 5000) == M::NONE);
  }

  TEST("auto: no report from the unit -> unconfirmed, nothing re-sent");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);  // asked once more
    CHECK(m.tick(last + M::REPOLL_AFTER_MS + 1) == M::NONE);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);
    CHECK(m.tick(last + M::DEADLINE_MS + 1) == M::NONE);
  }

  TEST("auto: first poll lost, answer to the second one counts");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
  }

  TEST("auto: the unit answered the first poll, no second poll");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::NONE);
  }

  TEST("auto: unit reports a boost or away timer -> blocked, nothing re-sent");
  {
    const uint8_t timers[] = { M::MODE_BOOST, M::MODE_AWAY, 42 };
    for (unsigned i = 0; i < sizeof(timers); i++) {
      M m;
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(timers[i]) == M::NO_EVENT);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::BLOCKED);
      CHECK(m.lastReport() == timers[i]);
      CHECK(!m.pending());
    }
  }

  TEST("manual: one frame, confirmed by mode 5");
  {
    M m;
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(500) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(500 + M::FRAME_GAP_MS) == M::NONE);  // no second frame
    CHECK(m.tick(500 + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::CONFIRMED);
  }

  TEST("manual: unit still in auto (255 or temporary speed) after the poll -> re-sent");
  {
    const uint8_t still[] = { M::MODE_AUTO, M::MODE_TEMP_SPEED };
    for (unsigned i = 0; i < sizeof(still); i++) {
      M m;
      m.start(M::TARGET_MANUAL);
      CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
      CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(still[i]) == M::NO_EVENT);
      CHECK(m.tick(M::DEADLINE_MS) == M::RESEND);
      CHECK(m.tick(M::DEADLINE_MS + 1) == M::SEND_MANUAL_MODE_ON);
      CHECK(m.onUnitMode(M::MODE_MANUAL) == M::CONFIRMED);
    }
  }

  TEST("manual: wanted mode reported after a wrong one -> confirmed, no re-send");
  {
    M m;
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::CONFIRMED);
    CHECK(m.tick(M::DEADLINE_MS) == M::NONE);
  }

  TEST("cancel: a newer command took over, nothing more is sent");
  {
    M m;
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    m.cancel();
    CHECK(m.tick(M::FRAME_GAP_MS) == M::NONE);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(m.tick(M::DEADLINE_MS * 2) == M::NONE);
  }

  TEST("start while pending: the new command replaces the old one");
  {
    M m;
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    m.start(M::TARGET_MANUAL);
    CHECK(m.target() == M::TARGET_MANUAL);
    CHECK(m.tick(10) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);  // the old target no longer confirms
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::CONFIRMED);
  }

  TEST("re-send counter restarts with a new command");
  {
    M m;
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    m.onUnitMode(M::MODE_AUTO);
    CHECK(m.tick(M::DEADLINE_MS) == M::RESEND);
    CHECK(m.resends() == 1);
    m.start(M::TARGET_MANUAL);
    CHECK(m.resends() == 0);
  }

  TEST("millis() wrap-around");
  {
    M m;
    unsigned long t = 0xFFFFFFFFUL - 100;  // frames and deadline straddle the wrap
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(t) == M::SEND_MANUAL_MODE_OFF);
    CHECK(m.tick(t + 50) == M::NONE);
    unsigned long last = t + M::FRAME_GAP_MS;  // wrapped
    CHECK(m.tick(last) == M::SEND_SPEED_OVERRIDE_OFF);
    CHECK(m.tick(last + M::POLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    m.onUnitMode(M::MODE_MANUAL);
    CHECK(m.tick(last + M::DEADLINE_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
  }

  TEST("mode names");
  {
    CHECK(M::modeFromName("auto") == M::MODE_AUTO);
    CHECK(M::modeFromName("limited_manual") == M::MODE_TEMP_SPEED);
    CHECK(M::modeFromName("unlimited_manual") == M::MODE_MANUAL);
    CHECK(M::modeFromName("unlimited_manu") == M::MODE_MANUAL);  // truncated by firmware < 1.6.0
    CHECK(M::modeFromName("boost") == M::MODE_BOOST);
    CHECK(M::modeFromName("away") == M::MODE_AWAY);
    CHECK(M::modeFromName("") == M::MODE_UNKNOWN);
    CHECK(M::modeFromName("manual") == M::MODE_UNKNOWN);
    CHECK(M::modeFromName(0) == M::MODE_UNKNOWN);
    const uint8_t all[] = { M::MODE_AUTO, M::MODE_TEMP_SPEED, M::MODE_MANUAL, M::MODE_BOOST, M::MODE_AWAY };
    for (unsigned i = 0; i < sizeof(all); i++) {
      CHECK(M::modeFromName(M::modeName(all[i])) == all[i]);
    }
    CHECK(M::modeName(42) == 0);
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
