# Makes build\venule-VERSION-windows-x64.zip and, with Inno Setup 6,
# build\venule-VERSION-setup.exe, from a venule.exe that packaging is given.
# Usage: packaging\windows\pack.ps1 PATH\TO\venule.exe
param([Parameter(Mandatory = $true)][string]$Exe)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..\..')
$version = (Select-String -Path package.blood `
    -Pattern '^\s*version: "(.*)"$').Matches[0].Groups[1].Value
$name = "venule-$version-windows-x64"
$dir = Join-Path build $name
Remove-Item -Recurse -Force $dir -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $dir | Out-Null
Copy-Item $Exe (Join-Path $dir 'venule.exe')
Copy-Item LICENSE, THIRD_PARTY_LICENSES $dir
$zip = Join-Path build "$name.zip"
Remove-Item $zip -ErrorAction SilentlyContinue
Compress-Archive -Path $dir -DestinationPath $zip -CompressionLevel Optimal
Write-Output "Made $zip"

$iscc = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'
if (-not (Test-Path $iscc)) {
    Write-Warning 'Left out the installer: Inno Setup 6 is missing'
    exit 0
}
& $iscc /Qp "/DVersion=$version" "/DFrom=$((Resolve-Path $dir).Path)" `
    "/O$((Resolve-Path build).Path)" packaging\windows\venule.iss
if ($LASTEXITCODE -ne 0) { throw 'Inno Setup failed' }
Write-Output "Made build\venule-$version-setup.exe"
