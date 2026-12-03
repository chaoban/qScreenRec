<#
.SYNOPSIS
  編譯並執行 qScreenRec 自動化測試（Qt Test + CTest）
.DESCRIPTION
  1. 以 -DQSR_BUILD_TESTS=ON 設定到 build-tests\（和 build.ps1 的 build\ 分開，不影響正式版與 MSIX）
  2. 編譯主程式與全部測試（主程式能編過也是檢查的一部分）
  3. 執行 ctest
     預設：只跑單元測試（label unit，約 10 秒）
     -Integration：再加跑真的錄影的整合測試（約 1～2 分鐘，需要已登入且未鎖定的桌面，以及 third_party\ffmpeg\ffmpeg.exe）
  4. 列出每個測試的結果；有失敗時印出 FAIL! 訊息與前後文
  結果另存 build-tests\test-results.xml（JUnit 格式），每個測試的完整輸出在 build-tests\test-logs\<測試名稱>.txt。
  全部通過時結束代碼為 0。
  每次修改功能或修 bug 都要跑，規則見 CLAUDE.md 與 docs\REGRESSION_CHECKLIST.md。
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File scripts\test.ps1
  powershell -ExecutionPolicy Bypass -File scripts\test.ps1 -Integration
  powershell -ExecutionPolicy Bypass -File scripts\test.ps1 -Filter tst_settings
  powershell -ExecutionPolicy Bypass -File scripts\test.ps1 -QtDir C:\Qt\6.6.2\msvc2019_64
#>
param(
    [string]$QtDir = "",
    [string]$Config = "Release",
    [switch]$Integration,
    # 只跑名稱符合的測試（ctest -R），例如 tst_settings 或 "tst_ffmpeg|tst_watermark"
    [string]$Filter = ""
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

# 1. 找 Qt（與 build.ps1 相同：搜尋 C:\Qt\6.*\msvc20*_64，取最新版）
if (-not $QtDir) {
    $cand = Get-ChildItem "C:\Qt" -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^6\.\d+' } |
        Sort-Object { [version]($_.Name -replace '[^\d\.]', '') } -Descending |
        ForEach-Object { Get-ChildItem $_.FullName -Directory | Where-Object { $_.Name -match '^msvc20\d\d_64$' } } |
        Select-Object -First 1
    if (-not $cand) { throw "找不到 Qt6 MSVC 版本，請用 -QtDir 指定，例如 C:\Qt\6.6.2\msvc2019_64" }
    $QtDir = $cand.FullName
}
Write-Host "Qt: $QtDir" -ForegroundColor Cyan

# 2. 找 Visual Studio 與其內附的 cmake / ctest
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { throw "找不到含 C++ 工具的 Visual Studio" }
$cmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) { $cmake = "cmake" }
$ctest = if ($cmake -eq "cmake") { "ctest" } else { Join-Path (Split-Path $cmake) "ctest.exe" }

# 3. 設定與編譯
$Build = Join-Path $Root "build-tests"
& $cmake -S . -B $Build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$QtDir" -DQSR_BUILD_TESTS=ON
if ($LASTEXITCODE) { throw "CMake configure 失敗" }
& $cmake --build $Build --config $Config --parallel
if ($LASTEXITCODE) { throw "編譯失敗（主程式或測試），請先修正編譯錯誤" }

# 4. 執行測試（Qt 的 DLL 從 $QtDir\bin 載入）
$env:PATH = "$QtDir\bin;$env:PATH"
$LogDir = Join-Path $Build "test-logs"
Remove-Item (Join-Path $LogDir "*.txt") -ErrorAction SilentlyContinue  # 只留這次的紀錄
$ctestArgs = @("--test-dir", $Build, "-C", $Config, "--output-on-failure", "--output-junit", "test-results.xml")
if (-not $Integration) { $ctestArgs += @("-L", "unit") }
if ($Filter) { $ctestArgs += @("-R", $Filter) }
Write-Host ("`n執行測試：" + $(if ($Integration) { "單元 + 整合" } else { "單元（加 -Integration 可再跑真實錄影）" })) -ForegroundColor Cyan
& $ctest @ctestArgs
$code = $LASTEXITCODE

# 5. 逐一列出測試結果（讀 build-tests\test-logs\*.txt；Qt Test 的紀錄檔是 UTF-8）
$failedLogs = @()
$logs = @(Get-ChildItem $LogDir -Filter "*.txt" -ErrorAction SilentlyContinue | Sort-Object Name)
if ($logs.Count -gt 0) {
    Write-Host "`n各測試結果（完整輸出在 build-tests\test-logs\）：" -ForegroundColor Cyan
    foreach ($log in $logs) {
        $totals = Get-Content $log.FullName -Encoding UTF8 | Where-Object { $_ -match '^Totals:' } | Select-Object -Last 1
        $ok = $totals -and ($totals -match '\b0 failed')
        if (-not $totals) { $totals = "沒有 Totals 行：測試可能當掉或逾時" }
        if (-not $ok) { $failedLogs += $log }
        Write-Host ("  {0,-26} {1}" -f $log.BaseName, $totals) -ForegroundColor $(if ($ok) { "Gray" } else { "Red" })
    }
}
foreach ($log in $failedLogs) {
    Write-Host ("`n── {0} ──" -f $log.BaseName) -ForegroundColor Red
    $hits = Select-String -Path $log.FullName -Encoding UTF8 -Pattern '^(FAIL!|XPASS|QFATAL|QWARN)' -Context 0, 3
    if ($hits) {
        foreach ($h in $hits) { Write-Host $h.Line; $h.Context.PostContext | Write-Host }
    } else {
        Get-Content $log.FullName -Encoding UTF8 -Tail 20 | Write-Host  # 當掉時沒有 FAIL! 行，印最後 20 行
    }
}

if ($code -eq 0) {
    Write-Host "`n全部測試通過。接著依 docs\REGRESSION_CHECKLIST.md 做受影響模組的手動檢查。" -ForegroundColor Green
} else {
    Write-Host "`n有測試失敗（結束代碼 $code）。失敗訊息如上，完整輸出在 build-tests\test-logs\，彙總在 build-tests\test-results.xml" -ForegroundColor Red
}
exit $code
