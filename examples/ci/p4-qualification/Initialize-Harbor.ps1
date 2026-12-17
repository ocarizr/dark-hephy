#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $P4,
    [Parameter(Mandatory)][string] $Endpoint,
    [Parameter(Mandatory)][string] $Tickets,
    [Parameter(Mandatory)][string] $ArchiveRoot,
    [Parameter(Mandatory)][string] $CheckpointPrefix,
    [ValidateRange(1, 4096)][int] $ReserveGiB = 69,
    [switch] $Resume,
    [switch] $ReadPasswordsFromStdin
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if (!$Endpoint.StartsWith('rsh:', [StringComparison]::Ordinal)) {
    throw 'Initialize the new database over a private process pipe before opening its listener.'
}

$env:P4TICKETS = $Tickets
$env:P4CONFIG = '.harbor-bootstrap-no-config'
$env:P4ENVIRO = "$Tickets.env"
$env:P4PASSWD = ''
$admin = 'harbor-admin'
$roles = [ordered]@{
    'harbor-source' = 'Source maintainer'
    'harbor-ci' = 'Binary publisher'
    'harbor-artist' = 'Read-only artist'
}
$common = @('-p', $Endpoint, '-u', $admin)

function Invoke-Admin {
    & $P4 @common @args
    if ($LASTEXITCODE -ne 0) {
        throw "P4 admin command failed ($LASTEXITCODE): $($args[0])"
    }
}

function Set-Form {
    param([string] $Form, [string[]] $Command)
    $Form | & $P4 @common @Command
    if ($LASTEXITCODE -ne 0) {
        throw "P4 form update failed ($LASTEXITCODE): $($Command[0])"
    }
}

function Read-Password {
    param([string] $User)
    if ($ReadPasswordsFromStdin) {
        $line = [Console]::ReadLine()
        if ([string]::IsNullOrEmpty($line)) {
            throw "Missing password input for $User."
        }

        return $line
    }

    $secret = Read-Host "Password for $User" -AsSecureString
    try {
        [Net.NetworkCredential]::new('', $secret).Password
    } finally {
        $secret.Dispose()
    }
}

function Invoke-PasswordCommand {
    param([string[]] $InputLines, [string[]] $Command)
    $InputLines | & $P4 @common @Command
    if ($LASTEXITCODE -ne 0) {
        throw "P4 password operation failed ($LASTEXITCODE): $($Command[0])"
    }
}

# On resume, supply the previously assigned administrator password.
$null = Invoke-Admin info
$password = Read-Password $admin
try {
    if (!$Resume -and !(Test-Path -LiteralPath "$Tickets.initialized")) {
        Invoke-PasswordCommand @($password, $password) @('passwd')
        New-Item -ItemType File -Path "$Tickets.initialized" | Out-Null
    }

    Invoke-PasswordCommand @($password) @('login')
} finally {
    $password = $null
}

Set-Form @"
Protections:
	super user harbor-admin * //...
	write user harbor-source * //Harbor/Main/...
	read user harbor-ci * //Harbor/Main/...
	list user harbor-ci * //Harbor/Binaries/...
	write user harbor-ci * //Harbor/Binaries/Editor.zip
	read user harbor-artist * //Harbor/Main/...
	read user harbor-artist * //Harbor/Binaries/...
"@ @('protect', '-i')

foreach ($entry in $roles.GetEnumerator()) {
    Set-Form @"
User: $($entry.Key)
FullName: $($entry.Value)
Email: $($entry.Key)@example.invalid
Type: standard
AuthMethod: perforce
"@ @('user', '-f', '-i')
}

Invoke-Admin configure set security=4
Invoke-Admin configure set dm.user.noautocreate=2
Invoke-Admin configure set dm.user.setinitialpasswd=0
Invoke-Admin configure set dm.user.resetpassword=1
Invoke-Admin configure set 'filesys.windows.lfn=1'
Invoke-Admin configure set "server.depot.root=$ArchiveRoot"
Invoke-Admin configure set "journalPrefix=$CheckpointPrefix"
foreach ($volume in 'P4ROOT', 'P4JOURNAL', 'P4LOG', 'depot') {
    Invoke-Admin configure set "filesys.$volume.min=${ReserveGiB}G"
}

Set-Form @'
Depot: Harbor
Owner: harbor-admin
Description:
	Harbor qualification
Type: stream
StreamDepth: //Harbor/1
Map: Harbor/...
'@ @('depot', '-i')

foreach ($name in 'Main', 'Binaries') {
    Set-Form @"
Stream: //Harbor/$name
Owner: harbor-admin
Name: $name
Parent: none
Type: mainline
Options: allsubmit locked notoparent nofromparent mergedown
ParentView: noinherit
Paths:
	share ...
"@ @('stream', '-i')
}

Set-Form @'
TypeMap:
	binary+l //Harbor/Main/....uasset
	binary+l //Harbor/Main/....umap
	binary+l //Harbor/Main/....ubulk
	binary+l //Harbor/Main/....uexp
	binary+F //Harbor/Binaries/Editor.zip
'@ @('typemap', '-i')

foreach ($role in $roles.Keys) {
    $status = & $P4 @common -ztag user -o $role
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to inspect $role."
    }

    if ($status -notmatch '^\.\.\. passwordChange ') {
        $password = Read-Password $role
        try {
            Invoke-PasswordCommand @($password, $password) @('passwd', $role)
        } finally {
            $password = $null
        }
    }
}

New-Item -ItemType File -Path "$Tickets.ready" -Force | Out-Null
