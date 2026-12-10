# Pre-publication checks — 2026-12-10

[English](VERIFICATION.en.md) · [Русский](VERIFICATION.md)

The prepared repository sources were tested on the same Windows computer using existing local dependencies and the owner's game copy. A separate clean Windows installation was not tested.

- Full `python tools/build.py test` run: all 211 build steps completed, `jd2015.exe` linked, and both CTest tests (`direct_pose`, `ldi`) passed.
- Four generated `vrlb` instructions passed 4,194,304 comparisons.
- Native camera and interface sources also passed compiler syntax checks.
- B525 / SDL NV12 752×416 capture delivered 185 color and 185 depth frames in 10 seconds. This checks capture, not motion accuracy.
- Windows `ICON` and `GROUP_ICON` resources were confirmed in both local executables, containing the original title thumbnail.
- SDK and Xenia patches passed `git apply --reverse --check` against their modified pinned checkouts.
- The patched Vulkan module was included with SHA-256 `41117854a2c3e15b3cff16f4bc592fa7d58a5203a70cf7bd76f1b43eea01ccfd`.
- The Git-index audit excludes game data/generated code, binaries, models, personal recordings, user configuration, and common credential patterns.

Physical DualShock 4 operation, accurate cursor placement on every button, and the full save/load cycle still require verification. The portable project reads dependency paths from `local.json`; downloading all dependencies from scratch was not repeated in these checks.
