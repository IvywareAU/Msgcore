# Copyright © 2026 Khrustal & Mann
#              MELBOURNE, VICTORIA, AUSTRALIA, 3000
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
# implied. See the License for the specific language governing
# permissions and limitations under the License.
#
# baseline_common.ps1 -- what tests\baseline\run_baseline.ps1 here and
# baseline-check\run_baseline.ps1 in Targetcore share. Dot-source it.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false     # exit codes are checked by hand

$script:BaselineFailures = [System.Collections.Generic.List[string]]::new()

function Add-BaselineFailure([string]$message) {
    $script:BaselineFailures.Add($message)
    Write-Host "  FAIL  $message"
    if ($env:GITHUB_ACTIONS) { Write-Host "::error::$message" }
}

# Put the VS 2026 compiler for $Platform into this process's environment.
function Use-VisualStudio([string]$Platform) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "vswhere.exe not found at $vswhere" }
    $vs = & $vswhere -latest -version '[18.0,19.0)' -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Visual Studio 2026 with the C++ tools was not found' }
    $arch = if ($Platform -eq 'Win32') { 'x64_x86' } else { 'x64' }
    $lines = cmd /c "call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" $arch >nul 2>&1 && set"
    if ($LASTEXITCODE) { throw "vcvarsall.bat $arch failed" }
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] }
    }
}

# The switches a program needs to use the DLLs of one configuration.
function Get-CompilerSwitches([string]$Configuration) {
    $common = '/nologo', '/EHsc', '/Zc:wchar_t', '/DWIN32', '/D_CONSOLE', '/D_UNICODE', '/DUNICODE'
    if ($Configuration -eq 'Debug') { $common + '/MDd', '/D_DEBUG' } else { $common + '/MD', '/O2', '/DNDEBUG' }
}

# What to add for a program that uses MFC. tests\test_mfc.h reads the first.
$script:MfcSwitches = '/DMSGCORE_TEST_MFC', '/D_AFXDLL'

# The Windows libraries that afx.h names by itself, for programs without it.
$script:SystemLibraries = 'user32.lib', 'ole32.lib', 'oleaut32.lib', 'advapi32.lib', 'shell32.lib'

function Get-ComLibrary([string]$Configuration) {
    if ($Configuration -eq 'Debug') { 'comsuppwd.lib' } else { 'comsuppw.lib' }
}

# Compile and link one program. A program that does not build is an error and
# not a finding: nothing after it would mean anything.
function Build-Program([string]$Exe, [string[]]$Switches, [string[]]$Sources, [string[]]$Libraries, [string]$LibDir) {
    $objects = "$Exe.obj"
    New-Item -ItemType Directory -Force $objects | Out-Null
    & cl $Switches "/Fo$objects\" "/Fd$objects\vc.pdb" $Sources /link "/LIBPATH:$LibDir" $Libraries "/OUT:$Exe" | Out-Host
    if ($LASTEXITCODE) { throw "$Exe did not build (cl exit $LASTEXITCODE)" }
}

# Run one program and record a failure if it returns anything but 0. One that is
# still running after $Minutes is stopped: a Debug program that aborts waits at a
# dialog that nobody on a runner can close.
function Invoke-Check([string]$Name, [string]$Exe, [string[]]$Arguments, [int]$Minutes = 5) {
    Write-Host "== $Name"
    $start = [System.Diagnostics.ProcessStartInfo]::new((Get-Command $Exe -CommandType Application | Select-Object -First 1).Source)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = (Get-Location).ProviderPath
    foreach ($argument in $Arguments) { $start.ArgumentList.Add($argument) }
    $process = [System.Diagnostics.Process]::Start($start)
    if (-not $process.WaitForExit($Minutes * 60000)) {
        $process.Kill($true)
        $process.WaitForExit()
        Add-BaselineFailure "$Name (stopped after $Minutes minutes)"
    }
    elseif ($process.ExitCode) { Add-BaselineFailure "$Name (exit $($process.ExitCode))" }
}

# $Names is what class_sizes printed. Every class the headers export has to be
# in it, or a class added later would never be measured.
function Test-ClassList([string]$Repo, [string]$Marker, [string[]]$Names) {
    $pattern = "^\s*(?:class|struct)\s+(?:$Marker)\s+(\w+)"
    $exported = Get-ChildItem $Repo -File | Where-Object Extension -in '.h', '.hpp' |
        Select-String -Pattern $pattern | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique
    if (-not $exported) { throw "no exported class found in $Repo" }
    foreach ($name in $exported) {
        if ($name -notin $Names) { Add-BaselineFailure "$name is exported, but class_sizes.cpp does not measure it" }
    }
}

# Save "name size" lines with LF line ends, as they are in the repository.
function Save-ClassSizes([string]$Path, [string[]]$Measured) {
    [System.IO.File]::WriteAllText($Path, ($Measured -join "`n") + "`n")
}

# Compare "name size" lines with a recorded list and name each class that moved.
function Compare-ClassSizes([string[]]$Measured, [string]$Reference) {
    Write-Host '== class sizes'
    if (-not (Test-Path $Reference)) {
        Add-BaselineFailure "no recorded class sizes: $Reference"
        return
    }
    $want = @{}
    foreach ($line in Get-Content $Reference) { if ($line -match '^(\S+) (\d+)$') { $want[$Matches[1]] = $Matches[2] } }
    $got = @{}
    foreach ($line in $Measured) { if ($line -match '^(\S+) (\d+)$') { $got[$Matches[1]] = $Matches[2] } }
    $before = $script:BaselineFailures.Count
    foreach ($name in @($want.Keys) + @($got.Keys) | Sort-Object -Unique) {
        if ($want[$name] -ne $got[$name]) {
            Add-BaselineFailure "sizeof($name) was $($want[$name] ?? 'not recorded'), is $($got[$name] ?? 'not measured')"
        }
    }
    if ($script:BaselineFailures.Count -eq $before) { Write-Host "  same: $($got.Count) classes" }
}

# Print every measured file that is not the recorded one, so that a CI log is
# enough to record it. Anything but plain ASCII with LF line ends is base64.
function Show-NewResults([string]$Out, [string]$Reference) {
    foreach ($file in Get-ChildItem $Out -File | Sort-Object Name) {
        $bytes = [System.IO.File]::ReadAllBytes($file.FullName)
        $encoded = [Convert]::ToBase64String($bytes)
        $recorded = Join-Path $Reference $file.Name
        if ((Test-Path $recorded) -and
            [Convert]::ToBase64String([System.IO.File]::ReadAllBytes($recorded)) -ceq $encoded) { continue }
        $plain = -not ($bytes | Where-Object { $_ -gt 126 -or ($_ -lt 32 -and $_ -ne 10) } | Select-Object -First 1)
        Write-Host "::group::Measured $($file.Name) ($($bytes.Length) bytes, $($plain ? 'text' : 'base64'))"
        if ($plain) { Write-Host ([System.Text.Encoding]::ASCII.GetString($bytes)) -NoNewline }
        else { Write-Host ($encoded -replace '(.{100})(?=.)', "`$1`n") }
        Write-Host '::endgroup::'
    }
}

# Print the verdict and return the exit code.
function Complete-Baseline([string]$Out, [string]$Reference) {
    Write-Host ''
    if ($script:BaselineFailures.Count) {
        Show-NewResults $Out $Reference
        Write-Host "$($script:BaselineFailures.Count) difference(s) from the baseline. What was measured is in $Out"
        return 1
    }
    Write-Host 'Everything matches the baseline.'
    return 0
}
