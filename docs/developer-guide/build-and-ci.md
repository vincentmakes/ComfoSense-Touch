# Build and CI

The firmware is built with PlatformIO, see [Flashing the firmware](../getting-started/flashing.md).

## Continuous integration
Every pull request and every push to `main` runs [GitHub Actions](https://github.com/vincentmakes/ComfoSense-Touch/blob/main/.github/workflows/ci.yml):

* the host tests in `test/host/` (fan speed arbitration, auto / manual mode commands, swipe detection, performance screen figures and values, Wi-Fi signal level, night mode window, screen texts in all languages, the remote client's MQTT feed guard, the bridge's state cache; they run on a PC, no hardware);
* a firmware build in both modes (bridge and remote client), using the placeholder values of `src/secrets_template.h`. RAM and flash usage are shown in the run summary;
* repository checks (`scripts/ci/repo_checks.sh`): the version in `src/version.h` matches the top entry of `CHANGELOG.md`, no `secrets.h` is committed, and the Home Assistant files in `docs/haconfig` are valid YAML;
* the documentation site: `mkdocs build --strict` (see [Documentation](documentation.md)).

The firmware built for a pull request can be downloaded from the run's artifacts (`firmware-bridge-…` / `firmware-client-…`, kept 14 days). It contains the placeholder Wi-Fi and MQTT settings, so it will not connect as-is: build with your own `secrets.h` for real use.

## Host tests

The host tests as CI runs them, from the repository root:

```shell
g++ -std=c++11 -Wall -Wextra -Werror -o arbiter_test test/host/fan_speed_arbiter_test.cpp
./arbiter_test
g++ -std=c++11 -Wall -Wextra -Werror -o mode_test test/host/mode_command_test.cpp
./mode_test
g++ -std=c++11 -Wall -Wextra -Werror -o swipe_test test/host/swipe_detector_test.cpp
./swipe_test
g++ -std=c++11 -Wall -Wextra -Werror -o fan_stats_test test/host/fan_stats_test.cpp
./fan_stats_test
g++ -std=c++11 -Wall -Wextra -Werror -I test/host/stubs -o fan_data_test test/host/fan_data_test.cpp
./fan_data_test
g++ -std=c++11 -Wall -Wextra -Werror -o wifi_signal_test test/host/wifi_signal_test.cpp
./wifi_signal_test
g++ -std=c++11 -Wall -Wextra -Werror -o night_window_test test/host/night_window_test.cpp
./night_window_test
gcc -std=c11 -Wall -Wextra -Werror -c -o strings.o src/ui/i18n/strings.c
g++ -std=c++11 -Wall -Wextra -Werror -o strings_test test/host/strings_test.cpp strings.o
./strings_test
g++ -std=c++11 -Wall -Wextra -Werror -o main_feed_guard_test test/host/main_feed_guard_test.cpp
./main_feed_guard_test
g++ -std=c++11 -Wall -Wextra -Werror -o state_cache_test test/host/state_cache_test.cpp
./state_cache_test
```
