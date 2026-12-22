# Installs the package into a throwaway .vcxproj, as an outside user would, then builds
# and runs it in Debug and Release. The program is the example in README.md, so that is
# tested too. $Work must be outside the MSCS tree.
param(
  [Parameter(Mandatory)][string]$Version,
  [string]$Feed   = 'C:\ivypack\feed',      # or https://api.nuget.org/v3/index.json
  [string]$Work   = 'C:\ivypack\msgcore-smoketest',
  [string]$Expect = 'MSGCORE PACKAGE OK'
)
$ErrorActionPreference = 'Stop'
$example = [regex]::Match([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'README.md')), '(?s)```c\r?\n(.*?)```')
if (-not $example.Success) { throw 'README.md has no C example' }
if (Test-Path $Work) {
  if (-not (Test-Path "$Work\consumer.vcxproj")) { throw "$Work exists and is not a test folder" }
  Remove-Item $Work -Recurse -Force
}
New-Item -ItemType Directory $Work | Out-Null
[IO.File]::WriteAllText("$Work\consumer.c", $example.Groups[1].Value)

# Private package folder and caches, so a cached copy of the same version is never used.
$env:NUGET_PACKAGES = "$Work\cache"
$env:NUGET_HTTP_CACHE_PATH = "$Work\http"
@"
<?xml version="1.0" encoding="utf-8"?>
<configuration>
  <config><add key="repositoryPath" value="packages" /></config>
  <packageSources><clear /><add key="feed" value="$Feed" /></packageSources>
</configuration>
"@ | Set-Content "$Work\nuget.config"
@"
<?xml version="1.0" encoding="utf-8"?>
<packages>
  <package id="Ivyware.Msgcore" version="$Version" targetFramework="native" />
</packages>
"@ | Set-Content "$Work\packages.config"
$m = "packages\Ivyware.Msgcore.$Version\build\native\Ivyware.Msgcore.targets"
@"
<?xml version="1.0" encoding="utf-8"?>
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Debug|x64"><Configuration>Debug</Configuration><Platform>x64</Platform></ProjectConfiguration>
    <ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration>
    <ProjectConfiguration Include="Release|Win32"><Configuration>Release</Configuration><Platform>Win32</Platform></ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals"><ProjectGuid>{2F6B9C31-7A0D-4E58-B1C4-93E7D5A80F16}</ProjectGuid><WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion></PropertyGroup>
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.Default.props" />
  <PropertyGroup Label="Configuration">
    <ConfigurationType>Application</ConfigurationType><PlatformToolset>v145</PlatformToolset>
    <UseDebugLibraries>false</UseDebugLibraries>
    <UseDebugLibraries Condition="'`$(Configuration)'=='Debug'">true</UseDebugLibraries>
  </PropertyGroup>
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.props" />
  <PropertyGroup><OutDir>`$(ProjectDir)out\`$(Platform)\`$(Configuration)\</OutDir><IntDir>`$(ProjectDir)obj\`$(Platform)\`$(Configuration)\</IntDir></PropertyGroup>
  <ItemDefinitionGroup><ClCompile><WarningLevel>Level3</WarningLevel></ClCompile><Link><SubSystem>Console</SubSystem></Link></ItemDefinitionGroup>
  <ItemGroup><ClCompile Include="consumer.c" /><None Include="packages.config" /></ItemGroup>
  <Import Project="`$(VCTargetsPath)\Microsoft.Cpp.targets" />
  <Import Project="$m" Condition="Exists('$m')" />
</Project>
"@ | Set-Content "$Work\consumer.vcxproj"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -version '[18.0,19.0)' -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
$msbuild = "$vs\MSBuild\Current\Bin\amd64\MSBuild.exe"
$proj = "$Work\consumer.vcxproj"

& $msbuild $proj /nologo /v:minimal /t:Restore /p:RestorePackagesConfig=true /p:Configuration=Release /p:Platform=x64
if ($LASTEXITCODE) { throw 'Restore failed' }

$savedPath = $env:PATH
Push-Location $Work   # the example writes a file
try {
  # Only Windows itself, so the DLLs must come from beside the program.
  $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
  foreach ($c in 'Debug', 'Release') {
    & $msbuild $proj /nologo /v:minimal /p:Configuration=$c /p:Platform=x64
    if ($LASTEXITCODE) { throw "$c build failed" }
    $out = & "$Work\out\x64\$c\consumer.exe"
    $code = $LASTEXITCODE
    $out
    if ($code -or $out[-1] -ne $Expect) { throw "$c program failed (exit $code)" }
  }
  $log = & $msbuild $proj /nologo /v:minimal /p:Configuration=Release /p:Platform=Win32
  if (-not $LASTEXITCODE -or "$log" -notmatch 'supports x64 only') { throw 'A Win32 build was not refused' }
} finally { $env:PATH = $savedPath; Pop-Location }
'Package OK: Debug and Release build and run; Win32 is refused.'
exit 0
