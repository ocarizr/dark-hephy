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
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

Get-Content (Join-Path $reports 'run.log')
exit 0
