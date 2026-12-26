# Elemental MOBA — install from this folder (pendrive) on Windows 10 / 11. Nothing else to install: the programs are ready.
# Double-click install-windows.cmd, or:  powershell -ExecutionPolicy Bypass -File install-windows.ps1 [folder]
# [U-593] Runs the setup program from this folder (Start menu entry, desktop shortcut, uninstaller); without it, copies
# the programs into <folder>\elemental-moba (default: your user folder) with a desktop shortcut.
# An older copy is updated in place: your settings, replays and own champions stay.
param([string]$Parent = $env:USERPROFILE)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

$setup = Get-ChildItem -Path $here -Filter "elemental-moba-setup-*.exe" | Sort-Object Name | Select-Object -Last 1
if ($setup) {
    Write-Host "== setup program: $($setup.Name)"
    $p = Start-Process -FilePath $setup.FullName -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "The setup did not finish (code $($p.ExitCode))." }
    Write-Host ""
    Write-Host "Done. Start: the Start menu or the desktop icon 'Elemental MOBA'"
    Write-Host ("Public server: Multiplayer -> Direct connect -> " + (Get-Content (Join-Path $here "SERVER.txt")))
    exit 0
}

# no setup program here (an older pendrive): the programs + the game files
$game = Join-Path $Parent "elemental-moba"
Write-Host "== 1/2 game files -> $game"
New-Item -ItemType Directory -Force -Path $Parent | Out-Null
$archive = Join-Path $here "elemental-moba-source.tar.gz"
$manifest = tar.exe -xOzf $archive elemental-moba/install/game-files.txt
if ($LASTEXITCODE -ne 0) { throw "Could not read the file list." }
$exclude = @(foreach ($path in $manifest) {
    if (($path -like "custom_champions/*.champ" -or $path -like "custom_maps/*.emap") -and
        (Test-Path -LiteralPath (Join-Path $game $path))) {
        "--exclude=elemental-moba/$path"
    }
})
tar.exe -xzf $archive -C $Parent @exclude
if ($LASTEXITCODE -ne 0) { throw "Could not unpack the game (tar.exe failed)." }

Write-Host "== 2/2 programs and shortcut"
Copy-Item -Force (Join-Path $here "windows-programs\*") $game
$link = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path ([Environment]::GetFolderPath("Desktop")) "Elemental MOBA.lnk"))
$link.TargetPath = Join-Path $game "elemental_moba.exe"
$link.WorkingDirectory = $game
$link.Save()

Write-Host ""
Write-Host "Done. Start: the 'Elemental MOBA' icon on the desktop, or $game\elemental_moba.exe"
Write-Host ("Public server: Multiplayer -> Direct connect -> " + (Get-Content (Join-Path $game "SERVER.txt")))
