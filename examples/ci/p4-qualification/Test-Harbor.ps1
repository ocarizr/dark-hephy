#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $P4,
    [Parameter(Mandatory)][string] $SourceRoot,
    [Parameter(Mandatory)][string] $CiMainRoot,
    [Parameter(Mandatory)][string] $ArtistMainRoot,
    [Parameter(Mandatory)][string] $ArtistBinariesRoot,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string] $FirstZipHash,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{64}$')][string] $LatestZipHash,
    [ValidateRange(1024, 65535)][int] $Port = 16670
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if (!$env:P4TICKETS -or $FirstZipHash -eq $LatestZipHash) {
    throw 'Use a scoped P4TICKETS file and two distinct submitted ZIP digests.'
}

$env:P4CONFIG = 'p4config.harbor'
$endpoint = "127.0.0.1:$Port"
$sourcePath = '//Harbor/Main/HarborGame/HarborGame.uproject'
$assetPath = '//Harbor/Main/Qualification/TypemapProbe.uasset'
$zipPath = '//Harbor/Binaries/Editor.zip'

function Invoke-Check {
    param([string] $Root, [string[]] $Command, [switch] $Deny)
    Push-Location -LiteralPath $Root
    try {
        $messages = & $P4 -s -p $endpoint @Command
        $status = $LASTEXITCODE
        if ($Deny) {
            # P4 reports per-file protection failures as warnings with exit 0.
            if (!($messages -match '^(warning|error): .*\b(permission|protections)\b')) {
                throw "Expected a protection denial for $($Command -join ' ')."
            }

            $opened = & $P4 -s -p $endpoint opened $Command[-1]
            if ($LASTEXITCODE -ne 0 -or !($opened -match 'not opened on this client')) {
                throw 'The denied file did not pass the unchanged-open-state check.'
            }
        } elseif ($status -ne 0) {
            throw "P4 check failed: $($Command -join ' ') `n $messages"
        }

        $messages
    } finally {
        Pop-Location
    }
}

function Assert-Hash {
    param([string] $Path, [string] $Expected)
    $digest = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    if ($digest -ne $Expected) {
        throw "SHA-256 mismatch for $Path."
    }
}

foreach ($root in $CiMainRoot, $ArtistMainRoot) {
    $null = Invoke-Check $root @('login', '-s')
    $null = Invoke-Check $root @('sync', '//Harbor/Main/...')
    $null = Invoke-Check $root @('edit', $sourcePath) -Deny
}

$null = Invoke-Check $ArtistBinariesRoot @('login', '-s')
$null = Invoke-Check $ArtistBinariesRoot @('sync', "$zipPath#1")
Assert-Hash (Join-Path $ArtistBinariesRoot 'Editor.zip') $FirstZipHash
$null = Invoke-Check $ArtistBinariesRoot @('sync', "$zipPath#head")
Assert-Hash (Join-Path $ArtistBinariesRoot 'Editor.zip') $LatestZipHash
$null = Invoke-Check $ArtistBinariesRoot @('edit', $zipPath) -Deny

$relativeAsset = 'Qualification\TypemapProbe.uasset'
$assetHash = (Get-FileHash -LiteralPath (Join-Path $SourceRoot $relativeAsset) -Algorithm SHA256).Hash
Assert-Hash (Join-Path $CiMainRoot $relativeAsset) $assetHash
Assert-Hash (Join-Path $ArtistMainRoot $relativeAsset) $assetHash
$type = Invoke-Check $ArtistMainRoot @('-ztag', 'fstat', '-T', 'headType', $assetPath)
if (!($type -match 'headType binary\+l')) {
    throw 'The UE typemap did not apply exclusive binary locking.'
}

# Compare each fixture file across the two clean read clients and against the
# source workspace. Compare text with normalized line endings on Windows.
$relativeProject = 'HarborGame'
$sourceProject = Join-Path $SourceRoot $relativeProject
$hashes = [ordered]@{}
foreach ($file in (Get-ChildItem -LiteralPath $sourceProject -Recurse -File)) {
    $relative = $file.FullName.Substring($sourceProject.Length + 1)
    $contents = [IO.File]::ReadAllText($file.FullName).Replace("`r`n", "`n")
    foreach ($root in $CiMainRoot, $ArtistMainRoot) {
        $actual = Join-Path (Join-Path $root $relativeProject) $relative
        if ([IO.File]::ReadAllText($actual).Replace("`r`n", "`n") -cne $contents) {
            throw "Fixture content mismatch for $relative."
        }
    }

    $synced = Join-Path (Join-Path $ArtistMainRoot $relativeProject) $relative
    $hashes[$relative.Replace('\', '/')] = (Get-FileHash -LiteralPath $synced -Algorithm SHA256).Hash
}

[pscustomobject]@{
    sourceFileHashes = $hashes
    typemapProbeSha256 = $assetHash
    firstZipSha256 = $FirstZipHash
    latestZipSha256 = $LatestZipHash
    denied = @('CI edit Main', 'artist edit Main', 'artist edit Binaries')
}
