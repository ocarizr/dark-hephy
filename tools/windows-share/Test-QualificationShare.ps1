#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^\\\\(?:\d{1,3}\.){3}\d{1,3}\\[a-z][a-z0-9-]{0,19}$')]
    [string]$Unc,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9-]+\\[a-z][a-z0-9-]{0,19}$')][string]$PublisherAccount
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'QualificationShare.psm1')
$server, $share = $Unc.Substring(2).Split('\')
$stage = 'connect to share'
$hint = 'Use net use from this Windows session. Check TCP 445, the Private LAN and the publisher login.'
try {
    $null = Get-Item -LiteralPath $Unc
    $connection = @(Get-SmbConnection | Where-Object { $_.ServerName -eq $server -and $_.ShareName -eq $share })
    if ($connection.Count -ne 1 -or $connection[0].Dialect -notmatch '^3\.' -or -not $connection[0].Encrypted -or
        $connection[0].Credential -ne $PublisherAccount) {
        throw 'Expected a single encrypted SMB 3 connection using the dedicated publisher.'
    }

    $stage = 'file operations'
    $hint = 'Check publisher Share Change and NTFS Modify rights, free space and the reported operation.'
    $checks = @(Invoke-QualificationFileProbe -Root $Unc)
    [ordered]@{
        result = 'pass'; unc = $Unc; smbDialect = $connection[0].Dialect
        encrypted = $true; checks = $checks
    } | ConvertTo-Json
} catch {
    $exception = $_.Exception
    while ($exception.InnerException -and -not $exception.Data.Contains('QualificationStage')) {
        $exception = $exception.InnerException
    }

    if ($exception.Data.Contains('QualificationStage')) { $stage = $exception.Data['QualificationStage'] }

    $native = $exception
    while ($native.InnerException) { $native = $native.InnerException }

    [ordered]@{
        result = 'fail'; unc = $Unc; stage = $stage
        hresult = '0x{0:X8}' -f $native.HResult; next = $hint
    } | ConvertTo-Json
    exit 1
}
