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
# hide_mfc.ps1 -- make this machine's Visual Studio look like one installed
# without MFC and ATL, by renaming its atlmfc folders. -Restore undoes it.
#
# FOR A CI RUNNER. It changes the Visual Studio installation, so it refuses to
# run anywhere else. The hosted image has MFC and ATL installed, so a build that
# passes there says nothing about a Visual Studio without them.
#
# It ends by compiling a program that includes afx.h, which must fail while
# hidden and work once restored. A rename that hides nothing is an error.
[CmdletBinding()]
param([switch]$Restore)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if (-not $env:GITHUB_ACTIONS) { throw 'hide_mfc.ps1 changes the Visual Studio installation. It is for CI runners only.' }

$from, $to = if ($Restore) { 'atlmfc.hidden', 'atlmfc' } else { 'atlmfc', 'atlmfc.hidden' }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
foreach ($vs in @(& $vswhere -all -products * -property installationPath)) {
    Get-ChildItem "$vs\VC\Tools\MSVC\*\$from" -Directory -ErrorAction SilentlyContinue | ForEach-Object {
        Rename-Item -LiteralPath $_.FullName -NewName $to
        Write-Host "$($_.FullName) -> $to"
    }
}

$work = New-Item -ItemType Directory -Force (Join-Path $env:RUNNER_TEMP 'hide_mfc')
Set-Content "$work\probe.cpp" "#define _AFXDLL`n#include <afx.h>`nint main() { return 0; }"
$vs = & $vswhere -latest -version '[18.0,19.0)' -products * -property installationPath
cmd /c "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && cl /nologo /c /MD /EHsc /Fo`"$work\probe.obj`" `"$work\probe.cpp`"" | Out-Host
$compiles = $LASTEXITCODE -eq 0
if ($compiles -ne [bool]$Restore) {
    Write-Host "::error::hide_mfc: afx.h $($compiles ? 'can still be included' : 'is still missing')"
    exit 1
}
Write-Host "MFC and ATL are $($Restore ? 'back' : 'hidden')."
exit 0
