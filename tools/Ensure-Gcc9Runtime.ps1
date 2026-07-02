param(
  [switch]$Force
)

$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$stampDir = Join-Path $projectRoot ".bb10-build\stamps"
$stampPath = Join-Path $stampDir "gcc9-runtime.stamp"

$inputs = @(
  "src\tdlib_wrapper.cpp",
  "tools\build_tdlib_wrapper_gcc9.ps1",
  "tools\build_tdlib_wrapper_gcc9.sh",
  ".bb10-build\tdlib-build\install-bb10\lib\libtdjson.so.1.8.65"
) | ForEach-Object { Join-Path $projectRoot $_ }

$outputs = @(
  "gcc9-runtime\tdlib_wrapper",
  "gcc9-runtime\tdlib-gcc9\lib\libtdjson.so",
  "gcc9-runtime\tdlib-gcc9\lib\libtdjson.so.1.8.65",
  "gcc9-runtime\tdlib-compat\libtdjson.so.1.8.61"
) | ForEach-Object { Join-Path $projectRoot $_ }

function Format-RelativePath($path) {
  if ($path.StartsWith($projectRoot)) {
    return $path.Substring($projectRoot.Length).TrimStart([char[]]@('\', '/'))
  }
  return $path
}

$missingInputs = @($inputs | Where-Object { -not (Test-Path $_) })
if ($missingInputs.Count -gt 0) {
  foreach ($inputPath in $missingInputs) {
    Write-Error ("Missing GCC9 runtime input: {0}" -f (Format-RelativePath $inputPath))
  }
  exit 1
}

$needsBuild = $Force.IsPresent
$reason = if ($Force.IsPresent) { "forced rebuild" } else { "" }

if (-not $needsBuild -and -not (Test-Path $stampPath)) {
  $needsBuild = $true
  $reason = "stamp missing"
}

if (-not $needsBuild) {
  $missingOutputs = @($outputs | Where-Object { -not (Test-Path $_) })
  if ($missingOutputs.Count -gt 0) {
    $needsBuild = $true
    $reason = "runtime output missing: " + (Format-RelativePath ($missingOutputs[0]))
  }
}

if (-not $needsBuild) {
  $stampTime = (Get-Item $stampPath).LastWriteTimeUtc
  foreach ($inputPath in $inputs) {
    if ((Get-Item $inputPath).LastWriteTimeUtc -gt $stampTime) {
      $needsBuild = $true
      $reason = "input newer than stamp: " + (Format-RelativePath $inputPath)
      break
    }
  }
}

if (-not $needsBuild) {
  Write-Host "GCC9 runtime is up to date; skipping Docker build."
  exit 0
}

Write-Host ("GCC9 runtime rebuild required: {0}" -f $reason)
& (Join-Path $projectRoot "tools\build_tdlib_wrapper_gcc9.ps1")
if ($LASTEXITCODE -ne 0) {
  exit $LASTEXITCODE
}

$missingOutputsAfterBuild = @($outputs | Where-Object { -not (Test-Path $_) })
if ($missingOutputsAfterBuild.Count -gt 0) {
  foreach ($outputPath in $missingOutputsAfterBuild) {
    Write-Error ("Missing GCC9 runtime output after build: {0}" -f (Format-RelativePath $outputPath))
  }
  exit 1
}

New-Item -ItemType Directory -Force $stampDir | Out-Null
New-Item -ItemType File -Force $stampPath | Out-Null
(Get-Item $stampPath).LastWriteTime = Get-Date
Write-Host "GCC9 runtime is ready."
