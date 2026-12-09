param(
    [ValidateSet('arm64', 'x64')] [string]$Arch = 'arm64',
    [ValidateSet('Debug', 'Release')] [string]$Config = 'Debug',
    [switch]$NoTest
)
$ErrorActionPreference = 'Stop'

$tools = @{ arm64 = 'Microsoft.VisualStudio.Component.VC.Tools.ARM64'; x64 = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }[$Arch]
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires $tools -property installationPath
if (-not $vs) { throw "No Visual Studio with the $Arch C++ tools found (see plan 1, task 1, step 3)." }

$hostArch = @{ ARM64 = 'arm64'; AMD64 = 'amd64' }[$env:PROCESSOR_ARCHITECTURE]
$targetArch = @{ arm64 = 'arm64'; x64 = 'amd64' }[$Arch]

Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=$targetArch -host_arch=$hostArch"

Set-Location (Split-Path $PSScriptRoot)   # repo root, where CMakePresets.json is
$preset = "$Arch-$($Config.ToLower())"
cmake --preset $preset
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build --preset $preset
if ($LASTEXITCODE) { exit $LASTEXITCODE }
# arm64 tests can't run on an x64 host; on an ARM64 host, x64 tests run under emulation
if ($NoTest -or ($Arch -eq 'arm64' -and $hostArch -eq 'amd64')) { exit 0 }
ctest --preset $preset
if ($LASTEXITCODE) { exit $LASTEXITCODE }
