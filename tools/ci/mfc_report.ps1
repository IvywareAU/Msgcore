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
# mfc_report.ps1 -- what a build still takes from MFC and ATL: the MFC and ATL
# DLLs it imports, and every header it opened from Visual Studio's atlmfc folder.
#
# IT ONLY REPORTS. Findings do not change the exit code until the caller passes
# -Enforce, which is for the day the libraries stop using MFC. A run that could
# not measure anything does fail (exit 2): "nothing found" and "nothing looked at"
# must not print the same thing.
#
# HOW THE HEADERS ARE FOUND. Build with the environment variable
#     _CL_=/sourceDependencies <existing folder>
# and cl.exe writes one .json per source file, naming every header it opened. A
# source that uses the precompiled header lists only what it opens after it, and
# stdafx.cpp lists what is inside it, so read together they are complete. The
# resource compiler has no such switch: -Rc runs the script through cl's
# preprocessor instead, so rc.exe's own view is reproduced, not observed.
#
#   pwsh tools\ci\mfc_report.ps1 -Name 'Msgcore Debug|x64' -Deps out\deps `
#        -Rc Msgcore.rc -Dll out\x64\Debug\Msgcore.dll -Out out\mfc-report.txt
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Name,
    [Parameter(Mandatory)][string]$Deps,       # the folder of .json files
    [string]$Rc,                               # the resource script, when the build has one
    [string]$Dll,                              # the DLL; a static library imports nothing
    [string]$Out,                              # also write the report here
    [switch]$Enforce                           # exit 1 when anything is found
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

function Stop-Unmeasured([string]$why) {
    Write-Host "::error::mfc_report ($Name): $why"
    exit 2
}

# ------------------------------------------------------------------ headers ---
$files = @(Get-ChildItem $Deps -Filter *.json -File -ErrorAction SilentlyContinue)
if (-not $files) { Stop-Unmeasured "no .json in $Deps; was _CL_=/sourceDependencies set for the build?" }

$openedBy = @{}        # header -> the sources that opened it
$anyHeader = $false
function Add-Header([string]$header, [string]$source) {
    if ($header -notmatch '[\\/]atlmfc[\\/]') { return }
    $key = ($header -replace '^.*[\\/]atlmfc[\\/]', '').ToLowerInvariant() -replace '\\', '/'
    if (-not $openedBy.ContainsKey($key)) { $openedBy[$key] = [System.Collections.Generic.HashSet[string]]::new() }
    [void]$openedBy[$key].Add($source)
}
foreach ($file in $files) {
    $data = (Get-Content -Raw -LiteralPath $file.FullName | ConvertFrom-Json).Data
    $source = $file.Name -replace '\.json$', ''
    foreach ($header in $data.Includes) { $anyHeader = $true; Add-Header $header $source }
}
if (-not $anyHeader) { Stop-Unmeasured "the .json files in $Deps name no header at all" }

function Find-VisualStudio {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    & $vswhere -latest -version '[18.0,19.0)' -products * -property installationPath
}
function Invoke-VCTool([string]$command) {
    cmd /c "call `"$(Find-VisualStudio)\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && $command"
}

if ($Rc) {
    # With /E the headers go to stderr and the text to stdout; keep the first.
    $listing = @(Invoke-VCTool "cl /nologo /TC /DRC_INVOKED /showIncludes /E `"$Rc`" 2>&1 >nul")
    $headers = @($listing | ForEach-Object { if ($_ -match '([A-Za-z]:[\\/].*\.\w+)\s*$') { $Matches[1] } })
    if (-not $headers) { Stop-Unmeasured "cl listed no header for ${Rc}: $($listing -join ' / ')" }
    foreach ($header in $headers) { Add-Header $header (Split-Path $Rc -Leaf) }
}

# ------------------------------------------------------------------ imports ---
$imports = @()
if ($Dll) {
    if (-not (Test-Path $Dll)) { Stop-Unmeasured "$Dll does not exist" }
    $all = @(Invoke-VCTool "dumpbin /nologo /dependents `"$Dll`"" |
             ForEach-Object { if ($_ -match '^\s+(\S+\.dll)\s*$') { $Matches[1] } })
    if (-not $all) { Stop-Unmeasured "dumpbin listed no import of $Dll" }
    $imports = @($all | Where-Object { $_ -match '^(mfc|atl)\d+\w*\.dll$' })
}

# ------------------------------------------------------------------- report ---
$sources = @($openedBy.Values | ForEach-Object { $_ } | Sort-Object -Unique)
$report = [System.Collections.Generic.List[string]]::new()
$report.Add("### MFC and ATL: $Name")
$report.Add('')
$report.Add("- Imports: $(if (-not $Dll) { 'not a DLL' } elseif ($imports) { $imports -join ', ' } else { 'none' })")
$report.Add("- Headers opened from ``atlmfc``: $($openedBy.Count), by $($sources.Count) of $($files.Count + [int][bool]$Rc) files")
if ($openedBy.Count) {
    $report.Add('')
    $report.Add('<details><summary>Headers</summary>')
    $report.Add('')
    $report.Add('| Header | Opened by |')
    $report.Add('| --- | --- |')
    foreach ($key in $openedBy.Keys | Sort-Object) { $report.Add("| $key | $(@($openedBy[$key] | Sort-Object) -join ', ') |") }
    $report.Add('')
    $report.Add('</details>')
}
$report.Add('')
$report[0..3] | Write-Host
if ($Out) { Set-Content -LiteralPath $Out -Value $report -Encoding utf8NoBOM }
if ($env:GITHUB_STEP_SUMMARY) { Add-Content -LiteralPath $env:GITHUB_STEP_SUMMARY -Value $report -Encoding utf8 }

if ($Enforce -and ($imports -or $openedBy.Count)) {
    Write-Host "::error::$Name still uses MFC or ATL: $($imports.Count) import(s), $($openedBy.Count) header(s)"
    exit 1
}
exit 0
