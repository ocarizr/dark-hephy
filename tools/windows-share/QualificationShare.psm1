Set-StrictMode -Version Latest

function Test-SharedLan {
    param([ipaddress]$HostIp, [ipaddress]$ClientIp, [int]$PrefixLength)
    if ($PrefixLength -lt 1 -or $PrefixLength -gt 31 -or $HostIp.Equals($ClientIp)) { return $false }

    $networkMask = [uint32]::MaxValue -shl (32 - $PrefixLength)
    $hostNumber = [uint32]0
    $clientNumber = [uint32]0
    foreach ($ip in @($HostIp, $ClientIp)) {
        if ($ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork) { return $false }

        $bytes = $ip.GetAddressBytes()
        if ($bytes[0] -ne 10 -and
            ($bytes[0] -ne 172 -or $bytes[1] -lt 16 -or $bytes[1] -gt 31) -and
            ($bytes[0] -ne 192 -or $bytes[1] -ne 168)) { return $false }

        [array]::Reverse($bytes)
        if ($ip.Equals($HostIp)) { $hostNumber = [BitConverter]::ToUInt32($bytes, 0) }
        else { $clientNumber = [BitConverter]::ToUInt32($bytes, 0) }
    }

    $network = $hostNumber -band $networkMask
    $broadcast = $network -bor (-bnot $networkMask)
    return (($clientNumber -band $networkMask) -eq $network -and ($PrefixLength -eq 31 -or
        ($clientNumber -ne $network -and $clientNumber -ne $broadcast)))
}

function Test-TcpPort {
    param([string[]]$Values, [int]$Port)
    foreach ($value in $Values) {
        if ($value -in @('Any', "$Port")) { return $true }

        if ($value -match '^(\d+)-(\d+)$' -and $Port -ge [int]$Matches[1] -and
            $Port -le [int]$Matches[2]) { return $true }
    }

    return $false
}

function New-SmokeId { [guid]::NewGuid().ToString('N') }

function Get-ProbeHash {
    param([string]$Path)
    $stream = [IO.File]::OpenRead($Path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
    finally { $sha.Dispose(); $stream.Dispose() }
}

function Invoke-QualificationFileProbe {
    [CmdletBinding()]
    param([Parameter(Mandatory)][string]$Root)

    $ErrorActionPreference = 'Stop'
    $scratch = Join-Path $Root ".darkhephy-smoke-$(New-SmokeId)"
    $checks = [Collections.Generic.List[string]]::new()
    $stage = 'create scratch'
    $owned = $false
    try {
        # New-Item without Force rejects an existing leaf. Only clean up after it succeeds.
        $null = New-Item -Path $scratch -ItemType Directory
        $owned = $true
        $source = Join-Path $scratch 'source.bin'
        $target = Join-Path $scratch 'target.bin'
        $pending = Join-Path $scratch 'pending'
        $committed = Join-Path $scratch 'committed'
        $stage = 'write, flush and read back SHA-256'
        $bytes = [Text.Encoding]::UTF8.GetBytes('dark-hephy SMB qualification scratch')
        $stream = [IO.File]::Open($source, 'CreateNew', 'ReadWrite', 'ReadWrite')
        try {
            $stream.Write($bytes, 0, $bytes.Length)
            $stream.Flush($true)
        } finally { $stream.Dispose() }

        $sha = [Security.Cryptography.SHA256]::Create()
        try { $wanted = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '') }
        finally { $sha.Dispose() }

        if ((Get-ProbeHash $source) -ne $wanted) {
            throw 'Read-back hash differs.'
        }

        $checks.Add('hash')

        $stage = 'exclusive byte-range lock through separate handles'
        $first = [IO.File]::Open($source, 'Open', 'ReadWrite', 'ReadWrite')
        try {
            $second = [IO.File]::Open($source, 'Open', 'ReadWrite', 'ReadWrite')
            try {
                $first.Lock(0, 1)
                $blocked = $false
                try { $second.Lock(0, 1) }
                catch [IO.IOException] {
                    if (($_.Exception.HResult -band 65535) -ne 33) { throw }

                    $blocked = $true
                }

                if (-not $blocked) { throw 'A second handle acquired the overlapping lock.' }

                $first.Unlock(0, 1)
                $second.Lock(0, 1)
                $second.Unlock(0, 1)
            } finally { $second.Dispose() }
        } finally { $first.Dispose() }

        $checks.Add('byte-range-lock')

        $stage = 'same-share directory rename and collision'
        $null = New-Item -Path $pending -ItemType Directory
        [IO.Directory]::Move($pending, $committed)
        $checks.Add('directory-rename')
        $null = New-Item -Path $pending -ItemType Directory
        $blocked = $false
        try { [IO.Directory]::Move($pending, $committed) }
        catch [IO.IOException] {
            if (($_.Exception.HResult -band 65535) -notin @(80, 183)) { throw }

            $blocked = $true
        }

        if (-not $blocked -or -not [IO.Directory]::Exists($pending) -or
            -not [IO.Directory]::Exists($committed)) { throw 'Directory rename did not preserve both paths.' }

        $checks.Add('rename-collision')

        $stage = 'same-share file replacement'
        [IO.File]::WriteAllText($target, 'previous contents')
        [IO.File]::Replace($source, $target, [NullString]::Value)
        if ([IO.File]::Exists($source) -or (Get-ProbeHash $target) -ne $wanted) {
            throw 'File replacement did not preserve the expected contents.'
        }

        $checks.Add('replace')
    } catch {
        # Include the stage. The public client script reports only the stage and native error code.
        $_.Exception.Data['QualificationStage'] = $stage
        throw
    } finally {
        if ($owned) {
            try {
                $item = Get-Item -LiteralPath $scratch -Force
                if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                    throw 'Scratch directory is a reparse point.'
                }

                foreach ($leaf in @($source, $target)) { [IO.File]::Delete($leaf) }

                foreach ($leaf in @($pending, $committed)) {
                    if ([IO.Directory]::Exists($leaf)) { [IO.Directory]::Delete($leaf, $false) }
                }

                [IO.Directory]::Delete($scratch, $false)
            } catch {
                $_.Exception.Data['QualificationStage'] = 'cleanup'
                # Local-only diagnostic so the operator can inspect leftovers.
                Write-Warning "Inspect this run's scratch locally: $scratch"
                throw
            }
        }
    }

    $checks.Add('cleanup')
    return $checks.ToArray()
}

Export-ModuleMember -Function Test-SharedLan, Test-TcpPort, Invoke-QualificationFileProbe
