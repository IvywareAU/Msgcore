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
# run_baseline.ps1 -- compare a built Msgcore.dll with what 4.2.1 did: class
# sizes, saved stores, log files and the unit suites. Build Msgcore(2026).vcxproj
# in the same configuration first. README.md beside this file says what is
# recorded and how to record it again.
#
#   pwsh tests\baseline\run_baseline.ps1 -Platform x64 -Configuration Debug
#   pwsh tests\baseline\run_baseline.ps1 -Platform x64 -Configuration Debug -Record
#
# Everything measured goes to out\baseline\<Platform>-<Configuration>\, matching
# or not. -Record copies it over the reference files as well.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('x64', 'Win32')][string]$Platform,
    [Parameter(Mandatory)][ValidateSet('Debug', 'Release')][string]$Configuration,
    [string]$LibDir,       # where Msgcore.lib is; found by itself in a clone and in the MSCS tree
    [switch]$Record
)
. "$PSScriptRoot\baseline_common.ps1"

$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$dll  = "$repo\out\$Platform\$Configuration\Msgcore.dll"
if (-not (Test-Path $dll)) { throw "$dll is missing: build $Configuration|$Platform first" }
if (-not $LibDir) {
    $LibDir = "$repo\lib\$Platform\$Configuration", "$repo\..\lib\$Platform\$Configuration" |
        Where-Object { Test-Path "$_\Msgcore.lib" } | Select-Object -First 1
    if (-not $LibDir) { throw "no Msgcore.lib for $Configuration|$Platform" }
}

$out       = "$repo\out\baseline\$Platform-$Configuration"
$bin       = "$out\bin"
$results   = "$out\results"
$reference = "$PSScriptRoot\reference"
$sizes     = "class-sizes-$Platform-$Configuration.txt".ToLowerInvariant()
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $bin, $results | Out-Null
Copy-Item $dll $bin

Use-VisualStudio $Platform
$switches  = @(Get-CompilerSwitches $Configuration) + '/std:c++17', "/I$repo"
$libraries = 'Msgcore.lib', (Get-ComLibrary $Configuration)

Build-Program "$bin\class_sizes.exe" $switches "$PSScriptRoot\class_sizes.cpp" $libraries $LibDir
Build-Program "$bin\reference_files.exe" $switches `
    "$PSScriptRoot\reference_files.cpp", "$repo\tests\uicorpus\bodydump.c" $libraries $LibDir
Build-Program "$bin\msgcore_suite.exe" $switches `
    @('SuiteMain', 'TestFramework', 'MsgcoreSuite', 'MsgcoreCApiSuite' | ForEach-Object { "$repo\tests\$_.cpp" }) `
    $libraries $LibDir

Build-Program "$bin\out_of_memory.exe" $switches "$repo\tests\out_of_memory.cpp" $libraries $LibDir

# No Msgcore and no MFC: ASSERT, VERIFY and TRACE0 as a program without MFC gets them.
Build-Program "$bin\debug_macros.exe" ($switches -ne '/D_AFXDLL') "$repo\tests\debug_macros.cpp" @() $LibDir

# P2PString in a program without MFC, then beside CString in one with it.
Build-Program "$bin\string_tests.exe" ($switches -ne '/D_AFXDLL') "$repo\tests\string_tests.cpp" `
    @('oleaut32.lib', 'user32.lib') $LibDir
Build-Program "$bin\string_tests_mfc.exe" ($switches + '/DMSGCORE_TEST_MFC') "$repo\tests\string_tests.cpp" `
    $libraries $LibDir

$measured = @(& "$bin\class_sizes.exe")
if ($LASTEXITCODE) { throw "class_sizes.exe failed (exit $LASTEXITCODE)" }
Save-ClassSizes "$results\$sizes" $measured
Test-ClassList $repo 'Msgcore_EXT|Msgcore_API' @($measured | ForEach-Object { ($_ -split ' ')[0] })
if (-not $Record) { Compare-ClassSizes $measured "$reference\$sizes" }

$folders = if ($Record) { @($results) } else { @($results, $reference) }
Invoke-Check 'saved stores and logs' "$bin\reference_files.exe" $folders

Invoke-Check 'P2PString' "$bin\string_tests.exe" @()
Invoke-Check 'P2PString beside CString' "$bin\string_tests_mfc.exe" @()

Invoke-Check 'ASSERT without MFC' "$bin\debug_macros.exe" @()

Invoke-Check 'out of memory' "$bin\out_of_memory.exe" @("$out\out-of-memory")

Push-Location $bin
try { Invoke-Check 'unit suites' "$bin\msgcore_suite.exe" @() } finally { Pop-Location }

if ($Record) {
    Copy-Item "$results\*" $reference -Force
    Write-Host "Recorded in $reference. Read the difference before committing it."
}
exit (Complete-Baseline $results $reference)
