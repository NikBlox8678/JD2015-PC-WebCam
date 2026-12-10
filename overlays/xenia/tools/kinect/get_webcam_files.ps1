# Prepares models and the CPU ONNX Runtime for a Windows x64 source build.
# Does not open the camera or change the installed Xenia configuration.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$StorageRoot,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    throw 'This script prepares Windows x64 runtime files. Use get_webcam_files.sh on Linux.'
}
$pythonCommand = (Get-Command $Python -ErrorAction Stop).Source
& $pythonCommand -c "import struct, sys; sys.exit(0 if struct.calcsize('P') == 8 and sys.platform == 'win32' else 1)"
if ($LASTEXITCODE -ne 0) { throw 'Use a native Windows 64-bit Python installation.' }
$root = [IO.Path]::GetFullPath($StorageRoot)
$dest = Join-Path $root 'kinect'
$work = Join-Path $root ('.webcam-setup-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dest, $work -Force | Out-Null
Write-Host "Preparation files: $work"
& $pythonCommand -m venv (Join-Path $work 'venv')
if ($LASTEXITCODE -ne 0) { throw 'Could not create a Python environment.' }
$venvPython = Join-Path $work 'venv\Scripts\python.exe'
& $venvPython -m pip install 'tflite' 'onnx' 'onnxruntime==1.22.0' 'ai-edge-litert==2.4.1' 'numpy'
if ($LASTEXITCODE -ne 0) { throw 'Model converter dependencies failed to install. Try Python 3.12 x64.' }
$task = Join-Path $work 'pose_landmarker_full.task'
Invoke-WebRequest -UseBasicParsing -Uri 'https://storage.googleapis.com/mediapipe-models/pose_landmarker/pose_landmarker_full/float16/latest/pose_landmarker_full.task' -OutFile $task
$models = Join-Path $work 'models'
& $venvPython -I -W ignore (Join-Path $PSScriptRoot 'convert_pose_models.py') $task $models
if ($LASTEXITCODE -ne 0) { throw 'Model conversion or comparison with the original failed.' }
$version = '1.22.0'
$archive = Join-Path $work 'onnxruntime.zip'
Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/microsoft/onnxruntime/releases/download/v$version/onnxruntime-win-x64-$version.zip" -OutFile $archive
Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $work 'runtime')
$runtimeDir = Join-Path $work "runtime\onnxruntime-win-x64-$version"
if (-not (Test-Path -LiteralPath (Join-Path $runtimeDir 'lib\onnxruntime.dll'))) {
    throw 'The runtime archive does not contain onnxruntime.dll.'
}
Copy-Item -LiteralPath (Join-Path $models 'pose_detector.onnx'), (Join-Path $models 'pose_landmarks_detector.onnx') -Destination $dest
# Keep provider dependencies together with the main DLL.
Get-ChildItem -LiteralPath (Join-Path $runtimeDir 'lib') -Filter '*.dll' | Copy-Item -Destination $dest
Copy-Item -LiteralPath (Join-Path $runtimeDir 'LICENSE') -Destination (Join-Path $dest 'onnxruntime-LICENSE')
Get-ChildItem -LiteralPath $runtimeDir -Filter '*Notice*' | Copy-Item -Destination $dest
Write-Host "Ready for testing with a patched Windows x64 build: $dest"
Write-Host 'Models were compared against the original TFLite models. Gameplay has not been tested.'
Write-Host "The temporary Python environment was kept at $work for diagnostics."
