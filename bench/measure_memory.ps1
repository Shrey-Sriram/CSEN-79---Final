param(
    [string]$BuildDirectory = "build-gcc",
    [string]$OutputCsv = "results/memory.csv"
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path ".").Path
$benchPath = (Resolve-Path (Join-Path $BuildDirectory "bench.exe")).Path
$captureCsv = Join-Path $BuildDirectory "m5_bench_capture.csv"
# The GCC-built executable depends on the MSYS2 UCRT64 runtime DLLs.
$ucrtBin = "C:\msys64\ucrt64\bin"
if (Test-Path -LiteralPath $ucrtBin) {
    $env:PATH = "$ucrtBin;$env:PATH"
}

$cases = @(
    [pscustomobject]@{ Workload = "M4_LIST"; Input = "m4_list.txt"; Impl = "main";      N = 100000; Events = 10 },
    [pscustomobject]@{ Workload = "M4_LIST"; Input = "m4_list.txt"; Impl = "stl_list";  N = 100000; Events = 10 },
    [pscustomobject]@{ Workload = "M4_TOPIC"; Input = "m4_topic.txt"; Impl = "main";     N = 10000; Events = 1000 },
    [pscustomobject]@{ Workload = "M4_TOPIC"; Input = "m4_topic.txt"; Impl = "stl_topics"; N = 10000; Events = 1000 },
    [pscustomobject]@{ Workload = "M4_PRICE"; Input = "m4_price.txt"; Impl = "main";     N = 100000; Events = 2 },
    [pscustomobject]@{ Workload = "M4_PRICE"; Input = "m4_price.txt"; Impl = "stl_price"; N = 100000; Events = 2 }
)

$measurements = foreach ($case in $cases) {
    $inputPath = Join-Path $BuildDirectory $case.Input
    if (-not (Test-Path -LiteralPath $inputPath)) {
        throw "Missing workload file: $inputPath. Generate M4 workloads first."
    }

    $stdoutPath = Join-Path $BuildDirectory "m5_stdout.txt"
    $stderrPath = Join-Path $BuildDirectory "m5_stderr.txt"
    $arguments = "$inputPath --workload $($case.Workload) --impl $($case.Impl) --runs 1 --output $captureCsv"
    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = $benchPath
    $startInfo.Arguments = $arguments
    $startInfo.WorkingDirectory = $root
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $startInfo
    [void]$process.Start()
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    [uint64]$peakBytes = 0
    while (-not $process.HasExited) {
        $process.Refresh()
        if ($process.WorkingSet64 -gt $peakBytes) {
            $peakBytes = [uint64]$process.WorkingSet64
        }
        if ($process.PeakWorkingSet64 -gt $peakBytes) {
            $peakBytes = [uint64]$process.PeakWorkingSet64
        }
        Start-Sleep -Milliseconds 5
    }
    $process.WaitForExit()
    $process.Refresh()
    [IO.File]::WriteAllText($stdoutPath, $stdoutTask.Result)
    [IO.File]::WriteAllText($stderrPath, $stderrTask.Result)
    if ($process.ExitCode -ne 0) {
        $errorText = $stderrTask.Result
        throw "Memory run failed for $($case.Workload)/$($case.Impl): $errorText"
    }

    if ($peakBytes -eq 0) {
        throw "Could not sample working set for $($case.Workload)/$($case.Impl)."
    }
    [pscustomobject]@{
        team = "team6"
        project = "alerts"
        workload = $case.Workload
        impl = $case.Impl
        subscriptions = $case.N
        events = $case.Events
        runs = 1
        peak_working_set_bytes = $peakBytes
        peak_working_set_mib = [math]::Round($peakBytes / 1MB, 2)
        metric = "Sampled Windows peak working set (5 ms interval)"
        build_flags = "Release -O2 sanitize=OFF counters=ON"
    }
}

$measurements | Export-Csv -LiteralPath $OutputCsv -NoTypeInformation -Encoding utf8
$measurements | Format-Table workload, impl, subscriptions, events, peak_working_set_mib, metric -AutoSize
Write-Output "Wrote $OutputCsv"
