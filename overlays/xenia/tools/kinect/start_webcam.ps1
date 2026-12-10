[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Xenia,
    [string]$Game,
    [Parameter(Mandatory = $true)][string]$StorageRoot,
    [string]$Camera = '',
    [ValidateSet('vulkan', 'd3d12')][string]$Gpu = 'vulkan',
    [ValidateRange(0.5, 2.5)][double]$PlayerHeight = 1.70,
    [switch]$MirrorPreview,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$exe = (Resolve-Path -LiteralPath $Xenia).Path
$root = [IO.Path]::GetFullPath($StorageRoot)
$models = Join-Path $root 'kinect'
foreach ($name in @('onnxruntime.dll', 'pose_detector.onnx', 'pose_landmarks_detector.onnx')) {
    if (-not (Test-Path -LiteralPath (Join-Path $models $name) -PathType Leaf)) {
        throw "Missing $name in $models. Run get_webcam_files.ps1 first."
    }
}
if ($CheckOnly) {
    Write-Host 'Executable and model files exist. This does not verify the build, DLL loading, camera or game.'
    return
}
$config = Join-Path $root 'webcam.config.toml'
if (-not (Test-Path -LiteralPath $config)) {
    # A dedicated configuration; do not overwrite an existing user's config.
    New-Item -ItemType File -Path $config -ErrorAction Stop | Out-Null
}
$launchArgs = @()
if ($Game) { $launchArgs += (Resolve-Path -LiteralPath $Game).Path }
$launchArgs += @(
    "--storage_root=$root", "--config=$config",
    '--allow_nui_initialization=true', '--allow_avatar_initialization=true',
    '--kinect_camera=webcam', "--kinect_webcam=$Camera",
    "--gpu=$Gpu",
    "--kinect_webcam_models_path=$models",
    "--kinect_onnxruntime_path=$(Join-Path $models 'onnxruntime.dll')",
    "--kinect_webcam_player_height=$($PlayerHeight.ToString([Globalization.CultureInfo]::InvariantCulture))",
    '--kinect_webcam_depth_gain=1.0',
    "--kinect_webcam_preview_mirror=$($MirrorPreview.IsPresent.ToString().ToLowerInvariant())",
    '--kinect_view=true', '--log_kinect=true'
)
& $exe @launchArgs
if ($LASTEXITCODE -ne 0) { throw "Xenia exited with code $LASTEXITCODE. Inspect its log in the test storage folder." }
