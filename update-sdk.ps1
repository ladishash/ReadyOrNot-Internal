# Updates RoN-Internal\SDK from a Dumper-7 dump and rebuilds the DLL.
# If the new SDK doesn't build, the old one is put back.
#
#   powershell -ExecutionPolicy Bypass -File update-sdk.ps1
#   powershell -ExecutionPolicy Bypass -File update-sdk.ps1 -Dump "D:\some folder\CppSDK"

param(
    [string]$Dump,
    [string]$DumpRoot = 'C:\Dumper-7'
)

$ErrorActionPreference = 'Stop'
$Source = Join-Path $PSScriptRoot 'RoN-Internal'
$Sdk = Join-Path $Source 'SDK'
$Backup = Join-Path $Source 'SDK_Backup'
$Release = Join-Path $PSScriptRoot 'x64\Release'
$Work = Join-Path ([IO.Path]::GetTempPath()) ("ron-sdk-" + [guid]::NewGuid().ToString('N').Substring(0, 8))

function Stop-WithMessage($Text) {
    Write-Host $Text -ForegroundColor Red
    if (Test-Path -LiteralPath $Work) { Remove-Item -LiteralPath $Work -Recurse -Force }
    exit 1
}

function Get-GObjects($Folder) {
    $Line = Select-String -LiteralPath (Join-Path $Folder 'Basic.hpp') -Pattern 'GObjects\s*=\s*(0x[0-9A-Fa-f]+)' | Select-Object -First 1
    if ($Line) { $Line.Matches[0].Groups[1].Value } else { 'unknown' }
}

# 1. Find the newest dump
if (-not $Dump) {
    $Newest = Get-ChildItem -Path $DumpRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'CppSDK\SDK\Basic.hpp') } |
        Sort-Object { (Get-Item -LiteralPath (Join-Path $_.FullName 'CppSDK\SDK\Basic.hpp')).LastWriteTime } -Descending | Select-Object -First 1
    if (-not $Newest) { Stop-WithMessage "No dump found in $DumpRoot. Run Dumper-7 in the game first, or use -Dump with the path of its CppSDK folder." }
    $Dump = Join-Path $Newest.FullName 'CppSDK'
}
if (-not (Test-Path -LiteralPath (Join-Path $Dump 'SDK\Basic.hpp'))) { Stop-WithMessage "$Dump isn't a CppSDK folder (it has no SDK\Basic.hpp)." }
Write-Host "Using the dump in $Dump"

# 2. Copy only the files the project needs. A dump has them in two folders, the project in one.
$NewSdk = Join-Path $Work 'SDK'
New-Item -ItemType Directory -Force $NewSdk | Out-Null

$Queue = New-Object System.Collections.Queue
Get-ChildItem -LiteralPath $Source -File | Where-Object { $_.Extension -in '.cpp', '.hpp' } | Select-String -Pattern '^\s*#include\s+"SDK/([^"]+)"' |
    ForEach-Object { $Queue.Enqueue($_.Matches[0].Groups[1].Value) }

$Seen = @{}
while ($Queue.Count -gt 0) {
    $Name = Split-Path $Queue.Dequeue() -Leaf
    if ($Seen[$Name]) { continue }
    $Seen[$Name] = $true

    $File = Join-Path $Dump "SDK\$Name"
    if (-not (Test-Path -LiteralPath $File)) { $File = Join-Path $Dump $Name }
    if (-not (Test-Path -LiteralPath $File)) { Stop-WithMessage "The dump has no $Name. The game update probably removed or renamed it, so the code needs a change first. Nothing was changed." }

    $Head = Get-Content -LiteralPath $File -TotalCount 200
    foreach ($Line in $Head) { if ($Line -match '^\s*#include\s+"([^"]+)"') { $Queue.Enqueue($Matches[1]) } }

    $Target = Join-Path $NewSdk $Name
    if ($Head -match '^\s*#include\s+"\.\./') {
        [IO.File]::WriteAllText($Target, [IO.File]::ReadAllText($File).Replace('#include "../', '#include "'))
    } else {
        Copy-Item -LiteralPath $File $Target
    }
}

$Old = Get-GObjects $Sdk
$New = Get-GObjects $NewSdk
Write-Host "$($Seen.Count) files, GObjects $Old -> $New"
if ($Old -eq $New) { Write-Host 'Same address as before, so this is probably the game version you already had.' -ForegroundColor Yellow }

# 3. Swap it in and build
$MSBuild = $null
$VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path -LiteralPath $VsWhere) { $MSBuild = & $VsWhere -latest -products * -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1 }
if (-not $MSBuild) { Stop-WithMessage 'Could not find MSBuild. Install Visual Studio or its Build Tools. Nothing was changed.' }

if (Test-Path -LiteralPath $Backup) { Remove-Item -LiteralPath $Backup -Recurse -Force }
Rename-Item -LiteralPath $Sdk 'SDK_Backup'
$Built = $false
try {
    Copy-Item -LiteralPath $NewSdk $Sdk -Recurse

    Write-Host 'Building...'
    $env:CL = '/MP4'
    $Out = Join-Path $Work 'out\'
    $Log = & $MSBuild (Join-Path $Source 'RoN-Internal.vcxproj') /t:Rebuild /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$Out" "/p:IntDir=$(Join-Path $Work 'obj\')" /v:minimal /nologo
    $Built = $LASTEXITCODE -eq 0
}
finally {
    if (-not $Built) {
        if (Test-Path -LiteralPath $Sdk) { Remove-Item -LiteralPath $Sdk -Recurse -Force }
        Rename-Item -LiteralPath $Backup 'SDK'
    }
}

if (-not $Built) {
    $Log | Select-String ': (fatal )?error ' | ForEach-Object { ($_.Line -replace '\s*\[[^\]]*\]\s*$', '').Trim() } | Select-Object -Unique -First 5 | ForEach-Object { Write-Host $_ }
    Stop-WithMessage 'The new SDK does not build with the code yet, so your old SDK was put back. The errors above say what changed.'
}

# 4. Put the DLL in place
New-Item -ItemType Directory -Force $Release | Out-Null
try {
    Copy-Item -LiteralPath (Join-Path $Out 'RoN-Internal.dll') $Release -Force
    Copy-Item -LiteralPath (Join-Path $Out 'RoN-Internal.pdb') $Release -Force
} catch {
    Stop-WithMessage 'The new SDK is in and it builds, but the old DLL is still in use. Press End in the game or close it, then run this again.'
}
Remove-Item -LiteralPath $Work -Recurse -Force
Write-Host "Done. Inject $(Join-Path $Release 'RoN-Internal.dll') and look for 'SDK matches this game'." -ForegroundColor Green
