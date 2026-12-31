<#
.SYNOPSIS
    Measures idle resource usage of the running NordicWidgets.exe (Release build).

.DESCRIPTION
    Samples the process for a period and reports:
      * CPU time consumed during the window and the resulting average CPU load
        (as a percentage of ONE logical core AND of all cores),
      * working set (current / peak / average),
      * private bytes (commit),
      * handle count, GDI objects, USER objects, thread count.

    Run it on Windows 10/11 x64:

        powershell -ExecutionPolicy Bypass -File scripts\measure-perf.ps1 -DurationSeconds 300

    Leave the desktop idle (no dragging, no clock interaction) for the whole window.
    With the default clock (HH:MM) the process should wake about once per minute.

.NOTES
    This script only reads performance counters; it does not modify anything.
#>
param(
    [string]$ProcessName = "NordicWidgets",
    [int]$DurationSeconds = 120,
    [int]$SampleIntervalMs = 5000
)

$ErrorActionPreference = "Stop"

Add-Type -Namespace NativeMethods -Name ProcessInfo -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern uint GetGuiResources(System.IntPtr hProcess, uint uiFlags);
"@

$proc = Get-Process -Name $ProcessName -ErrorAction SilentlyContinue | Select-Object -First 1
if ($null -eq $proc) {
    Write-Host "Process '$ProcessName' is not running. Start NordicWidgets.exe first."
    exit 1
}

$coreCount = [Environment]::ProcessorCount
$handle = $proc.Handle  # keep the handle alive so GDI/USER counts stay valid

function Get-GdiObjects($h) { [NativeMethods.ProcessInfo]::GetGuiResources($h, 0) }
function Get-UserObjects($h) { [NativeMethods.ProcessInfo]::GetGuiResources($h, 1) }

$startCpu = $proc.TotalProcessorTime.TotalSeconds
$startWall = Get-Date

$wsSamples = @()
$privSamples = @()
$maxWs = 0
$maxPriv = 0

Write-Host ("Sampling '{0}' (PID {1}, {2} logical cores) for {3} s, every {4} ms ..." -f `
    $proc.ProcessName, $proc.Id, $coreCount, $DurationSeconds, $SampleIntervalMs)

while (((Get-Date) - $startWall).TotalSeconds -lt $DurationSeconds) {
    Start-Sleep -Milliseconds $SampleIntervalMs
    try {
        $proc.Refresh()
        $ws = $proc.WorkingSet64
        $priv = $proc.PrivateMemorySize64
        $wsSamples += $ws
        $privSamples += $priv
        if ($ws -gt $maxWs) { $maxWs = $ws }
        if ($priv -gt $maxPriv) { $maxPriv = $priv }
    } catch {
        Write-Host "Process exited during measurement."
        exit 1
    }
}

$endCpu = $proc.TotalProcessorTime.TotalSeconds
$elapsed = ((Get-Date) - $startWall).TotalSeconds

$cpuSeconds = $endCpu - $startCpu
$cpuPctOfOneCore = if ($elapsed -gt 0) { 100.0 * $cpuSeconds / $elapsed } else { 0 }
$cpuPctOfAllCores = $cpuPctOfOneCore / $coreCount

$avg = { param($a) if ($a.Count -eq 0) { 0 } else { ($a | Measure-Object -Average).Average } }

$gdi = Get-GdiObjects $handle
$user = Get-UserObjects $handle

Write-Host ""
Write-Host "==================== NordicWidgets idle measurement ===================="
Write-Host ("Elapsed wall time          : {0:N1} s" -f $elapsed)
Write-Host ("CPU time consumed          : {0:N3} s" -f $cpuSeconds)
Write-Host ("CPU load (1 core = 100%)   : {0:N3} %" -f $cpuPctOfOneCore)
Write-Host ("CPU load (all {0} cores)     : {1:N4} %" -f $coreCount, $cpuPctOfAllCores)
Write-Host ("Working set  avg / max     : {0:N1} MB / {1:N1} MB" -f ((& $avg $wsSamples) / 1MB), ($maxWs / 1MB))
Write-Host ("Private bytes avg / max    : {0:N1} MB / {1:N1} MB" -f ((& $avg $privSamples) / 1MB), ($maxPriv / 1MB))
Write-Host ("Handles                    : {0}" -f $proc.HandleCount)
Write-Host ("GDI objects                : {0}" -f $gdi)
Write-Host ("USER objects               : {0}" -f $user)
Write-Host ("Threads                    : {0}" -f $proc.Threads.Count)
Write-Host "======================================================================="
Write-Host "Paste this block into the test record (docs/TESTING.md)."
