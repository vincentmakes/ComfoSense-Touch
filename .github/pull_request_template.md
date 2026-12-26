<!-- Thank you for the pull request. Fill in what applies and delete the rest. -->

## What

<!-- What the device, the site or the documentation does differently, and why. -->

## Tested

<!-- What you ran or looked at. For a firmware change: the unit (for example
     ComfoAir Q350), the board (Rev 3, Rev 4, bridge box), bridge or remote
     client. "Not tried on a device" is a fine answer, but say it. -->

## Checklist

- [ ] **A firmware change has a version and a changelog entry** (firmware = `src/`, `include/`, `lib/`, `platformio.ini`). CI checks it: "Version and changelog entry".
  - `CHANGELOG.md` says at the top what changes for the user.
  - `FIRMWARE_VERSION` in `src/version.h` is the number of that top entry.
  - Is the version on `main` already on the [releases page](https://github.com/vincentmakes/ComfoSense-Touch/releases)? Then raise it (last number for a fix, middle number for something new) and start a new `## [x.y.z] - date` entry. If it is not released yet, add to its entry and leave the number.
- [ ] A changed rule in a tested header (`test/host/`) has a test case.
- [ ] A changed feature has its documentation page changed too (`docs/`), or the description says which page needs it.

<!-- Website, documentation, CI or tools only: the first point does not apply. -->
