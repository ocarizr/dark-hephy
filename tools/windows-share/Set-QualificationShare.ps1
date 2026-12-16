#Requires -Version 5.1
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Preflight', 'Setup', 'Rollback')][string]$Mode,
    [Parameter(Mandatory)][ValidatePattern('^\d{1,3}(\.\d{1,3}){3}$')][string]$HostAddress,
    [Parameter(Mandatory)][ValidatePattern('^\d{1,3}(\.\d{1,3}){3}$')][string]$BuildAddress,
    [ValidatePattern('^[A-Za-z]$')][string]$Drive = 'C',
    [ValidatePattern('^[a-z][a-z0-9-]{0,19}$')][string]$ShareName = 'darkhephy-qa',
    [ValidatePattern('^[a-z][a-z0-9-]{0,19}$')][string]$Publisher = 'dh-qa-publisher',
    [ValidateRange(1, 10240)][int]$MinimumFreeGiB = 20
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'QualificationShare.psm1')
$HostAddress = ([ipaddress]$HostAddress).ToString()
$BuildAddress = ([ipaddress]$BuildAddress).ToString()
$smbPort = 445
$usersSid = [Security.Principal.SecurityIdentifier]::new('S-1-5-32-545')
$adminsSid = [Security.Principal.SecurityIdentifier]::new('S-1-5-32-544')
$systemSid = [Security.Principal.SecurityIdentifier]::new('S-1-5-18')
$publisherName = "$env:COMPUTERNAME\$Publisher"
$adminName = $adminsSid.Translate([Security.Principal.NTAccount]).Value
$container = Join-Path ($Drive + ':\') "DarkHephyQualification-$ShareName"
$store = Join-Path $container 'store'
$configPath = Join-Path $container 'kit.json'
$ruleName = "DarkHephyQualification-SMB-$ShareName"
$unc = '\\{0}\{1}' -f $HostAddress, $ShareName

function New-DirectoryAcl {
    $acl = [Security.AccessControl.DirectorySecurity]::new()
    $acl.SetOwner($adminsSid)
    $acl.SetAccessRuleProtection($true, $false)
    foreach ($sid in @($adminsSid, $systemSid)) {
        $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
            $sid, 'FullControl', 'ContainerInherit, ObjectInherit', 'None', 'Allow'))
    }

    return $acl
}

function Assert-ContainerAcl {
    $directory = Get-Item -LiteralPath $container -Force
    $acl = Get-Acl -LiteralPath $container
    $wanted = (New-DirectoryAcl).GetSecurityDescriptorSddlForm('Owner, Access')
    # Windows can set the DACL auto-inherited flag when persisting the descriptor.
    $actual = $acl.GetSecurityDescriptorSddlForm('Owner, Access') -replace 'D:PAI', 'D:P'
    if (-not $directory.PSIsContainer -or ($directory.Attributes -band 'ReparsePoint') -or $actual -ne $wanted) {
        throw "Ownership or ACL conflict at $container. Use a fresh share name or inspect locally."
    }
}

function Read-KitConfig {
    if (-not (Test-Path -LiteralPath $container)) { return }

    Assert-ContainerAcl
    $file = Get-Item -LiteralPath $configPath -Force
    if ($file.PSIsContainer -or ($file.Attributes -band 'ReparsePoint')) { throw 'Kit state must be a regular file.' }

    $state = Get-Content -LiteralPath $configPath -Raw | ConvertFrom-Json
    if ($state.Schema -ne 1 -or $state.Id -notmatch '^[0-9a-f]{32}$' -or $state.ShareName -ne $ShareName -or
        $state.Publisher -ne $Publisher -or $state.HostAddress -ne $HostAddress -or $state.BuildAddress -ne $BuildAddress) {
        throw 'Configuration differs from the managed state. Use the original arguments for rollback.'
    }

    return "DHQA $($state.Id)"
}

function Assert-NetworkScope {
    $broad = @(Get-NetFirewallRule -PolicyStore ActiveStore -Enabled True -Direction Inbound -Action Allow |
        ForEach-Object {
            $rule = $_
            $port = $rule | Get-NetFirewallPortFilter
            if ($port.Protocol -in @('TCP', '6', 'Any', '256') -and (Test-TcpPort $port.LocalPort $smbPort)) {
                $application = $rule | Get-NetFirewallApplicationFilter
                $service = $rule | Get-NetFirewallServiceFilter
                $address = $rule | Get-NetFirewallAddressFilter
                # A Store package SID binds the rule to that app's traffic.
                $packageBound = $application.Package -match '^S-1-15-2-(?:\d+-){6}\d+$'
                if (-not $packageBound -and $application.Program -in @('Any', 'System') -and
                    $service.Service -in @('Any', 'LanmanServer') -and
                    ($rule.Profile -ne 'Private' -or @($address.RemoteAddress).Count -ne 1 -or
                    @($address.RemoteAddress)[0] -notin @($BuildAddress, "$BuildAddress/32"))) {
                    "Review existing TCP 445 allow rule locally: $($rule.DisplayName) [$($rule.Name)]; " +
                        "Profile=$($rule.Profile); Port=$($port.LocalPort -join ','); " +
                        "Program=$($application.Program); Service=$($service.Service); " +
                        "RemoteAddress=$($address.RemoteAddress -join ',')"
                }
            }
        })
    if ($broad.Count) {
        $broad | ForEach-Object { Write-Warning $_ }
        throw 'An existing TCP 445 allow rule can exceed the requested scope. Review it in Windows Firewall before setup.'
    }
}

function Assert-OwnedObjects {
    $script:localPublisher = Get-LocalUser | Where-Object Name -eq $Publisher
    $script:managedShare = Get-SmbShare | Where-Object Name -eq $ShareName
    $script:managedRule = Get-NetFirewallRule -PolicyStore PersistentStore | Where-Object Name -eq $ruleName
    foreach ($object in @($localPublisher, $managedShare, $managedRule)) {
        if ($null -ne $object -and (-not $tag -or $object.Description -ne $tag)) {
            throw 'Existing account, SMB share, or firewall rule conflicts with the kit. Use unused kit names.'
        }
    }

    if ($managedShare -and $managedShare.Path -ne $store) {
        throw 'The managed share path has changed. Inspect the share locally.'
    }

    if (Test-Path -LiteralPath $store) {
        $item = Get-Item -LiteralPath $store -Force
        if (-not $tag -or -not $item.PSIsContainer -or ($item.Attributes -band 'ReparsePoint')) {
            throw 'Store path conflicts with the kit. Inspect it locally.'
        }
    }

    if ($Mode -ne 'Rollback' -and $localPublisher) {
        if (-not $localPublisher.Enabled) { throw 'The publisher account is disabled. Review it locally.' }

        foreach ($group in Get-LocalGroup) {
            if ($group.SID -ne $usersSid -and
                @(Get-LocalGroupMember -SID $group.SID | Where-Object SID -eq $localPublisher.SID).Count) {
                throw 'The publisher belongs to an unexpected local group. Review memberships locally.'
            }
        }
    }
}

function Assert-ShareAccess {
    $allowed = @($managedShare | Get-SmbShareAccess)
    $publisherAccess = @($allowed | Where-Object {
        $_.AccountName -eq $publisherName -and $_.AccessControlType -eq 'Allow' -and $_.AccessRight -eq 'Change'
    })
    $adminAccess = @($allowed | Where-Object {
        $_.AccountName -eq $adminName -and $_.AccessControlType -eq 'Allow' -and $_.AccessRight -eq 'Full'
    })
    if (-not $managedShare.EncryptData -or $managedShare.CachingMode -ne 'None' -or
        $allowed.Count -ne 2 -or $publisherAccess.Count -ne 1 -or $adminAccess.Count -ne 1) {
        throw 'Share encryption, caching or access has drifted. Roll back the kit share before recreating it.'
    }
}

function Assert-ActiveRule {
    $active = Get-NetFirewallRule -Name $ruleName -PolicyStore ActiveStore
    $address = $active | Get-NetFirewallAddressFilter
    $port = $active | Get-NetFirewallPortFilter
    $interface = $active | Get-NetFirewallInterfaceFilter
    if ($active.Description -ne $tag -or $active.Profile -ne 'Private' -or $active.Action -ne 'Allow' -or
        $active.Direction -ne 'Inbound' -or $active.Enabled -ne 'True' -or $port.Protocol -ne 'TCP' -or
        @($port.LocalPort).Count -ne 1 -or @($port.LocalPort)[0] -ne "$smbPort" -or
        @($address.LocalAddress).Count -ne 1 -or @($address.LocalAddress)[0] -notin @($HostAddress, "$HostAddress/32") -or
        @($address.RemoteAddress).Count -ne 1 -or @($address.RemoteAddress)[0] -notin @($BuildAddress, "$BuildAddress/32") -or
        @($interface.InterfaceAlias).Count -ne 1 -or @($interface.InterfaceAlias)[0] -ne $hostIp.InterfaceAlias -or
        $active.EdgeTraversalPolicy -ne 'Block') { throw 'The active kit firewall rule differs from the requested scope.' }
}

function Set-StoreAcl {
    param([Security.Principal.SecurityIdentifier]$PublisherSid)
    $acl = New-DirectoryAcl
    if ($PublisherSid) {
        $rootRights = [Security.AccessControl.FileSystemRights]::Modify -band
            (-bnot [Security.AccessControl.FileSystemRights]::Delete)
        $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
            $PublisherSid, $rootRights, 'None', 'None', 'Allow'))
        $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
            $PublisherSid, 'Modify', 'ContainerInherit, ObjectInherit', 'InheritOnly', 'Allow'))
    }

    Set-Acl -LiteralPath $store -AclObject $acl
}

if (-not [Environment]::Is64BitProcess -or $PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Run in 64-bit Windows PowerShell (powershell.exe).'
}

$os = Get-CimInstance Win32_OperatingSystem
$edition = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').EditionID
if ($os.ProductType -ne 1 -or [int]$os.BuildNumber -lt 22000) { throw 'The share host must be Windows 11.' }

$disk = Get-CimInstance Win32_LogicalDisk -Filter ("DeviceID='{0}:'" -f $Drive)
if (-not $disk -or $disk.DriveType -ne 3 -or $disk.FileSystem -ne 'NTFS') {
    throw 'Choose a local fixed NTFS volume using -Drive.'
}

$tag = Read-KitConfig
Assert-OwnedObjects

if ($Mode -ne 'Rollback') {
    $hostIp = Get-NetIPAddress -AddressFamily IPv4 -IPAddress $HostAddress
    if (@($hostIp).Count -ne 1 -or $hostIp.AddressState -ne 'Preferred' -or
        -not (Test-SharedLan $HostAddress $BuildAddress $hostIp.PrefixLength)) {
        throw 'Use two distinct private IPv4 addresses on the same directly attached LAN subnet.'
    }

    $profile = Get-NetConnectionProfile -InterfaceIndex $hostIp.InterfaceIndex
    if ($profile.NetworkCategory -ne 'Private') {
        throw "Host address $HostAddress uses interface index $($hostIp.InterfaceIndex) with network category '$($profile.NetworkCategory)'. Use a trusted Private LAN."
    }

    $firewall = Get-NetFirewallProfile -PolicyStore ActiveStore
    $unsafe = @($firewall | Where-Object { $_.Enabled -ne 'True' -or $_.DefaultInboundAction -eq 'Allow' })
    if ($unsafe.Count) {
        $details = ($unsafe | ForEach-Object {
            "$($_.Name) (Enabled=$($_.Enabled), DefaultInboundAction=$($_.DefaultInboundAction))"
        }) -join ', '
        throw "Windows Firewall profile settings are incompatible: $details. Keep Windows Firewall enabled and the inbound default blocking on every profile."
    }

    $privateFirewall = $firewall | Where-Object Name -eq 'Private'
    if ($privateFirewall.AllowInboundRules -eq 'False' -or $privateFirewall.AllowLocalFirewallRules -eq 'False') {
        throw "Private firewall policy blocks the kit rule (AllowInboundRules=$($privateFirewall.AllowInboundRules), AllowLocalFirewallRules=$($privateFirewall.AllowLocalFirewallRules)). Use a compatible host or review the effective policy with its owner."
    }

    if ((Get-Service -Name LanmanServer).Status -ne 'Running') { throw 'The Windows Server service must already be running.' }

    $smb = Get-SmbServerConfiguration
    if (-not $smb.EnableSMB2Protocol -or $smb.EnableSMB1Protocol) {
        throw 'The host needs SMB2/3 enabled and SMB1 disabled. Review the host baseline locally.'
    }

    if ($disk.FreeSpace -lt $MinimumFreeGiB * 1GB) { throw "The volume needs at least $MinimumFreeGiB GiB free." }

    foreach ($other in Get-SmbShare | Where-Object { -not $_.Special -and $_.Path -and $_.Name -ne $ShareName }) {
        $otherPath = [IO.Path]::GetFullPath($other.Path).TrimEnd('\')
        if ($otherPath -eq $container -or $otherPath.StartsWith("$container\", 'OrdinalIgnoreCase') -or
            $container.StartsWith("$otherPath\", 'OrdinalIgnoreCase')) {
            throw "Existing share '$($other.Name)' overlaps the qualification directory."
        }
    }

    Assert-NetworkScope
    if ($managedShare) {
        if (-not $localPublisher) { throw 'The existing kit share lacks its publisher. Roll back before recreating it.' }

        Assert-ShareAccess
    }

    if ($managedRule) { Assert-ActiveRule }
}

if ($Mode -eq 'Preflight') {
    [ordered]@{
        result = 'preflight-pass'; edition = $edition; build = $os.BuildNumber
        profile = [string]$profile.NetworkCategory; freeGiB = [math]::Floor($disk.FreeSpace / 1GB)
        localPath = $store; unc = $unc; publisherAccount = $publisherName
        publisherExists = [bool]$localPublisher; shareExists = [bool]$managedShare
        ruleExists = [bool]$managedRule; managedStateExists = [bool]$tag
    } | ConvertTo-Json
    return
}

if (-not $tag) {
    if ($Mode -eq 'Rollback') { Write-Output 'No kit configuration found.'; return }

    $null = [IO.Directory]::CreateDirectory($container, (New-DirectoryAcl))
    Assert-ContainerAcl
}

$lease = [IO.File]::Open((Join-Path $container 'host-setup.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    if (-not $tag) {
        $id = [guid]::NewGuid().ToString('N')
        $tag = "DHQA $id"
        $config = [ordered]@{
            Schema = 1; Id = $id; ShareName = $ShareName; Publisher = $Publisher
            HostAddress = $HostAddress; BuildAddress = $BuildAddress
        } | ConvertTo-Json
        $configFile = [IO.File]::Open($configPath, 'CreateNew', 'Write', 'None')
        try {
            $data = [Text.Encoding]::UTF8.GetBytes($config)
            $configFile.Write($data, 0, $data.Length)
            $configFile.Flush($true)
        } finally { $configFile.Dispose() }
    }

    Assert-OwnedObjects

    if ($Mode -eq 'Rollback') {
        if ($managedRule) { $managedRule | Remove-NetFirewallRule }

        if ($managedShare) { $managedShare | Remove-SmbShare -Force }

        if ($localPublisher) { Remove-LocalUser -SID $localPublisher.SID }

        if (Test-Path -LiteralPath $store) { Set-StoreAcl }

        Write-Output "Rollback complete. Local kit state and any payload remain at $container."
        return
    }

    if (-not $localPublisher) {
        $password = Read-Host 'Enter a new dedicated publisher password locally' -AsSecureString
        try { $localPublisher = New-LocalUser -Name $Publisher -Description $tag -Password $password }
        finally { $password.Dispose() }
    }

    if (-not @(Get-LocalGroupMember -SID $usersSid | Where-Object SID -eq $localPublisher.SID).Count) {
        Add-LocalGroupMember -SID $usersSid -Member $localPublisher.SID
    }

    if (-not (Test-Path -LiteralPath $store)) { $null = New-Item -Path $store -ItemType Directory }

    Set-StoreAcl -PublisherSid $localPublisher.SID

    if (-not $managedRule) {
        $ruleParameters = @{
            Name = $ruleName; DisplayName = $ruleName; Description = $tag; Direction = 'Inbound'
            Action = 'Allow'; Enabled = 'True'; Protocol = 'TCP'; Profile = 'Private'; LocalPort = $smbPort
            LocalAddress = $HostAddress; RemoteAddress = $BuildAddress; InterfaceAlias = $hostIp.InterfaceAlias
            EdgeTraversalPolicy = 'Block'
        }
        $null = New-NetFirewallRule @ruleParameters
    }

    Assert-ActiveRule
    try {
        if (-not $managedShare) {
            $shareParameters = @{
                Name = $ShareName; Path = $store; Description = $tag; FullAccess = $adminName
                ChangeAccess = $publisherName; EncryptData = $true; CachingMode = 'None'
            }
            $managedShare = New-SmbShare @shareParameters
        }

        Assert-ShareAccess
        Assert-NetworkScope
    } catch {
        if ($managedShare -and $managedShare.Description -eq $tag) { $managedShare | Remove-SmbShare -Force }

        throw
    }

    [ordered]@{
        result = 'host-ready'; edition = $edition; build = $os.BuildNumber
        unc = $unc; publisherAccount = $publisherName
    } | ConvertTo-Json
} finally { $lease.Dispose() }
