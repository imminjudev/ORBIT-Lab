param(
    [string]$BaseUrl = "http://127.0.0.1:8080",
    [string]$JobId = "a7d0f040-25f4-413c-8da0-49d8875709ea"
)

$ErrorActionPreference = "Stop"
$BaseUrl = $BaseUrl.TrimEnd("/")

$script:Passed = 0
$script:Failed = 0

$StartedAt = Get-Date

function Assert-Condition {
    param(
        [bool]$Condition,
        [string]$Message
    )

    if (-not $Condition) {
        throw $Message
    }
}

function Invoke-Test {
    param(
        [string]$Name,
        [scriptblock]$Action
    )

    try {
        & $Action | Out-Null
        $script:Passed++

        Write-Host "[PASS] $Name" -ForegroundColor Green
    }
    catch {
        $script:Failed++

        Write-Host "[FAIL] $Name" -ForegroundColor Red
        Write-Host "       $($_.Exception.Message)"
    }
}

function Get-Api {
    param([string]$Path)

    return Invoke-RestMethod `
        -Uri "$BaseUrl/api/v1$Path" `
        -Method Get `
        -TimeoutSec 30
}

function Test-Page {
    param([string]$Path)

    $response = Invoke-WebRequest `
        -Uri "$BaseUrl$Path" `
        -UseBasicParsing `
        -TimeoutSec 30

    Assert-Condition `
        ($response.StatusCode -eq 200) `
        "Unexpected HTTP status."

    Assert-Condition `
        ($response.Content -match "<html") `
        "Invalid HTML document."

    Assert-Condition `
        ($response.Content -match "ORBIT-Lab") `
        "Application title not found."

    Assert-Condition `
        ($response.Content -match "app-sidebar") `
        "Common layout not found."

    Assert-Condition `
        ($response.Content -match "/js/main.js") `
        "Application entry point not found."
}

function Test-StaticResource {
    param([string]$Path)

    $response = Invoke-WebRequest `
        -Uri "$BaseUrl$Path" `
        -UseBasicParsing `
        -TimeoutSec 30

    Assert-Condition `
        ($response.StatusCode -eq 200) `
        "Static resource unavailable."

    Assert-Condition `
        ($response.RawContentLength -gt 0) `
        "Static resource is empty."

    Assert-Condition `
        ($response.Content -notmatch "(?i)^\s*<!DOCTYPE html") `
        "Unexpected HTML response."
}

function Test-ListApi {
    param([string]$Path)

    $data = Get-Api "${Path}?page=0&size=1"

    $requiredFields = @(
        "content",
        "page",
        "size",
        "totalElements",
        "totalPages",
        "first",
        "last",
        "empty"
    )

    foreach ($field in $requiredFields) {
        Assert-Condition `
            ($data.PSObject.Properties.Name -contains $field) `
            "Missing response field: $field"
    }

    Assert-Condition `
        ($data.page -eq 0) `
        "Invalid page number."

    Assert-Condition `
        ($data.size -eq 1) `
        "Invalid page size."

    Assert-Condition `
        ($data.totalElements -ge 0) `
        "Invalid total element count."

    Assert-Condition `
        (@($data.content).Count -le 1) `
        "Page size exceeded."
}

Write-Host ""
Write-Host "========================================"
Write-Host " ORBIT-Lab Frontend Integration Test"
Write-Host "========================================"
Write-Host "Server: $BaseUrl"
Write-Host ""

Write-Host "[1] HTML Pages" -ForegroundColor Cyan

$pages = @(
    "/",
    "/pages/satellites.html",
    "/pages/orbital-elements.html",
    "/pages/astronomical-targets.html",
    "/pages/observation-stations.html",
    "/pages/orbit-visualization.html",
    "/pages/analysis.html",
    "/pages/jobs.html",
    "/pages/results.html"
)

foreach ($path in $pages) {
    Invoke-Test "Page: $path" {
        Test-Page $path
    }
}

Write-Host ""
Write-Host "[2] Static Resources" -ForegroundColor Cyan

$resources = @(
    "/css/common.css",
    "/css/layout.css",
    "/css/dashboard.css",
    "/css/management.css",
    "/css/visualization.css",
    "/css/analysis.css",
    "/css/jobs.css",
    "/css/results.css",
    "/css/charts.css",
    "/css/schedule.css",
    "/js/config.js",
    "/js/main.js",
    "/js/api/apiClient.js",
    "/js/api/ApiError.js",
    "/js/api/orbitApi.js",
    "/js/models/jobModel.js",
    "/js/models/resultModel.js",
    "/js/models/resultChartModel.js",
    "/js/models/scheduleModel.js",
    "/js/views/layoutView.js",
    "/js/views/responsiveView.js",
    "/js/views/jobView.js",
    "/js/views/resultView.js",
    "/js/views/scheduleView.js",
    "/js/controllers/dashboardController.js",
    "/js/controllers/analysisController.js",
    "/js/controllers/jobController.js",
    "/js/controllers/resultController.js",
    "/js/visualization/globeViewer.js",
    "/js/visualization/resultCharts.js"
)

foreach ($path in $resources) {
    Invoke-Test "Resource: $path" {
        Test-StaticResource $path
    }
}

Write-Host ""
Write-Host "[3] System API" -ForegroundColor Cyan

Invoke-Test "System information" {
    $data = Get-Api "/system/info"

    Assert-Condition `
        ($data.applicationName -eq "ORBIT-Lab") `
        "Invalid application name."

    Assert-Condition `
        (-not [string]::IsNullOrWhiteSpace($data.backendVersion)) `
        "Backend version unavailable."
}

Invoke-Test "Actuator health" {
    $data = Invoke-RestMethod `
        -Uri "$BaseUrl/actuator/health" `
        -TimeoutSec 30

    Assert-Condition `
        ($data.status -eq "UP") `
        "Application health is not UP."
}

Write-Host ""
Write-Host "[4] Management and Analysis APIs" -ForegroundColor Cyan

$apiPaths = @(
    "/satellites",
    "/orbital-elements",
    "/astronomical-targets",
    "/observation-stations",
    "/analysis/jobs",
    "/analysis/results"
)

foreach ($path in $apiPaths) {
    Invoke-Test "API: $path" {
        Test-ListApi $path
    }
}

Write-Host ""
Write-Host "[5] Analysis Job Status Filters" -ForegroundColor Cyan

$statuses = @(
    "PENDING",
    "RUNNING",
    "COMPLETED",
    "FAILED",
    "CANCELLED"
)

foreach ($status in $statuses) {
    Invoke-Test "Job status: $status" {
        $data = Get-Api "/analysis/jobs?status=$status&page=0&size=20"

        foreach ($job in $data.content) {
            Assert-Condition `
                ($job.status -eq $status) `
                "Job status filter mismatch."
        }
    }
}

Write-Host ""
Write-Host "[6] Saved Analysis Result" -ForegroundColor Cyan

$EncodedJobId = [Uri]::EscapeDataString($JobId)

Invoke-Test "Job detail" {
    $job = Get-Api "/analysis/jobs/$EncodedJobId"

    Assert-Condition `
        ($job.id -eq $JobId) `
        "Job ID mismatch."

    Assert-Condition `
        ($job.status -eq "COMPLETED") `
        "Expected a completed job."

    Assert-Condition `
        ($job.analysisType -eq "ASTRONOMY_INTERFERENCE") `
        "Unexpected analysis type."
}

Invoke-Test "Analysis result detail" {
    $response = Get-Api "/analysis/jobs/$EncodedJobId/result"

    Assert-Condition `
        ($response.jobId -eq $JobId) `
        "Result job ID mismatch."

    Assert-Condition `
        ($null -ne $response.result) `
        "Analysis report unavailable."

    Assert-Condition `
        (-not [string]::IsNullOrWhiteSpace($response.schemaVersion)) `
        "Schema version unavailable."
}

Invoke-Test "Astronomy report structure" {
    $response = Get-Api "/analysis/jobs/$EncodedJobId/result"
    $report = $response.result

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
        ($null -ne $report.baseline) `
        "Baseline schedule unavailable."

    if ($report.optimization.solutionFound -eq $true) {
        Assert-Condition `
            ($null -ne $report.recommended) `
            "Recommended schedule unavailable."

        Assert-Condition `
            (@($report.recommendedSchedule).Count -gt 0) `
            "Recommended exposure data unavailable."
    }
}

Invoke-Test "Job detail page" {
    Test-Page "/pages/jobs.html?jobId=$EncodedJobId"
}

Invoke-Test "Result detail page" {
    Test-Page "/pages/results.html?jobId=$EncodedJobId"
}

$Elapsed = ((Get-Date) - $StartedAt).TotalSeconds
$Total = $script:Passed + $script:Failed

Write-Host ""
Write-Host "========================================"
Write-Host " Integration Test Summary"
Write-Host "========================================"
Write-Host "Total  : $Total"
Write-Host "Passed : $script:Passed" -ForegroundColor Green
Write-Host "Failed : $script:Failed" -ForegroundColor Red
Write-Host ("Time   : {0:F2} seconds" -f $Elapsed)
Write-Host "========================================"

if ($script:Failed -gt 0) {
    Write-Host "RESULT: FAILED" -ForegroundColor Red
    exit 1
}

Write-Host "RESULT: PASSED" -ForegroundColor Green
exit 0