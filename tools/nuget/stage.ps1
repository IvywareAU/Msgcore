param([string]$Repo = 'C:\ivypack\Msgcore')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
Remove-Item stage -Recurse -Force -ErrorAction Ignore
New-Item -ItemType Directory stage\include, stage\licenses | Out-Null

Copy-Item "$Repo\Msgcore_c.h", "$Repo\Msgcore_version.h" stage\include
Copy-Item "$Repo\LICENSE", "$Repo\NOTICE" stage\licenses
Copy-Item README.md stage

foreach ($c in 'Debug', 'Release') {
  $out = "$Repo\out\x64\$c"
  # check_exports.ps1 finds its manifests through the current directory's git repo and
  # changes into it, so run it from the tagged source and come back afterwards.
  Set-Location $Repo
  & "$Repo\tools\ci\check_exports.ps1" -Dll "$out\Msgcore.dll" -Platform x64 -Configuration $c
  Set-Location $PSScriptRoot
  if ($LASTEXITCODE) { throw "$c Msgcore.dll does not match the export manifests" }
  New-Item -ItemType Directory "stage\x64\$c" | Out-Null
  Copy-Item "$out\Msgcore.dll", "$out\Msgcore.pdb", "$Repo\lib\x64\$c\Msgcore.lib" "stage\x64\$c"
}
'Staged.'
