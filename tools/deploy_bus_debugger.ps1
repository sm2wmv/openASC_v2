<#
.SYNOPSIS
Copy only the bus debugger to a Raspberry Pi over SSH, then create its venv.
.EXAMPLE
.\tools\deploy_bus_debugger.ps1 -Target mike@raspberrypi.local
.EXAMPLE
.\tools\deploy_bus_debugger.ps1 -Target mike@192.168.1.50 -Start -SerialPort /dev/ttyUSB0
.EXAMPLE
.\tools\deploy_bus_debugger.ps1 -Target pi@192.168.1.85 -InstallService
.EXAMPLE
.\tools\deploy_bus_debugger.ps1 -PackageOnly
#>
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [string]$Target,
    [ValidateRange(1, 65535)][int]$SshPort = 22,
    [string]$Destination = 'openasc-bus-debugger',
    [string]$SerialPort = '/dev/ttyUSB0',
    [ValidateRange(1, 65535)][int]$HttpPort = 8765,
    [switch]$Start,
    [switch]$InstallService,
    [switch]$PackageOnly
)
$ErrorActionPreference = 'Stop'
if ($Start -and $InstallService) { throw 'Choose -Start for a foreground session or -InstallService for automatic startup.' }
if (-not $PackageOnly -and $Target -notmatch '^(?:[A-Za-z0-9_][A-Za-z0-9_.-]*@)?[A-Za-z0-9][A-Za-z0-9.-]*$') {
    throw 'Supply -Target user@hostname (or user@IPv4-address). SSH must be enabled on the Pi.'
}
if ($Destination -notmatch '^[A-Za-z0-9][A-Za-z0-9_./-]*$' -or ($Destination -split '/') -contains '..') {
    throw '-Destination must be a relative directory under the remote user home, without spaces or parent traversals.'
}
if ($SerialPort -notmatch '^/dev/[A-Za-z0-9_./:-]+$') {
    throw '-SerialPort must be a /dev/ device path.'
}
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$packageDirectory = Join-Path $repoRoot 'build/bus-debugger'
$archivePath = Join-Path $packageDirectory 'openasc-bus-debugger.tar.gz'
New-Item -ItemType Directory -Force -Path $packageDirectory | Out-Null
Get-Command tar -ErrorAction Stop | Out-Null
& tar -czf $archivePath '--exclude=__pycache__' -C $repoRoot tools/bus_debugger.py tools/install_bus_debugger_service.py tools/import_station_config.py tools/bus_monitor docs/BUS_DEBUGGER.md docs/WMV_PROTOCOL.md
if ($LASTEXITCODE -ne 0) { throw 'Creating the debugger archive failed.' }
Write-Host "Packaged debugger: $archivePath"
if ($PackageOnly) { return }
Get-Command ssh, scp -ErrorAction Stop | Out-Null

# Target and Destination are validated above; no credentials are stored here.
& ssh -p $SshPort $Target "mkdir -p -- '$Destination'"
if ($LASTEXITCODE -ne 0) { throw 'Could not create the destination on the Pi.' }
& scp -P $SshPort $archivePath "${Target}:$Destination/debugger-upload.tar.gz"
if ($LASTEXITCODE -ne 0) { throw 'Copying the debugger to the Pi failed.' }
$installScript = @'
set -eu
cd "$HOME/__DIRECTORY__"
tar -xzf debugger-upload.tar.gz
python3 -c 'import sys; print("Pi Python: " + sys.version.split()[0]); sys.exit("Python 3.7.2 or newer is required") if sys.version_info < (3, 7, 2) else None'
python3 -m venv .venv
.venv/bin/python -m pip install -r tools/bus_monitor/requirements.txt
printf '\nDebugger installed. Run with:\n'
printf 'cd "$HOME/__DIRECTORY__" && .venv/bin/python tools/bus_debugger.py --port __SERIAL__ --host 0.0.0.0 --http-port __HTTP__\n'
'@
$installScript = $installScript.Replace('__DIRECTORY__', $Destination).Replace('__SERIAL__', $SerialPort).Replace('__HTTP__', [string]$HttpPort)
# Feed a script on stdin, avoiding Windows-to-POSIX nested command quoting.
$installScript.Replace("`r", '') | & ssh -p $SshPort $Target 'sh -s'
if ($LASTEXITCODE -ne 0) { throw 'Pi setup failed. Ensure python3, python3-venv and tar are installed; see docs/BUS_DEBUGGER.md.' }
if ($InstallService) {
    $serviceCommand = 'cd "$HOME/__DIRECTORY__" && .venv/bin/python tools/install_bus_debugger_service.py --port __SERIAL__ --http-port __HTTP__'
    $serviceCommand = $serviceCommand.Replace('__DIRECTORY__', $Destination).Replace('__SERIAL__', $SerialPort).Replace('__HTTP__', [string]$HttpPort)
    Write-Host 'Installing and enabling the boot service. Stop any foreground monitor first; sudo may request your Pi password.'
    & ssh -t -p $SshPort $Target $serviceCommand
    if ($LASTEXITCODE -ne 0) { throw 'Service installation failed. Review the Pi output above.' }
}
elseif ($Start) {
    $startCommand = 'cd "$HOME/__DIRECTORY__" && exec .venv/bin/python tools/bus_debugger.py --port __SERIAL__ --host 0.0.0.0 --http-port __HTTP__'
    $startCommand = $startCommand.Replace('__DIRECTORY__', $Destination).Replace('__SERIAL__', $SerialPort).Replace('__HTTP__', [string]$HttpPort)
    Write-Host 'Starting passive monitor in this SSH session. Ctrl+C stops it.'
    & ssh -t -p $SshPort $Target $startCommand
    if ($LASTEXITCODE -ne 0) { throw 'The monitor SSH session ended with an error.' }
}
