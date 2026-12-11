param(
    [ValidateRange(2, 10)]
    [int]$Repetitions = 3
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot

$BaselineEngine = Join-Path $Root `
    "engine\build\baseline-step69\large_scale_engine.exe"

$OptimizedEngine = Join-Path $Root `
    "engine\build\large-scale\Release\large_scale_engine.exe"

$InputPath = Join-Path $Root `
    "data\processed\spacetrack\objects_all.csv"

$ManifestPath = Join-Path $Root `
    "docs\datasets\spacetrack-manifest.json"

$ReportPath = Join-Path $Root `
    "docs\validation\large-scale-step70.json"

$RunId = Get-Date -Format "yyyyMMdd-HHmmss"

$RunDirectory = Join-Path $Root `
    "data\processed\spacetrack\runs\step70-$RunId"

$Culture = [System.Globalization.CultureInfo]::InvariantCulture

$WorkerCounts = @(
    1, 2, 4, 6, 8, 12 |
        Where-Object {
            $_ -le [Environment]::ProcessorCount
        }
)

$MaxWorkers = $WorkerCounts[-1]

function Assert-Condition {
    param(
        [bool]$Condition,
        [string]$Message
    )

    if (-not $Condition) {
        throw $Message
    }
}

function Get-Sha256 {
    param([string]$Path)

    return (Get-FileHash `
        -Path $Path `
        -Algorithm SHA256).Hash
}

function Get-Percentile {
    param(
        [double[]]$Values,
        [double]$Probability
    )

    $sorted = @($Values | Sort-Object)

    if ($sorted.Count -eq 0) {
        throw "Empty measurement series."
    }

    $index = $Probability * ($sorted.Count - 1)

    $lower = [int][Math]::Floor($index)
    $upper = [int][Math]::Ceiling($index)

    return (
        $sorted[$lower] +
        ($index - $lower) *
        ($sorted[$upper] - $sorted[$lower])
    )
}

function Invoke-Experiment {
    param(
        [string]$Variant,
        [string]$Executable,
        [int]$Workers,
        [int]$Duration,
        [string]$Mode,
        [string]$Name
    )

    $directory = Join-Path $RunDirectory $Name

    Write-Host ""
    Write-Host "[RUN] $Name" -ForegroundColor Cyan

    & $Executable `
        $InputPath `
        $StartUtc `
        $directory `
        $Duration `
        60 `
        $Workers `
        $Mode | Out-Host

    $exitCode = $LASTEXITCODE

    Assert-Condition `
        ($exitCode -eq 0 -or $exitCode -eq 2) `
        "Engine execution failed: $exitCode"

    $summary = Get-Content `
        (Join-Path $directory "summary.json") `
        -Raw | ConvertFrom-Json

    $expectedFrames = [long](
        [Math]::Ceiling($Duration / 60.0) + 1
    )

    Assert-Condition `
        ($summary.totalObjects -eq $ExpectedObjects) `
        "Object count mismatch."

    Assert-Condition `
        ($summary.frameCount -eq $expectedFrames) `
        "Frame count mismatch."

    Assert-Condition `
        ($summary.initializedObjects +
         $summary.initializationFailures -eq
         $summary.totalObjects) `
        "Initialization count mismatch."

    Assert-Condition `
        ($summary.propagationAttempts -eq
         $summary.initializedObjects * $expectedFrames) `
        "Propagation attempt count mismatch."

    Assert-Condition `
        ($summary.successfulPropagations +
         $summary.failedPropagations -eq
         $summary.propagationAttempts) `
        "Propagation count mismatch."

    $complete = (
        $summary.initializationFailures -eq 0 -and
        $summary.failedPropagations -eq 0
    )

    Assert-Condition `
        ($summary.completeCoverage -eq $complete) `
        "Coverage flag mismatch."

    Assert-Condition `
        (($exitCode -eq 0 -and $complete) -or
         ($exitCode -eq 2 -and -not $complete)) `
        "Engine exit code mismatch."

    $frames = @(Import-Csv (
        Join-Path $directory "frames.csv"
    ))

    Assert-Condition `
        ($frames.Count -eq $expectedFrames) `
        "Frame report count mismatch."

    $frameTimes = @(
        $frames | ForEach-Object {
            [double]::Parse(
                $_.propagation_ms,
                $Culture
            )
        }
    )

    $positionHash = $null

    if ($Mode -eq "positions") {
        $positionPath = Join-Path `
            $directory "positions.bin"

        $expectedBytes =
            [long]$ExpectedObjects *
            $expectedFrames * 24

        Assert-Condition `
            ((Get-Item $positionPath).Length -eq $expectedBytes) `
            "Position binary size mismatch."

        $positionHash = Get-Sha256 $positionPath
    }

    $peakMemoryMiB = $null

    if ($null -ne $summary.peakWorkingSetBytes) {
        $peakMemoryMiB =
            $summary.peakWorkingSetBytes / 1MB
    }

    return [PSCustomObject][ordered]@{
        variant = $Variant
        name = $Name
        workers = $Workers
        durationSeconds = $Duration
        mode = $Mode

        totalObjects = $summary.totalObjects
        initializedObjects = $summary.initializedObjects
        initializationFailures = $summary.initializationFailures

        frames = $summary.frameCount
        attempts = $summary.propagationAttempts
        successful = $summary.successfulPropagations
        failed = $summary.failedPropagations

        affectedObjects = $summary.affectedObjects

        completeCoverage = $summary.completeCoverage

        initializationMs = $summary.initializationMs
        propagationMs = $summary.propagationMs
        totalElapsedMs = $summary.totalElapsedMs

        meanFrameMs = $summary.meanFrameMs
        p50FrameMs = Get-Percentile $frameTimes 0.50
        p95FrameMs = Get-Percentile $frameTimes 0.95
        p99FrameMs = Get-Percentile $frameTimes 0.99
        maxFrameMs = $summary.maxFrameMs

        statesPerSecond = $summary.statesPerSecond
        simulationSpeedRatio = $summary.simulationSpeedRatio

        workingPayloadMiB =
            $summary.workingPayloadBytes / 1MB

        peakWorkingSetMiB = $peakMemoryMiB

        positionSha256 = $positionHash

        objectReportSha256 = Get-Sha256 (
            Join-Path $directory "objects.csv"
        )
    }
}

function Compare-Results {
    param($Reference, $Candidate)

    foreach ($field in @(
        "totalObjects",
        "initializedObjects",
        "initializationFailures",
        "frames",
        "attempts",
        "successful",
        "failed",
        "objectReportSha256"
    )) {
        Assert-Condition `
            ($Reference.$field -eq $Candidate.$field) `
            "Result mismatch: $field"
    }
}

function Summarize-Group {
    param(
        [object[]]$Runs,
        [string]$Variant,
        [int]$Workers
    )

    $group = @(
        $Runs | Where-Object {
            $_.variant -eq $Variant -and
            $_.workers -eq $Workers
        }
    )

    Assert-Condition `
        ($group.Count -eq $Repetitions) `
        "Missing benchmark repetitions."

    $peakValues = @(
        $group |
            ForEach-Object { $_.peakWorkingSetMiB } |
            Where-Object { $null -ne $_ }
    )

    $peak = $null

    if ($peakValues.Count -eq $group.Count) {
        $peak = ($peakValues | Measure-Object -Maximum).Maximum
    }

    return [PSCustomObject][ordered]@{
        variant = $Variant
        workers = $Workers
        repetitions = $group.Count

        medianPropagationMs =
            Get-Percentile @($group.propagationMs) 0.5

        medianTotalElapsedMs =
            Get-Percentile @($group.totalElapsedMs) 0.5

        medianMeanFrameMs =
            Get-Percentile @($group.meanFrameMs) 0.5

        medianP95FrameMs =
            Get-Percentile @($group.p95FrameMs) 0.5

        medianP99FrameMs =
            Get-Percentile @($group.p99FrameMs) 0.5

        medianStatesPerSecond =
            Get-Percentile @($group.statesPerSecond) 0.5

        peakWorkingSetMiB = $peak

        successful = $group[0].successful
        failed = $group[0].failed

        speedupVsOneWorker = $null
        parallelEfficiencyPercent = $null
    }
}

try {
    Write-Host "========================================"
    Write-Host " ORBIT-Lab Step 70 Benchmark"
    Write-Host "========================================"

    foreach ($path in @(
        $BaselineEngine,
        $OptimizedEngine,
        $InputPath,
        $ManifestPath
    )) {
        Assert-Condition `
            (Test-Path $path -PathType Leaf) `
            "Required file missing: $path"
    }

    $Manifest = Get-Content `
        $ManifestPath -Raw | ConvertFrom-Json

    $StartUtc = [string]$Manifest.analysisStartUtc

    $ExpectedObjects =
        [long]$Manifest.validUniqueObjects

    $Dataset = $Manifest.datasets |
        Where-Object {
            $_.file -eq
            "data/processed/spacetrack/objects_all.csv"
        } |
        Select-Object -First 1

    Assert-Condition `
        ($null -ne $Dataset) `
        "Dataset manifest entry not found."

    $InputHash = Get-Sha256 $InputPath

    Assert-Condition `
        ($InputHash -eq $Dataset.sha256) `
        "Dataset checksum mismatch."

    New-Item `
        -Path $RunDirectory `
        -ItemType Directory | Out-Null

    # 1. Verify identical orbital positions over one hour

    $baselineCheck = Invoke-Experiment `
        baseline $BaselineEngine $MaxWorkers `
        3600 positions "verify-baseline"

    $serialCheck = Invoke-Experiment `
        optimized $OptimizedEngine 1 `
        3600 positions "verify-serial"

    $parallelCheck = Invoke-Experiment `
        optimized $OptimizedEngine $MaxWorkers `
        3600 positions "verify-parallel"

    Compare-Results $baselineCheck $serialCheck
    Compare-Results $baselineCheck $parallelCheck

    Assert-Condition `
        ($baselineCheck.positionSha256 -eq
         $serialCheck.positionSha256 -and
         $baselineCheck.positionSha256 -eq
         $parallelCheck.positionSha256) `
        "Position binary checksum mismatch."

    Write-Host `
        "[PASS] All position binaries are identical." `
        -ForegroundColor Green

    # 2. Configure 24-hour benchmark cases

    $Cases = @(
        [PSCustomObject]@{
            variant = "baseline"
            executable = $BaselineEngine
            workers = $MaxWorkers
        }
    )

    foreach ($workers in $WorkerCounts) {
        $Cases += [PSCustomObject]@{
            variant = "optimized"
            executable = $OptimizedEngine
            workers = $workers
        }
    }

    $Runs = @()
    $Reference = $null

    # 3. Repeated measurements

    for ($r = 1; $r -le $Repetitions; $r++) {

        $order = @($Cases)

        if ($r % 2 -eq 0) {
            [array]::Reverse($order)
        }

        foreach ($case in $order) {

            $name = "{0}-w{1:D2}-r{2:D2}" -f `
                $case.variant, $case.workers, $r

            $run = Invoke-Experiment `
                $case.variant `
                $case.executable `
                $case.workers `
                86400 `
                metrics `
                $name

            if ($null -eq $Reference) {
                $Reference = $run
            }
            else {
                Compare-Results $Reference $run
            }

            $Runs += $run
        }
    }

    # 4. Summarize repeated measurements

    $Baseline = Summarize-Group `
        $Runs "baseline" $MaxWorkers

    $Statistics = @()

    foreach ($workers in $WorkerCounts) {
        $Statistics += Summarize-Group `
            $Runs "optimized" $workers
    }

    $Serial = $Statistics |
        Where-Object { $_.workers -eq 1 } |
        Select-Object -First 1

    foreach ($item in $Statistics) {
        $item.speedupVsOneWorker =
            $Serial.medianPropagationMs /
            $item.medianPropagationMs

        $item.parallelEfficiencyPercent =
            100.0 * $item.speedupVsOneWorker /
            $item.workers
    }

    $Parallel = $Statistics |
        Where-Object {
            $_.workers -eq $MaxWorkers
        } |
        Select-Object -First 1

    $OptimizationSpeedup =
        $Baseline.medianPropagationMs /
        $Parallel.medianPropagationMs

    $TimeReductionPercent =
        100.0 * (
            1.0 -
            $Parallel.medianPropagationMs /
            $Baseline.medianPropagationMs
        )

    # 5. Save research report

    $cpu = Get-CimInstance Win32_Processor

    $report = [ordered]@{
        project = "ORBIT-Lab"
        step = 70

        runId = $RunId
        completedAtUtc =
            [DateTime]::UtcNow.ToString("o")

        datasetSha256 = $InputHash

        baselineExecutableSha256 =
            Get-Sha256 $BaselineEngine

        optimizedExecutableSha256 =
            Get-Sha256 $OptimizedEngine

        cpu = @(
            $cpu | Select-Object `
                Name,
                NumberOfCores,
                NumberOfLogicalProcessors
        )

        objects = $ExpectedObjects
        startUtc = $StartUtc

        durationSeconds = 86400
        stepSeconds = 60

        repetitionsPerCase = $Repetitions

        positionVerification = [ordered]@{
            durationSeconds = 3600
            identical = $true
            sha256 = $baselineCheck.positionSha256
            baseline = $baselineCheck
            serial = $serialCheck
            parallel = $parallelCheck
        }

        baseline = $Baseline
        optimized = $Statistics

        optimizationSpeedup = $OptimizationSpeedup
        timeReductionPercent = $TimeReductionPercent

        allResultsConsistent = $true

        runs = $Runs
    }

    New-Item `
        -Path (Split-Path -Parent $ReportPath) `
        -ItemType Directory `
        -Force | Out-Null

    $report |
        ConvertTo-Json -Depth 20 |
        Set-Content $ReportPath -Encoding UTF8

    # 6. Print benchmark table

    Write-Host ""
    Write-Host "========================================"
    Write-Host " FINAL PERFORMANCE COMPARISON"
    Write-Host "========================================"

    @($Baseline) + $Statistics |
        Select-Object `
            variant,
            workers,
            @{
                Name = "PropagationMs"
                Expression = {
                    [Math]::Round(
                        $_.medianPropagationMs, 3
                    )
                }
            },
            @{
                Name = "P99Ms"
                Expression = {
                    [Math]::Round(
                        $_.medianP99FrameMs, 3
                    )
                }
            },
            @{
                Name = "PeakMiB"
                Expression = {
                    if ($null -ne $_.peakWorkingSetMiB) {
                        [Math]::Round(
                            $_.peakWorkingSetMiB, 3
                        )
                    }
                }
            },
            @{
                Name = "Speedup"
                Expression = {
                    if ($null -ne $_.speedupVsOneWorker) {
                        [Math]::Round(
                            $_.speedupVsOneWorker, 3
                        )
                    }
                }
            } |
        Format-Table -AutoSize

    Write-Host (
        "Optimization speedup: {0:F4} x" -f
        $OptimizationSpeedup
    )

    Write-Host (
        "Time reduction: {0:F4} %" -f
        $TimeReductionPercent
    )

    Write-Host "Report: $ReportPath"

    Write-Host `
        "RESULT: CONSISTENCY PASSED" `
        -ForegroundColor Green

    exit 0
}
catch {
    Write-Host `
        "[FAIL] $($_.Exception.Message)" `
        -ForegroundColor Red

    exit 1
}