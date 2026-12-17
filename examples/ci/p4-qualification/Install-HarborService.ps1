#Requires -Version 5.1
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Stage', 'Prepare', 'Start')][string] $Phase,
    [Parameter(Mandatory)][ValidatePattern('^C:\\[a-zA-Z0-9_-]+$')][string] $Root,
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9_-]+$')][string] $ServiceName,
    [Parameter(Mandatory)][string] $VendorDirectory,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string] $ClientHash,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string] $ServerHash,
    [ValidateRange(1024, 65535)][int] $Port = 16670,
    [ValidateRange(1, 4096)][int] $ReserveGiB = 69
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$marker = Join-Path $Root 'harbor-qualification.service'
$tools = Join-Path $Root tools
if ([IO.Path]::GetFullPath($VendorDirectory) -ne (Join-Path $tools vendor)) {
    throw 'Use the vendor subdirectory inside the dedicated tools directory.'
}

$p4 = Join-Path $tools p4.exe
$p4d = Join-Path $tools p4d.exe
$p4s = Join-Path $tools p4s.exe
$db = Join-Path $Root db
$journal = Join-Path $Root 'journal\active.jnl'
$log = Join-Path $Root 'logs\p4d.log'
$layout = @('archives', 'checkpoints', 'db', 'journal', 'logs', 'tools')
$drive = [IO.DriveInfo]::new('C')
$floor = [Math]::Max($ReserveGiB * 1GB, [Math]::Ceiling($drive.TotalSize * .15))
if ($drive.AvailableFreeSpace -lt ($floor + 128MB)) {
    throw 'Insufficient free space above the reserved floor.'
}

function Assert-VendorBinary {
    param([string] $Path, [string] $Expected)
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    $hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    if ($hash -ne $Expected -or $signature.Status -ne 'Valid' -or
        $signature.SignerCertificate.Subject -notmatch 'CN="?Perforce Software') {
        throw "Signature or SHA-256 check failed for $Path."
    }
}

function Add-Access {
    param($Acl, $Identity, [string] $Rights)
    $rule = [Security.AccessControl.FileSystemAccessRule]::new(
        $Identity, $Rights, 'ContainerInherit,ObjectInherit', 'None', 'Allow')
    $Acl.AddAccessRule($rule)
}

$service = Get-CimInstance Win32_Service -Filter "Name='$ServiceName'"
if (Test-Path -LiteralPath $Root) {
    if ((Get-Item -LiteralPath $Root).Attributes -band [IO.FileAttributes]::ReparsePoint -or
        !(Test-Path -LiteralPath $marker) -or (Get-Content -LiteralPath $marker -Raw).Trim() -ne $ServiceName) {
        throw 'The existing root is outside this service setup.'
    }
} elseif ($service -or $Phase -ne 'Stage') {
    throw 'The service or root is inconsistent. Inspect before proceeding.'
} else {
    $acl = [Security.AccessControl.DirectorySecurity]::new()
    $acl.SetAccessRuleProtection($true, $false)
    foreach ($sid in 'S-1-5-18', 'S-1-5-32-544') {
        Add-Access $acl ([Security.Principal.SecurityIdentifier]::new($sid)) FullControl
    }

    [void][IO.Directory]::CreateDirectory($Root, $acl)
    Set-Content -LiteralPath $marker -Value $ServiceName -Encoding Ascii
}

if ($service -and ($service.PathName -ne $p4s -or $service.StartName -ne 'NT AUTHORITY\LocalService')) {
    throw 'The service name is already in use by a different configuration.'
}

if ($Phase -ne 'Start') {
    if ($service -and $service.State -ne 'Stopped') {
        throw 'Stop the dedicated service before preparing files.'
    }

    foreach ($directory in $layout) {
        $path = Join-Path $Root $directory
        if ([IO.Directory]::CreateDirectory($path).Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Refusing a reparse point at $path."
        }
    }

    if ($Phase -eq 'Stage') {
        [void][IO.Directory]::CreateDirectory($VendorDirectory)
        return
    }

    foreach ($entry in @(
        @{ Name = 'p4.exe'; Destination = $p4; Hash = $ClientHash },
        @{ Name = 'p4d.exe'; Destination = $p4d; Hash = $ServerHash },
        @{ Name = 'p4d.exe'; Destination = $p4s; Hash = $ServerHash }
    )) {
        if (!(Test-Path -LiteralPath $entry.Destination)) {
            $source = Join-Path $VendorDirectory $entry.Name
            Assert-VendorBinary $source $entry.Hash
            Copy-Item -LiteralPath $source -Destination $entry.Destination
        }

        Assert-VendorBinary $entry.Destination $entry.Hash
    }

    Write-Output "rsh:$p4d -r $db -J $journal -L $log -i -q"
    return
}

Assert-VendorBinary $p4 $ClientHash
Assert-VendorBinary $p4s $ServerHash
if (!(Test-Path -LiteralPath (Join-Path $tools 'bootstrap.tickets.ready'))) {
    throw 'Initialize and check authentication using p4d process mode first.'
}

$listener = @(Get-NetTCPConnection -State Listen -ErrorAction Stop |
    Where-Object LocalPort -eq $Port)
if ($listener | Where-Object { $_.LocalAddress -ne '127.0.0.1' -or $_.OwningProcess -ne $service.ProcessId }) {
    throw "Port $Port is already in use."
}

if (!$service) {
    & sc.exe create $ServiceName binPath= $p4s start= demand obj= 'NT AUTHORITY\LocalService'
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not register the dedicated service.'
    }
}

& sc.exe sidtype $ServiceName unrestricted
if ($LASTEXITCODE -ne 0) {
    throw 'Could not enable the dedicated service SID.'
}

$identity = [Security.Principal.NTAccount]::new('NT SERVICE', $ServiceName)
$acl = Get-Acl -LiteralPath $Root
Add-Access $acl $identity ReadAndExecute
Set-Acl -LiteralPath $Root -AclObject $acl
foreach ($directory in ($layout | Where-Object { $_ -ne 'tools' })) {
    $path = Join-Path $Root $directory
    $acl = Get-Acl -LiteralPath $path
    Add-Access $acl $identity Modify
    Set-Acl -LiteralPath $path -AclObject $acl
}

foreach ($setting in "P4ROOT=$db", "P4JOURNAL=$journal", "P4LOG=$log", "P4PORT=tcp4:127.0.0.1:$Port") {
    & $p4 set -S $ServiceName $setting
    if ($LASTEXITCODE -ne 0) {
        throw 'A service-scoped setting failed.'
    }
}

$parameters = "Registry::HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\$ServiceName\Parameters"
$acl = Get-Acl -Path $parameters
$rule = [Security.AccessControl.RegistryAccessRule]::new($identity, 'ReadKey,WriteKey', 'Allow')
$acl.SetAccessRule($rule)
Set-Acl -Path $parameters -AclObject $acl

Start-Service -Name $ServiceName
$service = Get-CimInstance Win32_Service -Filter "Name='$ServiceName'"
$listener = @(Get-NetTCPConnection -OwningProcess $service.ProcessId -State Listen -ErrorAction SilentlyContinue)
if ($listener.Count -ne 1 -or $listener[0].LocalAddress -ne '127.0.0.1' -or $listener[0].LocalPort -ne $Port) {
    Stop-Service -Name $ServiceName
    throw 'The service did not bind exclusively to the selected loopback port.'
}

Set-Service -Name $ServiceName -StartupType Automatic
