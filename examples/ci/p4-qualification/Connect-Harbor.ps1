#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9_.-]+@[a-zA-Z0-9_.-]+$')][string] $SshTarget,
    [Parameter(Mandatory)][string] $IdentityFile,
    [ValidateRange(1024, 65535)][int] $LocalPort = 16670,
    [ValidateRange(1024, 65535)][int] $RemotePort = 16670,
    [switch] $Reconnect
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$key = (Get-Item -LiteralPath $IdentityFile).FullName
$forward = "127.0.0.1:${LocalPort}:127.0.0.1:$RemotePort"
do {
    & ssh.exe -N -T -i $key -L $forward -o BatchMode=yes -o IdentitiesOnly=yes `
        -o StrictHostKeyChecking=yes -o ExitOnForwardFailure=yes -o ConnectTimeout=8 `
        -o ServerAliveInterval=15 -o ServerAliveCountMax=3 $SshTarget
    $exitCode = $LASTEXITCODE
    if ($Reconnect) {
        Start-Sleep -Seconds 15
    }
} while ($Reconnect)

exit $exitCode
