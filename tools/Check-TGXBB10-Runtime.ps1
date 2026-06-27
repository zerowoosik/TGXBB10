param(
    [Parameter(Mandatory=$true)]
    [string]$RuntimePath,

    [string]$Readelf = "C:\bbndk_api\host_10_3_1_12\win32\x86\usr\bin\ntoarmv7-readelf.exe"
)

$ErrorActionPreference = "Stop"

if (!(Test-Path -LiteralPath $RuntimePath)) {
    throw "Runtime file not found: $RuntimePath"
}

if (!(Test-Path -LiteralPath $Readelf)) {
    throw "readelf not found: $Readelf"
}

$versionInfo = & $Readelf --version-info $RuntimePath 2>&1 | Out-String
$dynSyms = & $Readelf -Ws $RuntimePath 2>&1 | Out-String
$comment = & $Readelf -p .comment $RuntimePath 2>&1 | Out-String

$requiredVersions = @(
    "GLIBCXX_3.4.20",
    "GLIBCXX_3.4.26",
    "CXXABI_1.3.9",
    "CXXABI_ARM_1.3.3"
)

$requiredSymbols = @(
    "_ZSt24__throw_out_of_range_fmtPKcz",
    "_ZNSt19_Sp_make_shared_tag5_S_eqERKSt9type_info",
    "_ZdlPvj",
    "_ZdaPvj"
)

$missingVersions = @($requiredVersions | Where-Object { $versionInfo -notmatch [regex]::Escape($_) })
$missingSymbols = @($requiredSymbols | Where-Object { $dynSyms -notmatch [regex]::Escape($_) })

Write-Host "Runtime: $RuntimePath"
Write-Host "Comment:"
Write-Host $comment.Trim()
Write-Host ""

if ($missingVersions.Count -eq 0 -and $missingSymbols.Count -eq 0) {
    Write-Host "RESULT: PASS_COMPATIBLE_QNX_ARMV7_GCC9_LIBSTDCXX"
    exit 0
}

if ($missingVersions.Count -gt 0) {
    Write-Host "Missing versions:"
    $missingVersions | ForEach-Object { Write-Host "  $_" }
}

if ($missingSymbols.Count -gt 0) {
    Write-Host "Missing symbols:"
    $missingSymbols | ForEach-Object { Write-Host "  $_" }
}

Write-Host "RESULT: FAIL_INCOMPATIBLE_LIBSTDCXX"
exit 1
