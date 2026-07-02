$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$docker = "C:\Program Files\Docker\Docker\resources\bin\docker.exe"

$env:DOCKER_CONFIG = "C:\bb10dev\.docker-codex"
$env:PATH = "C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem;C:\Windows\System32\WindowsPowerShell\v1.0"

& $docker run --rm `
  -v "bb10-gcc9-work:/work" `
  -v "${projectRoot}:/workspace" `
  "sw7ft/bb10-gcc9" `
  bash -lc "tr -d '\r' < /workspace/tools/build_tdlib_wrapper_gcc9.sh > /tmp/build_tdlib_wrapper_gcc9.sh && bash /tmp/build_tdlib_wrapper_gcc9.sh"

if ($LASTEXITCODE -ne 0) {
  exit $LASTEXITCODE
}
