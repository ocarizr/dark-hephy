#Requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Doctor', 'Plan', 'Machine', 'Worker')][string] $Phase,
    [Parameter(Mandatory)][string] $DarkHephy,
    [Parameter(Mandatory)][string] $Definition,
    [Parameter(Mandatory)][string] $Engine,
    [Parameter(Mandatory)][string] $Profile,
    [Parameter(Mandatory)][string] $Pipeline,
    [Parameter(Mandatory)][string] $Configuration,
    [string] $OutputDirectory
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
$administrator = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (($Phase -eq 'Machine' -and !$administrator) -or ($Phase -eq 'Worker' -and $administrator)) {
    throw 'Run Machine with an elevated administrator token and Worker with a standard token.'
}

foreach ($path in @($DarkHephy, $Definition, $Engine, $Profile)) {
    if (![IO.Path]::IsPathFullyQualified($path)) {
        throw "Use an absolute path for each shared job input: $path"
    }
}

$common = @($Pipeline, '--file', $Definition, '--engine', $Engine,
            '--input', "configuration=$Configuration")
$env:DARKHEPHY_PROFILE = $Profile
switch ($Phase) {
    'Doctor' { & $DarkHephy doctor @common --json }
    'Plan' { & $DarkHephy plan @common --json }
    'Machine' { & $DarkHephy run @common --managed-setup-only }
    'Worker' {
        if (!$OutputDirectory -or ![IO.Path]::IsPathFullyQualified($OutputDirectory)) {
            throw 'Worker requires a new absolute output directory.'
        }

        & $DarkHephy run @common --out $OutputDirectory
    }
}

exit $LASTEXITCODE
