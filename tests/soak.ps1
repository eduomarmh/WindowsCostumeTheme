# Runs the program for a while and fails when memory or handles keep growing.
param(
    [Parameter(Mandatory)] [string] $Executable,
    [int] $Minutes = 2,
    [string[]] $Arguments = @('--preview')
)

$ErrorActionPreference = 'Stop'
$process = Start-Process -FilePath $Executable -ArgumentList $Arguments -PassThru

function Measure-Process {
    $process.Refresh()
    if ($process.HasExited) { throw "The program exited with code $($process.ExitCode)" }
    [pscustomobject]@{
        PrivateMB    = [math]::Round($process.PrivateMemorySize64 / 1MB, 1)
        WorkingSetMB = [math]::Round($process.WorkingSet64 / 1MB, 1)
        Handles      = $process.HandleCount
        CpuSeconds   = [math]::Round($process.TotalProcessorTime.TotalSeconds, 1)
    }
}

try {
    # Caches of the driver and of DirectWrite are filled during the first seconds.
    Start-Sleep -Seconds 25
    $first = Measure-Process
    Start-Sleep -Seconds ($Minutes * 60)
    $last = Measure-Process
    $first, $last | Format-Table | Out-String | Write-Host

    if ($last.PrivateMB - $first.PrivateMB -gt 6) { throw 'Private memory is growing' }
    if ($last.Handles - $first.Handles -gt 20) { throw 'Handles are leaking' }
}
finally {
    & $Executable --quit
    if (-not $process.WaitForExit(5000)) { $process.Kill(); throw 'The program did not close on request' }
}
