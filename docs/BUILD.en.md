# Building on Windows x64

[English](BUILD.en.md) · [Русский](BUILD.ru.md)

Run commands from the repository root unless stated otherwise. Installing dependencies takes time; the first run is not a one-click game installation.

## 1. Tools

Install Git, Python 3.12 x64, CMake, Ninja, and Visual Studio 2022 Build Tools with Desktop development with C++ / MSVC and the Windows SDK. Install Clang; 23.1.7 was tested locally. Make `cmake` and `ninja` available in the Python environment, for example with `python -m pip install cmake ninja`. Model conversion creates a separate Python environment.

## 2. Pinned dependencies

```powershell
git clone https://github.com/NikBlox8678/JD2015-PC-WebCam.git
cd JD2015-PC-WebCam
git clone https://github.com/dcwestra/xenia-edge.git deps/xenia
git -C deps/xenia checkout 7ae7fe3ebe9bd5021cd146875e7b547a8e0abf47
git clone https://github.com/rexglue/rexglue-sdk.git deps/rexglue-sdk
git -C deps/rexglue-sdk checkout 54dc932a01b044847f022810a6abbb9d4f8ca4d4
git -C deps/rexglue-sdk submodule update --init --recursive
Copy-Item config.example.json local.json
```

If you downloaded a release ZIP, extract it and open a terminal inside it instead of cloning this repository; the dependency clone commands still apply. Git is required for the dependency patching scripts.

Download the [Windows AMD64 SDK 0.14.0 package](https://github.com/rexglue/rexglue-sdk/releases/download/v0.14.0/rexglue-sdk-0.14.0-win-amd64.zip). Extract it so that `sdk/win-amd64/bin/rexglue.exe` exists, or set `sdk_package` in `local.json` to its actual directory. Both SDK source and the prebuilt package are needed: source supplies the patched Vulkan module and internal headers; the package supplies the generator and remaining libraries.

Set `compiler_bin` in `local.json` to the directory containing `clang.exe` and `clang++.exe`. Other paths can be relative to the repository root or absolute. Do not commit `local.json`.

```powershell
python tools/apply_patches.py
```

The script checks dependency commits, applies patches, and copies additional source files. Repeating it on an already applied patch is supported; partially applied changes require manual inspection. Do not apply these patches to other dependency revisions.

## 3. Your game files

Extract **your own** Xbox 360 copy of JD2015 into `private/assets/`. It should contain `default.xex`, `secure_fat.gf`, the `.ipk` files, and all other game files with their directory structure preserved. You can point `assets` in `local.json` to another directory. Renaming an ISO to XEX or EXE does not work. LIVE/SVOD containers and their `.data` directories also need extraction; this repository does not include a universal game extractor.

Check the revision:

```powershell
Get-FileHash private/assets/default.xex -Algorithm SHA256
```

The expected hash is in the README. Fixed-address hooks and compatibility checks support only that revision.

## 4. Models and ONNX Runtime

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File deps/xenia/tools/kinect/get_webcam_files.ps1 -StorageRoot ./private -Python python
```

This downloads the MediaPipe pose model and ONNX Runtime 1.22.0 from their publishers, converts the models, and compares the results with TFLite. `private/kinect/` should contain `pose_detector.onnx`, `pose_landmarks_detector.onnx`, `onnxruntime.dll`, dependency DLLs, and license notices. Network access and temporary disk space are required. The conversion can take several minutes. The model URL contains `latest`, so a future download may yield a different model. Models are not committed to Git.

## 5. Original icon

For the Xbox LIVE/PIRS/CON container used to extract the game:

```powershell
python tools/extract_icon.py "E:/MyDiscDump/555308CD/00007000/your-container-file"
```

Pass the main container file, not its `.data` directory, an ISO, or `default.xex`. The embedded PNG thumbnail becomes `private/icon/jd2015.ico` and is embedded by the next build. If you only have an ISO or extracted files without a supported container, skip this step; the game can build without the original icon. Do not publish extracted game artwork with the source.

## 6. Build and test

```powershell
python tools/build.py sdl
python tools/build.py gpu
python tools/build.py test
```

SDL is built unchanged with its camera subsystem enabled. The GPU step builds the patched Vulkan module and dependencies. The game step processes your XEX, reapplies `vrlb` and function-boundary fixes, checks instruction semantics, compiles the game, and runs pose/LZX tests.

Output: `build/jd2015.exe` and adjacent libraries. Subsequent builds without a test run: `python tools/build.py game`. Code generation updates the local `project/jd2015_manifest.toml` with your asset paths. Restore those two lines to the repository's relative paths before publishing changes.

Launch:

```powershell
python tools/launch.py
```

Or use `Start-JD2015.cmd`. Set `camera` and `height` in `local.json`; an empty camera name selects an available webcam. Height controls body scaling. The launcher supplies Vulkan, SDL3 input, and the required GPU readback settings.

Additional checks: `project/tools/check_gamepads.py` lists SDL controllers using the built DLL. `project/tools/verify_resolve1111.py` requires the Python `vulkan` package and a Vulkan-capable GPU; it reads the shader from the standard `deps/rexglue-sdk` directory. `build/jd2015_camera_smoke.exe` captures for 10 seconds. Set `JD2015_MODELS` and, if needed, `JD2015_CAMERA` for a non-default model directory or camera. Close the game before running the camera test to release the device.

## Separate Xenia build

The Xenia patches preserve the earlier approach. Follow the pinned checkout's build documentation; this repository's primary documented path is native ReXGlue. After building Xenia, `deps/xenia/tools/kinect/start_webcam.ps1` accepts `-Xenia`, `-Game`, `-StorageRoot`, `-Camera`, and `-PlayerHeight`. Xenia and the native application have separate configuration and pose-processing paths.
