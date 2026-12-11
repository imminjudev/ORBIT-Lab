param(
    [ValidateRange(1, 30)]
    [int]$MaxEpochAgeDays = 10
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $PSScriptRoot

$RawPath = Join-Path $Root "data\raw\spacetrack\gp.csv"

$OutputDirectory = Join-Path $Root "data\processed\spacetrack"

$ManifestPath = Join-Path $Root "docs\datasets\spacetrack-manifest.json"

$SourceUrl = "https://www.space-track.org/basicspacedata/query/class/gp/decay_date/null-val/epoch/%3Enow-10/orderby/norad_cat_id/format/csv"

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
    "EPHEMERIS_TYPE",
    "OBJECT_TYPE",
    "CENTER_NAME",
    "REF_FRAME",
    "TIME_SYSTEM",
    "MEAN_ELEMENT_THEORY"
)

$ExportFields = $RequiredFields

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

$DatasetSizes = @(100, 1000, 5000, 10000, 20000, 30000)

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

    $text = ([string]$Value).Trim().Replace(" ", "T")

    if ($text -notmatch '^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(\.\d{1,7})?Z?$') {
        throw "Invalid epoch format."
    }

    return [DateTimeOffset]::Parse(
        $text,
        $Culture,
        $DateStyles
    )
}

function Get-PairCount {
    param([long]$Count)

    return [long]($Count * ($Count - 1) / 2)
}

function Get-TypeStatistics {
    param($Records)

    return @(
        $Records |
            Group-Object -Property OBJECT_TYPE |
            Sort-Object Name |
            ForEach-Object {
                [ordered]@{
                    type = $_.Name
                    count = $_.Count
                }
            }
    )
}

function Export-Dataset {
    param(
        [string]$FileName,
        [object[]]$Records
    )

    $path = Join-Path $OutputDirectory $FileName

    $Records |
        Select-Object -Property $ExportFields |
        Export-Csv `
            -Path $path `
            -NoTypeInformation `
            -Encoding UTF8

    $verified = @(Import-Csv $path)

    Assert-Condition `
        ($verified.Count -eq $Records.Count) `
        "Dataset row count mismatch."

    $uniqueCount = @(
        $verified.NORAD_CAT_ID |
            Sort-Object -Unique
    ).Count

    Assert-Condition `
        ($uniqueCount -eq $Records.Count) `
        "Duplicate NORAD IDs in exported dataset."

    Write-Host `
        "[PASS] $FileName : $($Records.Count) objects" `
        -ForegroundColor Green

    return [ordered]@{
        file = "data/processed/spacetrack/$FileName"
        objects = $Records.Count
        pairs = Get-PairCount $Records.Count
        sha256 = Get-Sha256 $path
        sizeBytes = (Get-Item $path).Length
        objectTypes = Get-TypeStatistics $Records
    }
}

try {
    $Stopwatch = [System.Diagnostics.Stopwatch]::StartNew()

    Write-Host ""
    Write-Host "========================================"
    Write-Host " ORBIT-Lab Large-Scale Dataset"
    Write-Host "========================================"

    # 1. Verify original snapshot

    Assert-Condition `
        (Test-Path $RawPath -PathType Leaf) `
        "Missing Space-Track GP CSV: $RawPath"

    Assert-Condition `
        (-not (Test-Path $ManifestPath)) `
        "Manifest already exists. Preserve the previous snapshot."

    Assert-Condition `
        (-not (Test-Path $OutputDirectory)) `
        "Output directory already exists."

    $RawFile = Get-Item $RawPath

    $RawHash = Get-Sha256 $RawPath

    $ReferenceTime = [DateTimeOffset]::new(
        $RawFile.LastWriteTimeUtc
    )

    $AnalysisStartUtc = $ReferenceTime.UtcDateTime.ToString(
        "yyyy-MM-ddTHH:mm:ssZ",
        $Culture
    )

    Write-Host "[INFO] Source SHA256: $RawHash"
    Write-Host "[INFO] Analysis UTC: $AnalysisStartUtc"

    # 2. Read CSV

    $RawRecords = @(Import-Csv $RawPath)

    Assert-Condition `
        ($RawRecords.Count -gt 0) `
        "No GP records found."

    foreach ($field in $RequiredFields) {
        Assert-Condition `
            ($RawRecords[0].PSObject.Properties.Name -contains $field) `
            "Missing required field: $field"
    }

    Write-Host "[INFO] Original records: $($RawRecords.Count)"
    Write-Host "[PASS] Space-Track GP schema"

    # 3. Validate and deduplicate

    $UniqueRecords = @{}

    $Rejected = New-Object `
        'System.Collections.Generic.List[object]'

    $DuplicateCount = 0

    $ProcessedCount = 0

    foreach ($record in $RawRecords) {

        $ProcessedCount++

        if ($ProcessedCount % 1000 -eq 0) {
            Write-Progress `
                -Activity "Validating orbital elements" `
                -Status "$ProcessedCount / $($RawRecords.Count)" `
                -PercentComplete (
                    100.0 * $ProcessedCount /
                    $RawRecords.Count
                )
        }

        try {
            $noradId = Convert-Integer $record.NORAD_CAT_ID

            Assert-Condition `
                ($noradId -gt 0) `
                "Invalid NORAD ID."

            Assert-Condition `
                ($record.CENTER_NAME -eq "EARTH") `
                "Unsupported center."

            Assert-Condition `
                ($record.REF_FRAME -eq "TEME") `
                "Unsupported reference frame."

            Assert-Condition `
                ($record.TIME_SYSTEM -eq "UTC") `
                "Unsupported time system."

            Assert-Condition `
                ($record.MEAN_ELEMENT_THEORY -eq "SGP4") `
                "Unsupported orbital model."

            Assert-Condition `
                ((Convert-Integer $record.EPHEMERIS_TYPE) -eq 0) `
                "Unsupported ephemeris type."

            Assert-Condition `
                ((Convert-Integer $record.REV_AT_EPOCH) -ge 0) `
                "Invalid revolution number."

            Assert-Condition `
                (-not [string]::IsNullOrWhiteSpace(
                    $record.OBJECT_NAME
                )) `
                "Missing object name."

            Assert-Condition `
                ($record.OBJECT_NAME -notmatch "[\r\n]") `
                "Multiline object name."

            $epoch = Convert-Epoch $record.EPOCH

            Assert-Condition `
                ([Math]::Abs(
                    ($ReferenceTime - $epoch).TotalDays
                ) -le $MaxEpochAgeDays) `
                "Epoch outside configured window."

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
                    "Invalid orbital angle."
            }

            # Normalize epoch for ORBIT-Lab OMMParser.

            $record.EPOCH = $epoch.UtcDateTime.ToString(
                "yyyy-MM-ddTHH:mm:ss.fffffffZ",
                $Culture
            )

            # Keep the newest record per NORAD ID.

            if ($UniqueRecords.ContainsKey($noradId)) {

                $DuplicateCount++

                if ($epoch -le $UniqueRecords[$noradId].Epoch) {
                    continue
                }
            }

            $UniqueRecords[$noradId] = [PSCustomObject]@{
                Id = $noradId
                Epoch = $epoch
                Data = $record
            }
        }
        catch {
            $Rejected.Add(
                [PSCustomObject]@{
                    noradId = $record.NORAD_CAT_ID
                    reason = $_.Exception.Message
                }
            )
        }
    }

    Write-Progress `
        -Activity "Validating orbital elements" `
        -Completed

    $ValidRecords = @(
        $UniqueRecords.Values |
            Sort-Object Id |
            ForEach-Object { $_.Data }
    )

    $ValidCount = $ValidRecords.Count

    Assert-Condition `
        ($ValidCount -ge 100) `
        "Insufficient valid records."

    Write-Host "[INFO] Valid objects: $ValidCount"
    Write-Host "[INFO] Rejected: $($Rejected.Count)"
    Write-Host "[INFO] Duplicates: $DuplicateCount"

    # 4. Create output directory

    New-Item `
        -Path $OutputDirectory `
        -ItemType Directory | Out-Null

    # 5. Export benchmark datasets

    $Datasets = @()
    $UnavailableSizes = @()

    foreach ($size in $DatasetSizes) {

        if ($ValidCount -lt $size) {
            $UnavailableSizes += $size

            Write-Host `
                "[SKIP] Dataset $size : insufficient real objects" `
                -ForegroundColor Yellow

            continue
        }

        $selected = @(
            $ValidRecords |
                Select-Object -First $size
        )

        $fileName = "objects_{0:D5}.csv" -f $size

        $Datasets += Export-Dataset `
            -FileName $fileName `
            -Records $selected
    }

    $Datasets += Export-Dataset `
        -FileName "objects_all.csv" `
        -Records $ValidRecords

    # 6. Save rejected records

    if ($Rejected.Count -gt 0) {
        $Rejected |
            Export-Csv `
                -Path (
                    Join-Path $OutputDirectory "rejected-records.csv"
                ) `
                -NoTypeInformation `
                -Encoding UTF8
    }

    # 7. Verify original file integrity

    Assert-Condition `
        ((Get-Sha256 $RawPath) -eq $RawHash) `
        "Original snapshot changed during processing."

    $Stopwatch.Stop()

    # 8. Create experiment manifest

    $Manifest = [ordered]@{
        project = "ORBIT-Lab"
        provider = "Space-Track.org"
        attribution = "USSPACECOM / USSF 18 SDS, via Space-Track.org"
        sourceUrl = $SourceUrl
        datasetClass = "GP"
        sourceFile = "data/raw/spacetrack/gp.csv"
        sourceSha256 = $RawHash

        sourceFileLastWriteUtc =
            $RawFile.LastWriteTimeUtc.ToString("o")

        analysisStartUtc = $AnalysisStartUtc

        referenceTimeBasis = "Source file last-write timestamp"

        preparedAtUtc = [DateTime]::UtcNow.ToString("o")

        format = "OMM-based CSV"
        referenceFrame = "TEME"
        timeSystem = "UTC"
        propagationModel = "SGP4"

        originalRecords = $RawRecords.Count
        validUniqueObjects = $ValidCount
        rejectedRecords = $Rejected.Count
        duplicateRecords = $DuplicateCount

        maxAbsoluteEpochOffsetDays = $MaxEpochAgeDays

        selectionPolicy = "Newest valid epoch per NORAD ID; nested ascending ID subsets"

        objectTypes = Get-TypeStatistics $ValidRecords

        theoreticalPairCount = Get-PairCount $ValidCount

        preparationTimeSeconds = [Math]::Round(
            $Stopwatch.Elapsed.TotalSeconds,
            3
        )

        unavailableDatasetSizes = $UnavailableSizes
        target20000Reached = ($ValidCount -ge 20000)
        target30000Reached = ($ValidCount -ge 30000)

        datasets = $Datasets
    }

    New-Item `
        -Path (Split-Path -Parent $ManifestPath) `
        -ItemType Directory `
        -Force | Out-Null

    $Manifest |
        ConvertTo-Json -Depth 20 |
        Set-Content $ManifestPath -Encoding UTF8

    # 9. Print summary

    Write-Host ""
    Write-Host "========================================"
    Write-Host " LARGE-SCALE DATASET SUMMARY"
    Write-Host "========================================"
    Write-Host "Source         : Space-Track.org"
    Write-Host "Original       : $($RawRecords.Count)"
    Write-Host "Valid Objects  : $ValidCount"
    Write-Host "Rejected       : $($Rejected.Count)"
    Write-Host "Duplicates     : $DuplicateCount"
    Write-Host "Total Pairs    : $(Get-PairCount $ValidCount)"
    Write-Host "Datasets       : $($Datasets.Count)"
    Write-Host "Analysis UTC   : $AnalysisStartUtc"
    Write-Host "Manifest       : $ManifestPath"
    Write-Host "========================================"

    foreach ($type in $Manifest.objectTypes) {
        Write-Host "$($type.type): $($type.count)"
    }

    if ($ValidCount -lt 20000) {
        Write-Host `
            "RESULT: PREPARED, 20000-OBJECT TARGET NOT REACHED" `
            -ForegroundColor Yellow

        exit 2
    }

    Write-Host "RESULT: PASSED" -ForegroundColor Green

    exit 0
}
catch {
    Write-Host `
        "[FAIL] $($_.Exception.Message)" `
        -ForegroundColor Red

    exit 1
}