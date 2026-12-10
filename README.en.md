# JD2015 PC WebCam

[English](README.en.md) · [Русский](README.md) · [Download source / Releases](https://github.com/NikBlox8678/JD2015-PC-WebCam/releases)

An experimental native Windows x64 recompilation project for the Xbox 360 version of **Just Dance 2015**, using [ReXGlue 0.14.0](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.14.0). A regular webcam supplies RGB video and estimated movement through Kinect interfaces. Keyboard controls and SDL3 gamepad input are included.

**This repository and its releases contain adaptation source code and build tools. They do not contain the game, music, `default.xex`, generated game code, or game artwork. You need files extracted from your own copy of JD2015 and must build the executable locally.** This is an unofficial project, not affiliated with Ubisoft, Microsoft, or Sony.

## Current status

- Native Windows executable: the game's CPU code is compiled ahead of time. No separate Xenia process is launched; ReXGlue provides Xbox 360 system and graphics compatibility.
- Real RGB webcam video, ONNX pose estimation, independent hands, smoothing, and brief hand-loss handling. Anatomical left/right sides are preserved.
- In-game webcam tuner with real camera preview, head/arm landmarks, tracking status, and a `Cursor steadiness` slider.
- The project owner reached dancing and scoring in the local build and reported improved controls after filtering changes. Accurate cursor placement on every menu element has not been verified.
- Keyboard mappings are configured. DualShock 4 input uses SDL3, but operation with a physically connected DS4 remains unverified.
- The earlier webcam changes for a separate Xenia build are retained in `patches/xenia-webcam.patch` and `overlays/xenia/`.

**Limitations:** a webcam does not measure depth like Kinect. Depth is estimated; unseen legs are marked inferred, not measured. Feet outside the picture cannot be tracked accurately. Latency and recognition errors remain. Vulkan is the tested graphics backend; D3D12 and other game revisions are outside this guide. Online features and the complete save/load cycle have not been verified.

## Download

Open [Releases](https://github.com/NikBlox8678/JD2015-PC-WebCam/releases) and download the source ZIP. Follow the [English build guide](docs/BUILD.en.md). A release ZIP is a source package, not a ready-to-play game installer.

## Launch after building

1. Connect your webcam, close other applications using it, and allow desktop applications to access the camera in Windows Settings.
2. Copy `config.example.json` to `local.json`. Set `assets` to your extracted game directory, `models` to the model/ONNX Runtime directory, and `camera` to part of your camera's name, or leave it empty for automatic selection. Set `height` to your height **in metres**, for example `1.45`.
3. Run **`Start-JD2015.cmd`** from the repository root. Python must be on PATH. Running `build/jd2015.exe` directly does not apply settings from `local.json`.
4. Click the game window to give it keyboard focus. Press **T** to open the webcam tuner.

Keep the executable together with its adjacent DLLs. Game assets and models are also required. Settings and logs are stored in `private/state/`, or in the `state` directory configured in `local.json`.

## How to play

Place the camera in front of you with light coming from the front. Your head and both hands should be visible in the tuner. Full-body framing is needed to observe your legs. Leave enough room to move. Raise a hand at player selection and wait for the game cursor. Move smoothly. Increase `Cursor steadiness` if the cursor shakes; lower it if the response feels too slow. Use keyboard or gamepad navigation where the menu supports it. The camera continues tracking during a dance.

| Action | Keyboard | DualShock 4 through SDL3 |
|---|---|---|
| Menu navigation | Arrow keys | D-pad |
| A / confirm | Space | ✕ |
| B / back | Backspace | ○ |
| Y / Kinect Tuner | T or P | △ |
| X | L | □ |
| Start | Enter | Options |
| Back | Tab | Share |
| Close tuner | Backspace / Escape | ○ |

A USB connection is the easiest initial DS4 setup; Bluetooth depends on Windows configuration. Avoid mapping the same controller through two input translation tools simultaneously, which can cause duplicate input. SDL3 gamepad support does not mean every game screen accepts buttons in place of gestures.

## Build requirements

See **[docs/BUILD.en.md](docs/BUILD.en.md)**. You need Windows x64, Git, Python 3.12 x64, CMake, Ninja, Visual Studio 2022 Build Tools with C++ and a Windows SDK, Clang, and sufficient space for dependencies and game files. The tested local setup used Clang 23.1.7, MSVC 14.44, Windows SDK 10.0.26100.0, and a GTX 1050 Ti with Vulkan. These are tested components, not minimum system requirements.

Only this `default.xex` revision is supported:

```text
Title ID: 555308CD | Media ID: 067725B7 | Version: 0.0.0.5
SHA-256: 48aed58a7bcadb8b96ab0d72c8f6bfe95278b79907b8b2bbbdc19dc9126f6ffb
```

Other revisions require a new review of function addresses and compatibility. The build script rejects unknown revisions.

## Original game icon

`tools/extract_icon.py` extracts the original title thumbnail **locally** from the owner's Xbox container. The image is not redrawn. A subsequent build embeds it in the Windows executable. The extracted `.ico` stays in the ignored `private/icon/` directory and is not distributed. See the build guide for the command and supported container types.

## Troubleshooting

- Camera light is on but no player appears: press T, inspect the real image and hand landmarks, move back slightly, avoid overlapping your hands, and improve lighting. The light alone does not confirm person detection.
- Keyboard does nothing: focus the game window and use the provided launcher.
- DLL loading error: check the complete build output and the `models` directory. ONNX Runtime must be Windows x64. Do not obtain individual DLLs from unrelated download sites.
- Crash: retain `stdout.log` and `stderr.log` from the configured state directory, and report the stage and XEX revision. Do not attach game files, personal saves, or webcam recordings unnecessarily.
- Feet outside the picture: software cannot recover measured leg motion from missing footage.

## Source and verification

`project/src/` contains the native adapters, camera integration, and pose filter. `project/compat/` bridges the camera sources. `patches/` and `overlays/` modify pinned dependencies. `tools/` contains build, launch, publication-audit, and icon-extraction scripts.

Tests cover pose loss, hand directions, filtering, LZX decompression, and four `vrlb` instructions (4,194,304 comparisons). A separate Vulkan test checked 48 shader dispatches / 6,144 pixels against a CPU oracle. In a local 1,024-frame replay, hand-coordinate steps above 100 mm fell from 188 to 71. This measures model-coordinate jumps on recorded footage, not screen-cursor accuracy. Personal recordings and extracted frames are not published. See [verification notes](docs/VERIFICATION.en.md).

New project code is MIT-licensed, with exceptions for upstream-derived code. See [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and [contributors and acknowledgements](CONTRIBUTORS.md). The game and its materials remain the property of their respective rights holders.
