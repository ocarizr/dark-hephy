#Requires -Version 7.3
param(
    [Parameter(Mandatory)] [string] $HostName,
    [Parameter(Mandatory)] [string] $Binary,
    [Parameter(Mandatory)] [string] $ExpectedSha256
)

$ErrorActionPreference = 'Stop'

$revision = git rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $revision -cne $env:GITHUB_SHA) {
  throw 'The tested checkout does not match the workflow revision.'
}

$tree = git rev-parse 'HEAD^{tree}'
if ($LASTEXITCODE -ne 0) {
  exit $LASTEXITCODE
}

$version = & $Binary --version
if ($LASTEXITCODE -ne 0) {
  exit $LASTEXITCODE
}

if ((Get-FileHash -LiteralPath $Binary).Hash.ToLowerInvariant() -cne $ExpectedSha256) {
  throw 'The executable changed during CLI verification.'
}

[ordered]@{
  revision = $revision
  tree = $tree
  run_id = $env:GITHUB_RUN_ID
  run_attempt = $env:GITHUB_RUN_ATTEMPT
  host = $HostName
  architecture = $env:RUNNER_ARCH
  executable = Split-Path -Leaf $Binary
  version = $version
  sha256 = $ExpectedSha256
} | ConvertTo-Json | Set-Content -LiteralPath out/native-health.json -Encoding utf8NoBOM
