param([Parameter(Mandatory=$true)][string]$OutputRoot)
$ErrorActionPreference = 'Stop'
$supervisor = Join-Path (Split-Path -Parent $PSScriptRoot) 'Invoke-OwnedWindowsProcess.ps1'
if (-not (Test-Path $supervisor)) { throw 'Missing owned Windows process supervisor' }
New-Item $OutputRoot -ItemType Directory -ErrorAction Stop | Out-Null
$normal = Join-Path $OutputRoot 'normal.cmd'
Set-Content $normal "@echo off`r`necho owned-probe`r`nexit /b 7`r`n" -Encoding ASCII
$normalDir = Join-Path $OutputRoot 'normal'
& "$PSHOME\powershell.exe" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $supervisor -CommandLine "`"$env:ComSpec`" /d /c $normal" -WorkingDirectory $OutputRoot -OutputDirectory $normalDir -TimeoutSeconds 10
if ($LASTEXITCODE -ne 7) { throw 'Lost child exit status' }
$r = Get-Content (Join-Path $normalDir 'result.json') -Raw | ConvertFrom-Json
if (-not $r.JobAssigned -or $r.TimedOut -or $r.ActiveAfterCleanup -ne 0 -or $r.ExitCode -ne 7) { throw 'Normal ownership/exit contract failed' }
if (-not (Get-Content (Join-Path $normalDir 'stdout.log') -Raw).Contains('owned-probe')) { throw 'Output was not retained' }
$parent = Join-Path $OutputRoot 'parent.ps1'
$child = Join-Path $OutputRoot 'child.ps1'
$pidFile = Join-Path $OutputRoot 'grandchild.pid'
Set-Content $child 'Start-Sleep -Seconds 60' -Encoding ASCII
$parentText = @'
param([string]$Child,[string]$PidFile)
$p = Start-Process "$PSHOME\powershell.exe" -ArgumentList @('-NoProfile','-NonInteractive','-File',$Child) -PassThru -WindowStyle Hidden
Set-Content $PidFile $p.Id
Start-Sleep -Seconds 60
'@
Set-Content $parent $parentText -Encoding ASCII
$timeoutDir = Join-Path $OutputRoot 'timeout'
$line = "`"$PSHOME\powershell.exe`" -NoProfile -NonInteractive -File $parent -Child $child -PidFile $pidFile"
& "$PSHOME\powershell.exe" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $supervisor -CommandLine $line -WorkingDirectory $OutputRoot -OutputDirectory $timeoutDir -TimeoutSeconds 5
if ($LASTEXITCODE -ne 124) { throw 'Timeout was not reported distinctly' }
$r = Get-Content (Join-Path $timeoutDir 'result.json') -Raw | ConvertFrom-Json
if (-not $r.JobAssigned -or -not $r.TimedOut -or $r.ActiveAfterCleanup -ne 0) { throw 'Timed-out job was not drained' }
if (-not (Test-Path $pidFile)) { throw 'Probe never produced a grandchild; containment not demonstrated' }
$childId = [int](Get-Content $pidFile -Raw)
if (Get-Process -Id $childId -ErrorAction SilentlyContinue) { throw 'Owned grandchild survived timeout' }
'Windows Job Object ownership PASS: suspended admission, exit status/output, timeout and grandchild drain'
