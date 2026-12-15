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

// A unit that reports PDO 56 (the normal case): seen once before the command.
static void unitReportsManualFlag(M& m, bool manual) {
  CHECK(m.onManualMode(manual) == M::NO_EVENT);
  CHECK(m.manualPdoSeen());
}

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
    CHECK(!m.manualPdoSeen());
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.manualPdoSeen());
    CHECK(!m.pending());
  }

  // ==========================================================================
  // Unit that reports PDO 56 (manual mode flag)
  // ==========================================================================

  TEST("auto: manual mode off first, speed override off 300 ms later, poll, confirmed by both values");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 1000);
    CHECK(m.tick(last + M::POLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::POLL_AFTER_MS + 1) == M::NONE);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);   // manual flag still to come
    CHECK(m.pending());
    CHECK(m.onManualMode(false) == M::CONFIRMED);
    CHECK(!m.pending());
    CHECK(m.tick(last + M::DEADLINE_MS) == M::NONE);
  }

  TEST("auto: the two values in the other order");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    sendAutoFrames(m, 0);
    CHECK(m.onManualMode(false) == M::NO_EVENT);        // preset timer still to come
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
  }

  TEST("auto: unit broadcasts both before the poll - confirmed, no poll needed");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::NONE);
  }

  TEST("auto: reports between the two frames never confirm");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);   // second frame still to send
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.pending());
    CHECK(m.tick(M::FRAME_GAP_MS) == M::SEND_SPEED_OVERRIDE_OFF);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);   // the earlier flag report does not count
    CHECK(m.onManualMode(false) == M::CONFIRMED);
  }

  TEST("auto: manual flag off but a speed override still runs -> re-sent, then confirmed");
  {
    const uint8_t still[] = { M::MODE_TEMP_SPEED, M::MODE_MANUAL };
    for (unsigned i = 0; i < sizeof(still); i++) {
      M m;
      unitReportsManualFlag(m, true);
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.onUnitMode(still[i]) == M::NO_EVENT);      // before the poll: transitional
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onManualMode(false) == M::NO_EVENT);
      CHECK(m.onUnitMode(still[i]) == M::NO_EVENT);      // the unit's answer to the poll
      CHECK(m.lastReport() == still[i]);
      CHECK(m.manualReport() == M::FLAG_AUTO);
      CHECK(m.tick(last + M::DEADLINE_MS - 1) == M::NONE);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
      CHECK(m.resends() == 1);
      CHECK(m.lastReport() == M::MODE_UNKNOWN);          // old reports forgotten
      CHECK(m.manualReport() == M::FLAG_UNKNOWN);
      last = sendAutoFrames(m, last + M::DEADLINE_MS + 10);
      CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);  // the flag from the first attempt is forgotten too
      CHECK(m.onManualMode(false) == M::CONFIRMED);
    }
  }

  TEST("auto: manual flag still on after the poll -> re-sent, whatever the preset timer says");
  {
    const uint8_t presets[] = { M::MODE_AUTO, M::MODE_TEMP_SPEED, M::MODE_MANUAL, M::MODE_BOOST };
    for (unsigned i = 0; i < sizeof(presets); i++) {
      M m;
      unitReportsManualFlag(m, true);
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(presets[i]) == M::NO_EVENT);
      CHECK(m.onManualMode(true) == M::NO_EVENT);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
    }
  }

  TEST("auto: reports from before the poll alone never trigger a re-send");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
    CHECK(m.onManualMode(true) == M::NO_EVENT);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);  // no answer to either poll
    CHECK(!m.pending());
  }

  TEST("auto: still manual after 2 re-sends -> give up");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long t = 0;
    for (int i = 0; i < M::MAX_RESENDS; i++) {
      unsigned long last = sendAutoFrames(m, t);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onManualMode(true) == M::NO_EVENT);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
      t = last + M::DEADLINE_MS + 5;
    }
    unsigned long last = sendAutoFrames(m, t);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(true) == M::NO_EVENT);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::GIVE_UP);
    CHECK(m.manualReport() == M::FLAG_MANUAL);
    CHECK(m.lastReport() == M::MODE_TEMP_SPEED);
    CHECK(!m.pending());
    CHECK(m.tick(last + M::DEADLINE_MS + 5000) == M::NONE);
  }

  TEST("auto: no report from the unit -> asked once more, unconfirmed, nothing re-sent");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS + 1) == M::NONE);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);
    CHECK(m.tick(last + M::DEADLINE_MS + 1) == M::NONE);
  }

  TEST("auto: one of the two answers missing -> asked once more; still missing -> unconfirmed");
  {
    {
      M m;  // the manual flag answer is lost
      unitReportsManualFlag(m, true);
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
      CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);  // the stale "manual" is no evidence
    }
    {
      M m;  // the preset timer answer is lost
      unitReportsManualFlag(m, true);
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onManualMode(false) == M::NO_EVENT);
      CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);
    }
  }

  TEST("auto: first poll lost, answers to the second one count");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(true) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
  }

  TEST("auto: the unit answered the first poll in full, no second poll");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::NONE);
  }

  TEST("auto: unit reports a boost or away timer -> blocked, nothing re-sent");
  {
    const uint8_t timers[] = { M::MODE_BOOST, M::MODE_AWAY, 42 };
    for (unsigned i = 0; i < sizeof(timers); i++) {
      M m;
      unitReportsManualFlag(m, true);
      m.start(M::TARGET_AUTO);
      unsigned long last = sendAutoFrames(m, 0);
      CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(timers[i]) == M::NO_EVENT);
      CHECK(m.onManualMode(false) == M::NO_EVENT);
      CHECK(m.tick(last + M::DEADLINE_MS) == M::BLOCKED);
      CHECK(m.lastReport() == timers[i]);
      CHECK(!m.pending());
    }
  }

  TEST("manual: one frame, confirmed by the manual flag");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(500) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(500 + M::FRAME_GAP_MS) == M::NONE);  // no second frame
    CHECK(m.tick(500 + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
    CHECK(!m.pending());
  }

  TEST("manual: preset timer stays limited_manual, flag says manual -> confirmed, no re-send (owner's log)");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
    CHECK(m.tick(M::DEADLINE_MS) == M::NONE);
    CHECK(m.resends() == 0);
  }

  TEST("manual: the preset timer never refutes - any value, flag answer lost -> unconfirmed");
  {
    const uint8_t presets[] = { M::MODE_AUTO, M::MODE_TEMP_SPEED, M::MODE_MANUAL, M::MODE_BOOST, M::MODE_AWAY, 42 };
    for (unsigned i = 0; i < sizeof(presets); i++) {
      M m;
      unitReportsManualFlag(m, false);
      m.start(M::TARGET_MANUAL);
      CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
      CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(presets[i]) == M::NO_EVENT);    // also 5: the flag decides on this unit
      CHECK(m.tick(M::REPOLL_AFTER_MS) == M::POLL);      // the flag answer is still missing
      CHECK(m.onUnitMode(presets[i]) == M::NO_EVENT);
      CHECK(m.tick(M::DEADLINE_MS) == M::UNCONFIRMED);
      CHECK(m.resends() == 0);
      CHECK(!m.pending());
    }
  }

  TEST("manual: flag still says auto after the poll -> re-sent, then confirmed");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onManualMode(false) == M::NO_EVENT);       // before the poll: not evidence
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(M::REPOLL_AFTER_MS) == M::NONE);      // answered: no second poll
    CHECK(m.tick(M::DEADLINE_MS) == M::RESEND);
    CHECK(m.tick(M::DEADLINE_MS + 1) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
  }

  TEST("manual: a flag report from before the poll alone never triggers a re-send");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(M::DEADLINE_MS) == M::UNCONFIRMED);
  }

  TEST("manual: still auto after 2 re-sends -> give up");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    unsigned long t = 0;
    for (int i = 0; i <= M::MAX_RESENDS; i++) {
      CHECK(m.tick(t) == M::SEND_MANUAL_MODE_ON);
      CHECK(m.tick(t + M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onManualMode(false) == M::NO_EVENT);
      CHECK(m.tick(t + M::DEADLINE_MS) == (i < M::MAX_RESENDS ? M::RESEND : M::GIVE_UP));
      t += M::DEADLINE_MS + 5;
    }
    CHECK(!m.pending());
  }

  TEST("manual: wanted mode reported after a wrong one -> confirmed, no re-send");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
    CHECK(m.tick(M::DEADLINE_MS) == M::NONE);
  }

  TEST("auto: a preset timer report between the two frames is forgotten");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(m.tick(M::FRAME_GAP_MS) == M::SEND_SPEED_OVERRIDE_OFF);
    CHECK(m.onManualMode(false) == M::NO_EVENT);   // the 255 from before the last frame does not count
    CHECK(m.pending());
  }

  TEST("auto: after a re-send, the preset timer value of the earlier attempt does not count");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(m.onManualMode(true) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
    last = sendAutoFrames(m, last + M::DEADLINE_MS + 10);
    CHECK(m.onManualMode(false) == M::NO_EVENT);   // the preset timer is still to come in this attempt
    CHECK(m.pending());
  }

  TEST("auto: after a re-send, a preset timer report from before the new poll is no evidence");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
    last = sendAutoFrames(m, last + M::DEADLINE_MS + 10);
    CHECK(m.onUnitMode(M::MODE_TEMP_SPEED) == M::NO_EVENT);  // before the poll
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(last + M::REPOLL_AFTER_MS) == M::POLL);     // the preset timer answer is missing
    CHECK(m.tick(last + M::DEADLINE_MS) == M::UNCONFIRMED);
    CHECK(m.resends() == 1);
  }

  TEST("manual: after a re-send, a second attempt without an answer is unconfirmed");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(M::DEADLINE_MS) == M::RESEND);
    unsigned long t = M::DEADLINE_MS + 10;
    CHECK(m.tick(t) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onManualMode(false) == M::NO_EVENT);   // before the poll: not evidence
    CHECK(m.tick(t + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(t + M::REPOLL_AFTER_MS) == M::POLL);
    CHECK(m.tick(t + M::DEADLINE_MS) == M::UNCONFIRMED);
    CHECK(m.resends() == 1);
  }

  // ==========================================================================
  // Unit that never reported PDO 56: judged on PDO 49 alone
  // ==========================================================================

  TEST("no PDO 56 - auto: confirmed by preset timer 255");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::CONFIRMED);
  }

  TEST("no PDO 56 - auto: speed override still on after the poll -> re-sent");
  {
    M m;
    m.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(m, 0);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::NO_EVENT);
    CHECK(m.tick(last + M::DEADLINE_MS) == M::RESEND);
  }

  TEST("no PDO 56 - manual: confirmed by preset timer 5");
  {
    M m;
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onUnitMode(M::MODE_MANUAL) == M::CONFIRMED);
  }

  TEST("no PDO 56 - manual: any other preset timer value -> unconfirmed, never re-sent");
  {
    const uint8_t presets[] = { M::MODE_AUTO, M::MODE_TEMP_SPEED, M::MODE_BOOST };
    for (unsigned i = 0; i < sizeof(presets); i++) {
      M m;
      m.start(M::TARGET_MANUAL);
      CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
      CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
      CHECK(m.onUnitMode(presets[i]) == M::NO_EVENT);
      CHECK(m.tick(M::REPOLL_AFTER_MS) == M::POLL);
      CHECK(m.tick(M::DEADLINE_MS) == M::UNCONFIRMED);
      CHECK(m.resends() == 0);
    }
  }

  TEST("PDO 56 first seen while a command is pending: it decides from then on");
  {
    M m;
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
    CHECK(m.manualPdoSeen());

    M a;
    a.start(M::TARGET_AUTO);
    unsigned long last = sendAutoFrames(a, 0);
    CHECK(a.tick(last + M::POLL_AFTER_MS) == M::POLL);
    CHECK(a.onManualMode(true) == M::NO_EVENT);
    CHECK(a.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);  // 255 alone no longer confirms
    CHECK(a.tick(last + M::DEADLINE_MS) == M::RESEND);
  }

  // ==========================================================================
  // Command handling
  // ==========================================================================

  TEST("cancel: a newer command took over, nothing more is sent");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    m.cancel();
    CHECK(m.tick(M::FRAME_GAP_MS) == M::NONE);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.tick(M::DEADLINE_MS * 2) == M::NONE);
  }

  TEST("start while pending: the new command replaces the old one");
  {
    M m;
    unitReportsManualFlag(m, true);
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_OFF);
    m.start(M::TARGET_MANUAL);
    CHECK(m.target() == M::TARGET_MANUAL);
    CHECK(m.tick(10) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.onUnitMode(M::MODE_AUTO) == M::NO_EVENT);  // the old target no longer confirms
    CHECK(m.onManualMode(false) == M::NO_EVENT);
    CHECK(m.onManualMode(true) == M::CONFIRMED);
  }

  TEST("re-send counter restarts with a new command");
  {
    M m;
    unitReportsManualFlag(m, false);
    m.start(M::TARGET_MANUAL);
    CHECK(m.tick(0) == M::SEND_MANUAL_MODE_ON);
    CHECK(m.tick(M::POLL_AFTER_MS) == M::POLL);
    m.onManualMode(false);
    CHECK(m.tick(M::DEADLINE_MS) == M::RESEND);
    CHECK(m.resends() == 1);
    m.start(M::TARGET_MANUAL);
    CHECK(m.resends() == 0);
  }

  TEST("millis() wrap-around");
  {
    M m;
    unitReportsManualFlag(m, true);
    unsigned long t = 0xFFFFFFFFUL - 100;  // frames and deadline straddle the wrap
    m.start(M::TARGET_AUTO);
    CHECK(m.tick(t) == M::SEND_MANUAL_MODE_OFF);
    CHECK(m.tick(t + 50) == M::NONE);
    unsigned long last = t + M::FRAME_GAP_MS;  // wrapped
    CHECK(m.tick(last) == M::SEND_SPEED_OVERRIDE_OFF);
    CHECK(m.tick(last + M::POLL_AFTER_MS - 1) == M::NONE);
    CHECK(m.tick(last + M::POLL_AFTER_MS) == M::POLL);
    m.onManualMode(true);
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

  TEST("manual flag names (PDO 56)");
  {
    CHECK(M::manualFlagFromName("manual") == M::FLAG_MANUAL);
    CHECK(M::manualFlagFromName("auto") == M::FLAG_AUTO);
    CHECK(M::manualFlagFromName("mode_3") == M::FLAG_UNKNOWN);
    CHECK(M::manualFlagFromName("") == M::FLAG_UNKNOWN);
    CHECK(M::manualFlagFromName(0) == M::FLAG_UNKNOWN);
    CHECK(M::manualFlagFromName(M::manualFlagName(M::MANUAL_FLAG_ON)) == M::FLAG_MANUAL);
    CHECK(M::manualFlagFromName(M::manualFlagName(M::MANUAL_FLAG_OFF)) == M::FLAG_AUTO);
    CHECK(M::manualFlagName(0) == 0);
    CHECK(M::manualFlagName(5) == 0);
  }

  printf("\n%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
