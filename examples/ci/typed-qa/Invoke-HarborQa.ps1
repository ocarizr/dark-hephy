param(
    [string] $Flavor = $env:DARKHEPHY_QA_FLAVOR,
    [string] $Branch = $env:DARKHEPHY_INPUT_QA_BRANCH,
    [string] $BuildNumber = $env:DARKHEPHY_QA_BUILD_NUMBER,
    [string] $Binary = 'darkhephy'
)

$ErrorActionPreference = 'Stop'
if ($Flavor -cnotin @('default', 'development', 'shipping') -or
    $Branch -cnotmatch '\A[a-z0-9][a-z0-9_-]{0,47}\z' -or
    $BuildNumber -cnotmatch '\A[1-9][0-9]{0,17}\z') {
    throw 'Supply a flavor, a QA branch slug and a positive build number.'
}

$env:DARKHEPHY_INPUT_QA_BRANCH = $Branch
$definition = Join-Path $PSScriptRoot 'Build.dh'
$reports = Join-Path (Get-Location) 'reports/typed-qa'
New-Item -ItemType Directory -Path $reports | Out-Null
$inputs = @('--input', ('build_number=' + $BuildNumber))
if ($Flavor -ne 'default') {
    $inputs += @('--input', ('flavor=' + $Flavor))
}

foreach ($operation in 'doctor', 'plan', 'run') {
    $arguments = @($operation, 'harbor_qa', '--file', $definition) + $inputs
    if ($operation -eq 'run') {
        $arguments += @('--out', (Join-Path $reports 'run'))
        $output = Join-Path $reports 'run.log'
    } else {
        $arguments += '--json'
        $output = Join-Path $reports "$operation.json"
    }

    @{ binary = $Binary; argv = $arguments; branch = $Branch } |
        ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 (Join-Path $reports "$operation.argv.json")
    & $Binary @arguments | Out-File -Encoding utf8 $output
    $status = $LASTEXITCODE
    if ($operation -eq 'run') {
        $package = Join-Path $reports 'run/step-1'
        foreach ($name in 'inventory.json', 'content-report.json', 'uat.stdout.log') {
            $file = Join-Path $package $name
            if (Test-Path -LiteralPath $file -PathType Leaf) {
                Copy-Item -LiteralPath $file -Destination $reports
            }
        }
    }

    if ($status -ne 0) {
        Get-Content -LiteralPath $output
        exit $status
    }
}

Get-Content (Join-Path $reports 'run.log')
exit 0
