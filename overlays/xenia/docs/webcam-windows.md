# Webcam as Kinect: experimental Windows adaptation

This checkout is based on dcwestra/xenia-edge, branch `edge-linux`, commit
`7ae7fe3ebe9bd5021cd146875e7b547a8e0abf47`.
The existing fork implements pose estimation, synthetic depth, color frames,
simulated tilt and guest Kinect services. Its author documents Linux gameplay.
This local change adds Windows ONNX Runtime loading, Windows asset preparation
and an isolated test launcher. It is **not a verified Windows release**.

## Requirements and build

Use Windows x64, a webcam, Python x64 (3.12 recommended for the model converter),
Visual Studio C++ and the Windows SDK listed in [building.md](building.md).
Follow that document to initialize submodules, obtain Slang and build this
checkout. An ordinary upstream Xenia executable will not gain these features
by using these scripts. No game binaries, Microsoft SDK files or firmware
are bundled here.

## Prepare and test

From the checkout's root in PowerShell, choose a new, dedicated storage folder:

```powershell
.\tools\kinect\get_webcam_files.ps1 -StorageRoot "$PWD\webcam-test" -Python python
.\tools\kinect\start_webcam.ps1 -Xenia '<path to this checkout''s built xenia_edge.exe>' -StorageRoot "$PWD\webcam-test"
```

The preparation script downloads Google's pose model and Microsoft's Windows
x64 CPU ONNX Runtime. It installs the converter's dependencies in a separate
Python environment. Both converted models are checked against the original
TFLite outputs before being copied into the test folder. Preparation needs
internet access; it does not open the webcam. Runtime inference is local.
The download uses the model publisher's `latest` URL, so repeat runs may receive
a newer model. The temporary environment is retained for diagnostics.

The launcher opens the emulator's game list with Kinect View enabled. Press F9
if needed to inspect the webcam, estimated pose and synthetic depth. Allow
desktop apps to use the camera in Windows Settings if access is denied. Close
other apps using the camera. Keep your whole body visible in good light.
Use `-Camera 'part of device name'` to select a camera and `-PlayerHeight 1.70`
to set height in meters. Append `-Game '<path to your game>'` for a game test.
`-CheckOnly` only checks file presence and does not open the camera.

## Current verification and limits

- The Windows x64 executable built successfully on December 9, 2026 with
  MSVC 19.44.35230 and Windows SDK 10.0.26100.0. A C++20 Windows API probe
  also compiled and ran successfully. The build produces `xenia_edge.exe`.
- ONNX Runtime 1.22.0 loaded successfully on Windows and exposed API 14.
  Both converted models passed comparison against the original TFLite models.
  The two `[kinect]` kernel tests passed, with 2559 assertions.
- A real B525 HD Webcam passed a ten-second test through this fork's camera
  backend after fixing Windows format selection: native NV12 at 752x416,
  293 valid Kinect-format depth frames and 293 color frames, around 30 fps.
  A spatial-coherence check passed (image contrast 60.655, mean neighboring
  brightness difference 1.931), rejecting the random-buffer noise that the
  earlier frame-count-only check missed. ONNX inference ran successfully.
  No person or legs were detected in that hardware test. A subsequent Just
  Dance 2015 launch logged a detected player settling 1.20 m from the webcam,
  confirming that live pose detection now works. Full-body guest tracking,
  dance scoring and complete song playback still require gameplay testing.
  Frames remained in memory; no video recording was made.
- The computer-use tool denied window access, so the GUI could not be inspected
  automatically. The user subsequently reached Just Dance 2015 and supplied
  a screenshot showing the corrupted webcam view that prompted this fix.
- PowerShell parsing, Python parsing and `git diff --check` passed.
  A mock launcher test passed for missing-asset rejection, check-only behavior,
  spaces in paths and device names, Russian decimal locale and preservation
  of an existing configuration. No camera was opened by these checks.
- Just Dance 2015 has not been tested. Its camera initialization, menu control,
  scoring and full song playback all need testing with the user's disc files.
- The inherited webcam implementation tracks one player and estimates depth.
  Occlusion, quick movements and movement toward the camera can lose accuracy.
- This implements a camera backend inside this fork of Xenia. It does not
  create a Windows Kinect device for other applications. A webcam does not
  reproduce Kinect's infrared sensor or four-microphone array.
- Test saves, caches and configuration belong in the dedicated storage folder.
  The launcher does not select existing emulator storage automatically.
- On this GTX 1050 Ti with driver 32.0.15.6094, the D3D12 game run crashed in
  `nvwgf2umx.dll` (Windows Application Error 1000, exception 0xc0000005).
  The subsequent Vulkan run remained active and logged host pose detection
  in 100% of frames in successive samples. The local launchers now select
  Vulkan; `start_webcam.ps1 -Gpu d3d12` explicitly selects D3D12 for other tests.

The optional `[webcam-hardware]` test opens the real camera only when selected
explicitly. Set `XENIA_WEBCAM_SMOKE_ROOT` to the prepared storage folder and
`XENIA_WEBCAM_SMOKE_CAMERA` to a device-name substring before running it. Close
the emulator's Kinect View first so both processes do not request the camera.

## Local hand-control calibration

The local `Start-Xenia-Webcam.cmd` launcher now supplies the user's stated
height of 1.45 m and `kinect_webcam_depth_gain=1.0` instead of amplifying
estimated limb depth by 1.5. The user cannot frame their feet with the current
camera position, so leg motion remains inferred rather than observed.

`kinect_webcam_preview_mirror=true` mirrors the right-hand webcam preview
and its landmark overlay together. It does not flip inference, synthetic
depth or game cursor direction. The `[kinect-preview]` test checks both
orientations and that the input image and pose remain untouched.
For the PowerShell launcher, use `-PlayerHeight 1.45 -MirrorPreview`.

With `log_kinect=true`, diagnostics now report host wrist visibility and
the game's hand tracking states every ten seconds. This distinguishes camera
occlusion from the game choosing an active cursor hand. Cursor accuracy and
right-hand selection still require confirmation in live gameplay.

After restarting with this calibration, the live Just Dance log reported one
tracked player with both hand states equal to 2 (tracked), including the right
hand. Host right-wrist visibility was about 0.99. Button targeting accuracy
remains a user-observed check; tracking a hand does not establish cursor
calibration or complete dance scoring.

Sources: [fork and Linux limits](https://github.com/dcwestra/xenia-edge#no-kinect-a-webcam-can-stand-in),
[ONNX Runtime](https://github.com/microsoft/onnxruntime),
[MediaPipe pose models](https://ai.google.dev/edge/mediapipe/solutions/vision/pose_landmarker).
