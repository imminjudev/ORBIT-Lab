param(
    [ValidateRange(1, 30)]
    [int]$MaxEpochAgeDays = 7
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot

$SourceUrl = "https://celestrak.org/NORAD/elements/gp.php?GROUP=resource&FORMAT=csv"

$RawDirectory = Join-Path $Root "data\raw\resource"
$ProcessedDirectory = Join-Path $Root "data\processed\resource"
$DocumentationDirectory = Join-Path $Root "docs\datasets"

$RawPath = Join-Path $RawDirectory "original.csv"
$SourcePath = Join-Path $RawDirectory "source.json"
$ManifestPath = Join-Path $DocumentationDirectory "resource-manifest.json"

$Culture = [System.Globalization.CultureInfo]::InvariantCulture

$DateStyles = [System.Globalization.DateTimeStyles]::AssumeUniversal `
    -bor [System.Globalization.DateTimeStyles]::AdjustToUniversal

$RequiredFields = @(
    "OBJECT_NAME",
    "OBJECT_ID",
    "NORAD_CAT_ID",
    "EPOCH",
    "INCLINATION",
    "RA_OF_ASC_NODE",
    "ECCENTRICITY",
    "ARG_OF_PERICENTER",
    "MEAN_ANOMALY",
    "MEAN_MOTION",
    "BSTAR",
    "MEAN_MOTION_DOT",
    "MEAN_MOTION_DDOT",
    "REV_AT_EPOCH",
    "EPHEMERIS_TYPE"
)

$NumericFields = @(
    "INCLINATION",
    "RA_OF_ASC_NODE",
    "ECCENTRICITY",
    "ARG_OF_PERICENTER",
    "MEAN_ANOMALY",
    "MEAN_MOTION",
    "BSTAR",
    "MEAN_MOTION_DOT",
    "MEAN_MOTION_DDOT"
)

$DatasetSizes = @(10, 25, 50, 100)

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

function Convert-Double {
    param($Value)

    $number = 0.0

    $valid = [double]::TryParse(
        [string]$Value,
        [System.Globalization.NumberStyles]::Float,
        $Culture,
        [ref]$number
    )

    if (-not $valid -or
        [double]::IsNaN($number) -or
        [double]::IsInfinity($number)) {

        throw "Invalid numeric field: $Value"
    }

    return $number
}

function Convert-Integer {
    param($Value)

    $number = 0

    $valid = [int]::TryParse(
        [string]$Value,
        [System.Globalization.NumberStyles]::Integer,
        $Culture,
        [ref]$number
    )

    if (-not $valid) {
        throw "Invalid integer field: $Value"
    }

    return $number
}

function Convert-Epoch {
    param($Value)

    $text = [string]$Value

    if ($text -notmatch '^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(\.\d{1,7})?Z?$') {
        throw "Invalid epoch format: $text"
    }

    return [DateTimeOffset]::Parse(
        $text,
        $Culture,
        $DateStyles
    )
}

try {
    Write-Host ""
    Write-Host "========================================"
    Write-Host " ORBIT-Lab Satellite Dataset Preparation"
    Write-Host "========================================"

    # 1. Create directories

    foreach ($directory in @(
        $RawDirectory,
        $ProcessedDirectory,
        $DocumentationDirectory
    )) {
        New-Item `
            -Path $directory `
            -ItemType Directory `
            -Force | Out-Null
    }

    # 2. Download or reuse original snapshot

    $RawExists = Test-Path $RawPath
    $SourceExists = Test-Path $SourcePath

    if ($RawExists -and $SourceExists) {
        Write-Host "[CACHE] Reusing original dataset."

        $Source = Get-Content `
            $SourcePath -Raw | ConvertFrom-Json

        Assert-Condition `
            ($Source.sourceUrl -eq $SourceUrl) `
            "Source URL mismatch."

        Assert-Condition `
            ((Get-Sha256 $RawPath) -eq $Source.sha256) `
            "Original dataset checksum mismatch."
    }
    elseif ($RawExists -or $SourceExists) {
        throw "Incomplete snapshot. Inspect the raw directory."
    }
    else {
        Write-Host "[DOWNLOAD] CelesTrak Earth Resources"

        $TemporaryPath = "$RawPath.download"

        try {
            Invoke-WebRequest `
                -Uri $SourceUrl `
                -UseBasicParsing `
                -TimeoutSec 60 `
                -MaximumRedirection 0 `
                -OutFile $TemporaryPath

            $preview = Get-Content `
                $TemporaryPath `
                -TotalCount 1

            Assert-Condition `
                ($preview -match "NORAD_CAT_ID" -and
                 $preview -match "EPOCH" -and
                 $preview -match "MEAN_MOTION") `
                "Downloaded response is not OMM CSV."

            Move-Item `
                -Path $TemporaryPath `
                -Destination $RawPath

            $Source = [ordered]@{
                provider = "CelesTrak"
                group = "resource"
                sourceUrl = $SourceUrl
                downloadedAtUtc = [DateTime]::UtcNow.ToString("o")
                sha256 = Get-Sha256 $RawPath
            }

            $Source | ConvertTo-Json -Depth 10 |
                Set-Content $SourcePath -Encoding UTF8
        }
        catch {
            Remove-Item `
                $TemporaryPath `
                -ErrorAction SilentlyContinue

            throw
        }
    }

    # 3. Read original CSV

    $Records = @(Import-Csv $RawPath)

    Assert-Condition `
        ($Records.Count -gt 0) `
        "No satellite records found."

    foreach ($field in $RequiredFields) {
        Assert-Condition `
            ($Records[0].PSObject.Properties.Name -contains $field) `
            "Missing OMM field: $field"
    }

    Write-Host "[PASS] OMM CSV schema"
    Write-Host "[INFO] Original records: $($Records.Count)"

    # 4. Validate orbital elements

    $ReferenceTime = [DateTimeOffset]::Parse(
        [string]$Source.downloadedAtUtc,
        $Culture,
        $DateStyles
    )

    $StartUtc = $ReferenceTime.UtcDateTime.ToString(
        "yyyy-MM-ddTHH:mm:ssZ",
        $Culture
    )

    $ValidRecords = @{}
    $RejectedRecords = 0
    $DuplicateRecords = 0

    foreach ($record in $Records) {
        try {
            $noradId = Convert-Integer $record.NORAD_CAT_ID

            $ephemerisType = Convert-Integer `
                $record.EPHEMERIS_TYPE

            $revolution = Convert-Integer `
                $record.REV_AT_EPOCH

            Assert-Condition `
                ($noradId -gt 0) `
                "Invalid NORAD ID."

            Assert-Condition `
                ($ephemerisType -eq 0) `
                "Unsupported ephemeris type."

            Assert-Condition `
                ($revolution -ge 0) `
                "Invalid revolution number."

            Assert-Condition `
                (-not [string]::IsNullOrWhiteSpace(
                    $record.OBJECT_NAME
                )) `
                "Missing satellite name."

            $epoch = Convert-Epoch $record.EPOCH

            $epochOffsetDays = (
                $ReferenceTime - $epoch
            ).TotalDays

            Assert-Condition `
                ([Math]::Abs($epochOffsetDays) -le $MaxEpochAgeDays) `
                "Epoch outside the supported time window."

            $values = @{}

            foreach ($field in $NumericFields) {
                $values[$field] = Convert-Double $record.$field
            }

            Assert-Condition `
                ($values.MEAN_MOTION -gt 0) `
                "Invalid mean motion."

            Assert-Condition `
                ($values.ECCENTRICITY -ge 0 -and
                 $values.ECCENTRICITY -lt 1) `
                "Invalid eccentricity."

            Assert-Condition `
                ($values.INCLINATION -ge 0 -and
                 $values.INCLINATION -le 180) `
                "Invalid inclination."

            foreach ($field in @(
                "RA_OF_ASC_NODE",
                "ARG_OF_PERICENTER",
                "MEAN_ANOMALY"
            )) {
                Assert-Condition `
                    ($values[$field] -ge 0 -and
                     $values[$field] -lt 360) `
                    "Invalid angle: $field"
            }

            # Retain the newest valid element set
            # for each unique NORAD catalog ID.

            if ($ValidRecords.ContainsKey($noradId)) {
                $DuplicateRecords++

                if ($epoch -le $ValidRecords[$noradId].Epoch) {
                    continue
                }
            }

            $ValidRecords[$noradId] = [PSCustomObject]@{
                NoradId = $noradId
                Epoch = $epoch
                Record = $record
            }
        }
        catch {
            $RejectedRecords++

            Write-Host `
                "[SKIP] $($record.NORAD_CAT_ID): $($_.Exception.Message)" `
                -ForegroundColor Yellow
        }
    }

    $SortedRecords = @(
        $ValidRecords.Values |
            Sort-Object -Property NoradId
    )

    Write-Host "[INFO] Valid records: $($SortedRecords.Count)"
    Write-Host "[INFO] Rejected records: $RejectedRecords"
    Write-Host "[INFO] Duplicate records: $DuplicateRecords"

    Assert-Condition `
        ($SortedRecords.Count -ge 100) `
        "At least 100 valid unique satellites are required."

    # 5. Generate nested benchmark datasets

    $Datasets = @()

    foreach ($size in $DatasetSizes) {
        $fileName = "satellites_{0:D3}.csv" -f $size

        $filePath = Join-Path `
            $ProcessedDirectory `
            $fileName

        $selected = @(
            $SortedRecords | Select-Object -First $size
        )

        $selected |
            ForEach-Object { $_.Record } |
            Select-Object -Property $RequiredFields |
            Export-Csv `
                -Path $filePath `
                -NoTypeInformation `
                -Encoding UTF8

        $exported = @(Import-Csv $filePath)

        Assert-Condition `
            ($exported.Count -eq $size) `
            "Dataset record count mismatch."

        $pairCount = [int](
            $size * ($size - 1) / 2
        )

        $sortedEpochs = @(
            $selected |
                ForEach-Object { $_.Epoch } |
                Sort-Object
        )

        $Datasets += [ordered]@{
            file = "data/processed/resource/$fileName"
            satellites = $size
            pairs = $pairCount
            sha256 = Get-Sha256 $filePath
            earliestEpochUtc = $sortedEpochs[0].ToString("o")
            latestEpochUtc = $sortedEpochs[-1].ToString("o")
            noradIds = @(
                $selected |
                    ForEach-Object { $_.NoradId }
            )
        }

        Write-Host `
            "[PASS] $fileName : $size satellites, $pairCount pairs" `
            -ForegroundColor Green
    }

    # 6. Create reproducibility manifest

    $Manifest = [ordered]@{
        project = "ORBIT-Lab"
        dataset = "Earth Resources"
        provider = $Source.provider
        sourceUrl = $Source.sourceUrl
        downloadedAtUtc = $Source.downloadedAtUtc
        preparedAtUtc = [DateTime]::UtcNow.ToString("o")
        analysisStartUtc = $StartUtc
        format = "OMM-based CSV"
        propagationModel = "SGP4"
        originalFile = "data/raw/resource/original.csv"
        originalSha256 = Get-Sha256 $RawPath
        originalRecords = $Records.Count
        validUniqueRecords = $SortedRecords.Count
        rejectedRecords = $RejectedRecords
        duplicateRecords = $DuplicateRecords
        maxAbsoluteEpochOffsetDays = $MaxEpochAgeDays
        selectionPolicy = "Latest valid epoch per NORAD ID; ascending NORAD ID; nested prefixes"
        datasets = $Datasets
    }

    $Manifest | ConvertTo-Json -Depth 20 |
        Set-Content $ManifestPath -Encoding UTF8

    Write-Host ""
    Write-Host "========================================"
    Write-Host " Dataset Preparation Summary"
    Write-Host "========================================"
    Write-Host "Original records : $($Records.Count)"
    Write-Host "Valid satellites : $($SortedRecords.Count)"
    Write-Host "Rejected records : $RejectedRecords"
    Write-Host "Duplicate records: $DuplicateRecords"
    Write-Host "Datasets         : $($Datasets.Count)"
    Write-Host "Analysis UTC     : $StartUtc"
    Write-Host "Manifest         : $ManifestPath"
    Write-Host "RESULT           : PASSED" -ForegroundColor Green
    Write-Host "========================================"

    exit 0
}
catch {
    Write-Host ""
    Write-Host "[FAIL] $($_.Exception.Message)" `
        -ForegroundColor Red

    Write-Host "RESULT: FAILED"
    exit 1
}