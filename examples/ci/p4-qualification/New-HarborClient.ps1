#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $P4,
    [Parameter(Mandatory)][string] $Root,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_-]+$')][string] $Client,
    [Parameter(Mandatory)][ValidateSet('harbor-source', 'harbor-ci', 'harbor-artist')][string] $User,
    [Parameter(Mandatory)][ValidateSet('Main', 'Binaries')][string] $Stream,
    [ValidateRange(1024, 65535)][int] $Port = 16670
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$endpoint = "127.0.0.1:$Port"
$common = @('-p', $endpoint, '-u', $User, '-c', $Client)
$rootPath = [IO.Path]::GetFullPath($Root).TrimEnd('\')
if ($rootPath -notmatch '^[A-Za-z]:\\.+$' -or !$env:P4TICKETS) {
    throw 'Select a dedicated absolute workspace path and a scoped P4TICKETS file.'
}

$existing = & $P4 @common -ztag clients -e $Client
if ($LASTEXITCODE -ne 0) {
    throw 'Failed to check for a workspace collision.'
}

if ($existing) {
    $spec = & $P4 @common -ztag client -o $Client
    if ($LASTEXITCODE -ne 0 -or "... Root $rootPath" -notin $spec -or
        "... Owner $User" -notin $spec -or "... Stream //Harbor/$Stream" -notin $spec -or
        "... Host $($env:COMPUTERNAME)" -notin $spec) {
        throw 'An existing workspace has different settings.'
    }
} else {
    if (Test-Path -LiteralPath $Root) {
        throw 'Use a fresh workspace root.'
    }

    @"
Client: $Client
Owner: $User
Host: $($env:COMPUTERNAME)
Root: $rootPath
Options: noallwrite noclobber nocompress locked nomodtime rmdir
LineEnd: local
Stream: //Harbor/$Stream
"@ | & $P4 @common client -i
    if ($LASTEXITCODE -ne 0) {
        throw 'Workspace creation failed.'
    }
}

[void][IO.Directory]::CreateDirectory($rootPath)
$config = Join-Path $rootPath 'p4config.harbor'
$settings = @("P4PORT=$endpoint", "P4USER=$User", "P4CLIENT=$Client", "P4TICKETS=$env:P4TICKETS")
if ($Stream -eq 'Main') {
    $settings += 'P4IGNORE=p4ignore.txt'
}

if (Test-Path -LiteralPath $config) {
    if (Compare-Object $settings (Get-Content -LiteralPath $config)) {
        throw 'An existing workspace config has different settings.'
    }
} else {
    Set-Content -LiteralPath $config -Value $settings -Encoding Ascii
}
