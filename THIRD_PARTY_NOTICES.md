# Third-party components

Original copyright notices in source files and patches remain in force. The root MIT license does not relicense upstream code.

| Component | Source / version | License |
|---|---|---|
| ReXGlue | https://github.com/rexglue/rexglue-sdk, `54dc932a01b044847f022810a6abbb9d4f8ca4d4` / 0.14.0 | BSD-3-Clause; see `licenses/ReXGlue.txt` and upstream dependency notices |
| Xenia Edge fork | https://github.com/dcwestra/xenia-edge, `7ae7fe3ebe9bd5021cd146875e7b547a8e0abf47` | BSD-3-Clause; see `licenses/Xenia.txt` |
| SDL3 | unchanged SDK submodule, locally 3.4.14 | zlib; see `licenses/SDL3.txt` |
| libmspack | source in pinned Xenia `third_party/mspack` | LGPL-2.1; see `licenses/libmspack.txt` |
| ONNX Runtime | https://github.com/microsoft/onnxruntime, 1.22.0 | MIT and third-party notices, retained by download script |
| MediaPipe pose model | https://developers.google.com/edge/mediapipe/solutions/vision/pose_landmarker | Apache-2.0 according to upstream converter; downloaded separately |

The Vulkan resolve shader source and SPIR-V overlay derive from Xenia and retain the BSD notice. Camera/ONNX changes in patches and any Xenia-derived stream logic retain the Xenia license even where adapted into host sources. The `compat/third_party/fmt` header is a project compatibility shim, not a bundled copy of fmt.

libmspack is linked statically in the local executable. Anyone distributing a binary must separately satisfy applicable LGPL obligations, including providing the corresponding library source and a way to relink with a modified library, as well as all other applicable dependency requirements. No game executable or library binary is distributed here.

Just Dance 2015, its code, artwork, music and trademarks are not licensed by this repository. They are supplied by the owner locally and are excluded from Git. The extracted title icon is also local only.
