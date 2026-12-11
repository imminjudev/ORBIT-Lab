param(
    [string]$BaseUrl = "http://127.0.0.1:8080",
    [string]$ReferenceJobId = "a7d0f040-25f4-413c-8da0-49d8875709ea",
    [int]$TimeoutSeconds = 120
)

$ErrorActionPreference = "Stop"
$BaseUrl = $BaseUrl.TrimEnd("/")

$script:Passed = 0
$script:Failed = 0
$script:JobId = $null

$StartedAt = [DateTime]::UtcNow
$Stopwatch = [System.Diagnostics.Stopwatch]::StartNew()

$Root = Split-Path -Parent $PSScriptRoot
$OutputDirectory = Join-Path $Root "docs\validation"
$OutputPath = Join-Path $OutputDirectory "system-integration.json"

function Assert-Condition {
    param(
        [bool]$Condition,
        [string]$Message
    )

    if (-not $Condition) {
        throw $Message
    }
}

function Pass-Test {
    param([string]$Message)

    $script:Passed++
    Write-Host "[PASS] $Message" -ForegroundColor Green
}

function Get-Api {
    param([string]$Path)

    return Invoke-RestMethod `
        -Uri "$BaseUrl/api/v1$Path" `
        -Method Get `
        -TimeoutSec 30
}

function Test-Percentage {
    param(
        $Value,
        [string]$Name
    )

    Assert-Condition `
        ($null -ne $Value) `
        "$Name is missing."

    $number = [double]$Value

    Assert-Condition `
        (-not [double]::IsNaN($number) -and
         -not [double]::IsInfinity($number) -and
         $number -ge 0 -and $number -le 100) `
        "$Name is outside the valid range."
}

function Get-DurationMs {
    param($Start, $End)

    if ($null -eq $Start -or $null -eq $End) {
        return $null
    }

    $startTime = [DateTimeOffset]::Parse([string]$Start)
    $endTime = [DateTimeOffset]::Parse([string]$End)

    return ($endTime - $startTime).TotalMilliseconds
}

function Wait-AnalysisJob {
    param([string]$JobId)

    $timer = [System.Diagnostics.Stopwatch]::StartNew()
    $previousStatus = ""

    while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
        $job = Get-Api "/analysis/jobs/$JobId"

        if ($job.status -ne $previousStatus) {
            Write-Host "[JOB] $($job.status)" -ForegroundColor Cyan
            $previousStatus = $job.status
        }

        switch ($job.status) {
            "COMPLETED" {
                return $job
            }

            "FAILED" {
                throw "Analysis failed: $($job.errorMessage)"
            }

            "CANCELLED" {
                throw "Analysis job cancelled."
            }

            "PENDING" {}
            "RUNNING" {}

            default {
                throw "Unknown job status: $($job.status)"
            }
        }

        Start-Sleep -Seconds 1
    }

    throw "Analysis polling timeout. Job ID: $JobId"
}

$summary = [ordered]@{
    project = "ORBIT-Lab"
    test = "System Integration Validation"
    startedAtUtc = $StartedAt.ToString("o")
    completedAtUtc = $null
    referenceJobId = $ReferenceJobId
    jobId = $null
    resultId = $null
    schemaVersion = $null
    status = "FAILED"
    backendVersion = $null
    waitingTimeMs = $null
    executionTimeMs = $null
    totalProcessingTimeMs = $null
    engineExecutionTimeMs = $null
    baselineInterferencePercentage = $null
    recommendedInterferencePercentage = $null
    geometricReductionPercentage = $null
    objectiveImprovementPercentage = $null
    recommendedDelaySeconds = $null
    evaluatedCandidates = $null
    eligibleCandidates = $null
    solutionFound = $null
    elapsedSeconds = $null
    passed = 0
    failed = 0
    error = $null
}

try {
    Write-Host ""
    Write-Host "========================================"
    Write-Host " ORBIT-Lab System Integration Test"
    Write-Host "========================================"

    # 1. Server connection

    $system = Get-Api "/system/info"

    Assert-Condition `
        (-not [string]::IsNullOrWhiteSpace($system.backendVersion)) `
        "Backend version unavailable."

    $summary.backendVersion = $system.backendVersion

    Pass-Test "Backend connection"

    # 2. Reference job

    $reference = Get-Api "/analysis/jobs/$ReferenceJobId"

    Assert-Condition `
        ($reference.status -eq "COMPLETED") `
        "Reference job is not completed."

    Assert-Condition `
        ($reference.analysisType -eq "ASTRONOMY_INTERFERENCE") `
        "Invalid reference analysis type."

    Assert-Condition `
        ($null -ne $reference.request) `
        "Reference request unavailable."

    Pass-Test "Reference analysis request"

    # 3. Verify reference data

    $request = $reference.request

    Assert-Condition `
        ($null -ne $request.orbitalElementIds -and
         @($request.orbitalElementIds).Count -gt 0) `
        "Orbital elements unavailable."

    foreach ($id in $request.orbitalElementIds) {
        $element = Get-Api "/orbital-elements/$id"

        Assert-Condition `
            ($element.id -eq $id) `
            "Orbital element ID mismatch."
    }

    Pass-Test "Orbital element references"

    $encodedTarget = [Uri]::EscapeDataString(
        [string]$request.targetId
    )

    $target = Get-Api "/astronomical-targets/$encodedTarget"

    Assert-Condition `
        ($target.targetId -eq $request.targetId) `
        "Astronomical target mismatch."

    Pass-Test "Astronomical target reference"

    $station = Get-Api "/observation-stations/$($request.observationStationId)"

    Assert-Condition `
        ($station.id -eq $request.observationStationId) `
        "Observation station mismatch."

    Pass-Test "Observation station reference"

    # 4. Submit a new analysis job

    $requestJson = $request | ConvertTo-Json -Depth 30

    Write-Host "[INFO] Submitting a new analysis job."

    $accepted = Invoke-RestMethod `
        -Uri "$BaseUrl/api/v1/analysis/jobs/astronomy" `
        -Method Post `
        -ContentType "application/json; charset=utf-8" `
        -Body ([System.Text.Encoding]::UTF8.GetBytes($requestJson)) `
        -TimeoutSec 30

    $script:JobId = $accepted.id
    $summary.jobId = $script:JobId

    Assert-Condition `
        (-not [string]::IsNullOrWhiteSpace($script:JobId)) `
        "New job ID unavailable."

    Assert-Condition `
        ($script:JobId -ne $ReferenceJobId) `
        "New job ID matches reference job."

    Write-Host "[INFO] Job ID: $script:JobId"

    Pass-Test "New analysis job created"

    # 5. Wait for C++ engine execution

    $job = Wait-AnalysisJob $script:JobId

    Assert-Condition `
        ($job.id -eq $script:JobId -and
         $job.status -eq "COMPLETED") `
        "Analysis completion validation failed."

    Pass-Test "Analysis job completed"

    # 6. Job timestamps

    $summary.waitingTimeMs = Get-DurationMs `
        $job.createdAt $job.startedAt

    $summary.executionTimeMs = Get-DurationMs `
        $job.startedAt $job.completedAt

    $summary.totalProcessingTimeMs = Get-DurationMs `
        $job.createdAt $job.completedAt

    foreach ($duration in @(
        $summary.waitingTimeMs,
        $summary.executionTimeMs,
        $summary.totalProcessingTimeMs
    )) {
        Assert-Condition `
            ($null -ne $duration -and $duration -ge 0) `
            "Invalid job duration."
    }

    Pass-Test "Job processing timestamps"

    # 7. Retrieve analysis result

    $response = Get-Api "/analysis/jobs/$script:JobId/result"

    Assert-Condition `
        ($response.jobId -eq $script:JobId) `
        "Result job ID mismatch."

    Assert-Condition `
        ($null -ne $response.id) `
        "Result ID unavailable."

    $summary.resultId = $response.id
    $summary.schemaVersion = $response.schemaVersion
    $summary.engineExecutionTimeMs = $response.executionTimeMs

    Pass-Test "Analysis result retrieval"

    # 8. Validate JSON report structure

    $report = $response.result

    Assert-Condition `
        ($null -ne $report) `
        "JSON report unavailable."

    $requiredFields = @(
        "schemaVersion",
        "baseline",
        "recommended",
        "optimization",
        "comparison",
        "performance",
        "quality",
        "recommendedSchedule"
    )

    foreach ($field in $requiredFields) {
        Assert-Condition `
            ($report.PSObject.Properties.Name -contains $field) `
            "Missing report field: $field"
    }

    Assert-Condition `
        ($null -ne $report.baseline -and
         $null -ne $report.optimization) `
        "Required analysis data unavailable."

    Pass-Test "JSON report structure"

    # 9. Validate baseline metrics

    Test-Percentage `
        $report.baseline.geometricInterferencePercentage `
        "Baseline geometric interference"

    $summary.baselineInterferencePercentage =
        $report.baseline.geometricInterferencePercentage

    Pass-Test "Baseline interference metrics"

    # 10. Validate optimization result

    $summary.solutionFound = $report.optimization.solutionFound
    $summary.evaluatedCandidates = $report.optimization.evaluatedCandidates
    $summary.eligibleCandidates = $report.optimization.eligibleCandidates

    Assert-Condition `
        ($summary.solutionFound -is [bool]) `
        "Invalid optimization solution status."

    Assert-Condition `
        ($null -ne $summary.evaluatedCandidates -and
         $null -ne $summary.eligibleCandidates -and
         $summary.evaluatedCandidates -ge 0 -and
         $summary.eligibleCandidates -ge 0 -and
         $summary.eligibleCandidates -le $summary.evaluatedCandidates) `
        "Invalid optimization candidate counts."

    if ($summary.solutionFound -eq $true) {
        Assert-Condition `
            ($null -ne $report.recommended) `
            "Recommended schedule unavailable."

        Test-Percentage `
            $report.recommended.geometricInterferencePercentage `
            "Recommended geometric interference"

        $summary.recommendedInterferencePercentage =
            $report.recommended.geometricInterferencePercentage

        $summary.geometricReductionPercentage =
            $report.comparison.geometricReductionPercentage

        $summary.objectiveImprovementPercentage =
            $report.comparison.objectiveImprovementPercentage

        $summary.recommendedDelaySeconds =
            $report.comparison.recommendedDelaySeconds

        Assert-Condition `
            ($null -ne $report.recommendedSchedule -and
             @($report.recommendedSchedule).Count -gt 0) `
            "Recommended exposure schedule unavailable."

        foreach ($exposure in $report.recommendedSchedule) {
            $duration = Get-DurationMs `
                $exposure.startUtc $exposure.endUtc

            Assert-Condition `
                ($null -ne $duration -and $duration -gt 0) `
                "Invalid exposure time range."
        }
    }

    Pass-Test "Optimization and schedule validation"

    # 11. Validate engine execution time

    Assert-Condition `
        ($null -ne $response.executionTimeMs -and
         $response.executionTimeMs -ge 0) `
        "Invalid engine execution time."

    Pass-Test "Engine performance metrics"

    # 12. Verify frontend pages

    $jobPage = Invoke-WebRequest `
        -Uri "$BaseUrl/pages/jobs.html?jobId=$script:JobId" `
        -UseBasicParsing `
        -TimeoutSec 30

    Assert-Condition `
        ($jobPage.Content -match "job-table-body") `
        "Job monitoring page unavailable."

    Pass-Test "Job monitoring page"

    $resultPage = Invoke-WebRequest `
        -Uri "$BaseUrl/pages/results.html?jobId=$script:JobId" `
        -UseBasicParsing `
        -TimeoutSec 30

    Assert-Condition `
        ($resultPage.Content -match "result-dashboard" -and
         $resultPage.Content -match "result-charts" -and
         $resultPage.Content -match "observation-schedule") `
        "Result dashboard components unavailable."

    Pass-Test "Result dashboard page"

    $summary.status = "PASSED"
}
catch {
    $script:Failed++
    $summary.error = $_.Exception.Message

    Write-Host "[FAIL] $($summary.error)" -ForegroundColor Red
}
finally {
    $Stopwatch.Stop()

    $summary.completedAtUtc = [DateTime]::UtcNow.ToString("o")
    $summary.elapsedSeconds = [Math]::Round(
        $Stopwatch.Elapsed.TotalSeconds, 3
    )

    $summary.passed = $script:Passed
    $summary.failed = $script:Failed

    New-Item $OutputDirectory `
        -ItemType Directory -Force | Out-Null

    $summary | ConvertTo-Json -Depth 30 |
        Set-Content $OutputPath -Encoding UTF8

    Write-Host ""
    Write-Host "========================================"
    Write-Host " System Integration Summary"
    Write-Host "========================================"
    Write-Host "Passed : $script:Passed"
    Write-Host "Failed : $script:Failed"
    Write-Host "Status : $($summary.status)"
    Write-Host "Job ID : $script:JobId"
    Write-Host "Report : $OutputPath"
    Write-Host "========================================"
}

if ($script:Failed -gt 0) {
    exit 1
}

exit 0