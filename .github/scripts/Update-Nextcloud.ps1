# Updates an installed Nextcloud client in place with the files next to this script.
# Run from the extracted nextcloud-portable.zip:
#   powershell -ExecutionPolicy Bypass -File .\Update-Nextcloud.ps1
# Optional: -InstallDir "D:\Apps\Nextcloud"
[CmdletBinding()]
param(
    [string]$InstallDir,
    [string]$Source = $PSScriptRoot
)

$ErrorActionPreference = 'Stop'

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this script as administrator (right click PowerShell, Run as administrator).'
}

if (-not (Test-Path -LiteralPath (Join-Path $Source 'nextcloud.exe'))) {
    throw "nextcloud.exe not found in $Source. Extract nextcloud-portable.zip first and run the script from that folder."
}

function Find-InstallDir {
    $running = Get-Process -Name nextcloud -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($running -and $running.Path) { return Split-Path -Parent $running.Path }

    foreach ($key in 'HKLM:\SOFTWARE\Nextcloud', 'HKLM:\SOFTWARE\WOW6432Node\Nextcloud') {
        $value = (Get-ItemProperty -Path $key -ErrorAction SilentlyContinue).'(default)'
        if ($value -and (Test-Path -LiteralPath (Join-Path $value 'nextcloud.exe'))) { return $value }
    }

    $default = Join-Path $env:ProgramFiles 'Nextcloud'
    if (Test-Path -LiteralPath (Join-Path $default 'nextcloud.exe')) { return $default }
    return $null
}

if (-not $InstallDir) { $InstallDir = Find-InstallDir }
if (-not $InstallDir -or -not (Test-Path -LiteralPath (Join-Path $InstallDir 'nextcloud.exe'))) {
    throw 'Could not find the installed Nextcloud client. Pass -InstallDir "<folder that contains nextcloud.exe>".'
}
Write-Host "Installed client: $InstallDir"

Write-Host 'Stopping Nextcloud...'
Get-Process -Name nextcloud, nextcloudcmd -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2

$backup = "$InstallDir.backup-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
Write-Host "Backing up to $backup"
robocopy $InstallDir $backup /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Backup failed (robocopy exit code $LASTEXITCODE). Nothing was changed." }

# Explorer keeps the shell extension DLLs loaded, so it must be restarted to replace them.
Write-Host 'Restarting Explorer to release the shell extension...'
Stop-Process -Name explorer -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 2

try {
    Write-Host 'Copying new files...'
    robocopy $Source $InstallDir /E /R:3 /W:2 /NFL /NDL /NJH /NJS /NP /XF 'Update-Nextcloud.ps1' | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "Copy failed (robocopy exit code $LASTEXITCODE). The old version is in $backup." }
} finally {
    Start-Process explorer.exe
}

Write-Host 'Starting Nextcloud...'
Start-Process -FilePath (Join-Path $InstallDir 'nextcloud.exe')
Write-Host "Done. To undo, copy the contents of $backup back over $InstallDir."
