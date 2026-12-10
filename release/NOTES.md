## JD2015 PC WebCam — source preview

Experimental Windows x64 native adaptation using ReXGlue, with webcam pose input, keyboard mappings, SDL3 gamepad input, and an in-game camera tuner.

### Download and use

Download `JD2015-PC-WebCam-v0.1.0-preview-source.zip` below. Verify its checksum with `SHA256SUMS.txt`, extract it, and follow **README.en.md** and **docs/BUILD.en.md**, or the Russian **README.md** and **docs/BUILD.ru.md**.

**This is source code, not a playable game installer or a prebuilt game executable.** Supply files from your own supported Xbox 360 copy of JD2015 and build locally. No game assets, music, generated game code, game executable, models, or original icon image are included. The original title icon can be extracted locally with the provided script.

### Included

- Native game-interface adapters and direct webcam pose conversion.
- Cursor smoothing and real RGB camera preview/tuner.
- Pinned Xenia/ReXGlue patches and additional shader/camera source.
- Build/launch tools, publication audit, and English/Russian instructions.
- Contributors and AI-assistance acknowledgements.

### Status

The full local Windows build and pose/LZX/instruction tests passed. Live B525 capture was verified. Kinect equivalence and zero latency are not claimed: single-camera depth and unseen legs are estimates. Physical DS4 operation, complete save/load behavior, and precise cursor placement across all menus remain unverified. Vulkan is the tested graphics backend.

---

**Русский:** скачайте ZIP с исходниками ниже и следуйте README.md и docs/BUILD.ru.md. Это экспериментальная сборка из исходников; нужны файлы собственной поддерживаемой Xbox 360 копии игры. Готовой игры и игрового EXE в архиве нет. Поддержка вебкамеры имеет ограничения; физический DS4 ещё не проверен.
