#Requires -Version 7.3
param(
    [switch] $AsWorker,
    [string] $Scratch
)

$ErrorActionPreference = 'Stop'
if ($AsWorker) {
    try {
        $principal = [Security.Principal.WindowsPrincipal]::new(
            [Security.Principal.WindowsIdentity]::GetCurrent())
        if ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
            throw 'The CLI contracts must run as a standard Windows worker.'
        }

        $settings = Get-Content -LiteralPath "$Scratch/settings.json" -Raw | ConvertFrom-Json
        $env:PATH = $settings.Path
        $env:DARKHEPHY_BINARY = $settings.Binary
        $env:TEMP = $Scratch
        $env:TMP = $Scratch
        $env:GIT_CONFIG_COUNT = '1'
        $env:GIT_CONFIG_KEY_0 = 'safe.directory'
        $env:GIT_CONFIG_VALUE_0 = $settings.Workspace
        Set-Location -LiteralPath $settings.Workspace
        & $settings.Python -m pytest python -m 'not windows_native_build' -rs > "$Scratch/pytest.log" 2>&1
        $result = $LASTEXITCODE
    } catch {
        $_ | Out-String | Add-Content -LiteralPath "$Scratch/pytest.log"
        $result = 1
    }

    $result | Set-Content -LiteralPath "$Scratch/exit.tmp" -Encoding ascii
    Move-Item -LiteralPath "$Scratch/exit.tmp" -Destination "$Scratch/exit.txt"
    exit $result
}

if (!$IsWindows -or $env:GITHUB_ACTIONS -ne 'true' -or !$env:RUNNER_TEMP -or !$env:GITHUB_WORKSPACE) {
    throw 'This entry point requires a disposable Windows GitHub Actions runner.'
}

$name = 'dh' + [guid]::NewGuid().ToString('N').Substring(0, 12)
$password = [guid]::NewGuid().ToString('N') + 'aA1!'
$workspace = (Resolve-Path -LiteralPath $env:GITHUB_WORKSPACE).ProviderPath
$scratch = (New-Item -ItemType Directory -Path (Join-Path $env:RUNNER_TEMP $name)).FullName
$user = $null
try {
    $user = New-LocalUser -Name $name -Password (ConvertTo-SecureString $password -AsPlainText -Force)
    $account = "$env:COMPUTERNAME\$name"
    $users = 'S-1-5-32-545'
    if (!(Get-LocalGroupMember -SID $users | Where-Object SID -eq $user.SID)) {
        Add-LocalGroupMember -SID $users -Member $account
    }

    $sid = "*$($user.SID)"
    foreach ($path in @($workspace, $scratch)) {
        icacls.exe $path /grant "$($sid):(OI)(CI)M" /q
        if ($LASTEXITCODE) {
            throw 'Could not grant the standard worker access to its test files.'
        }
    }

    @{
        Workspace = $workspace
        Python = (Get-Command python -CommandType Application | Select-Object -First 1).Source
        Binary = (Resolve-Path -LiteralPath $env:DARKHEPHY_BINARY).ProviderPath
        Path = $env:PATH
    } | ConvertTo-Json | Set-Content -LiteralPath "$scratch/settings.json" -Encoding utf8NoBOM
    $arguments = '-NoLogo -NoProfile -File "{0}" -AsWorker -Scratch "{1}"' -f $PSCommandPath, $scratch
    $credential = [pscredential]::new($account, (ConvertTo-SecureString $password -AsPlainText -Force))
    $launch = @{
        FilePath = Join-Path $PSHOME 'pwsh.exe'
        ArgumentList = $arguments
        Credential = $credential
        WorkingDirectory = $workspace
        LoadUserProfile = $true
        WindowStyle = 'Hidden'
        RedirectStandardOutput = "$scratch/session.stdout.log"
        RedirectStandardError = "$scratch/session.stderr.log"
        PassThru = $true
    }
    $process = Start-Process @launch
    if (!$process.WaitForExit(600000)) {
        Stop-Process -Id $process.Id -Force
        throw 'The standard Windows worker exceeded the ten-minute test timeout.'
    }

    if (!(Test-Path -LiteralPath "$scratch/exit.txt")) {
        Get-Content -LiteralPath "$scratch/session.stdout.log", "$scratch/session.stderr.log"
        throw ('The standard Windows worker exited without a test result. Process status {0}.' -f $process.ExitCode)
    }

    Get-Content -LiteralPath "$scratch/pytest.log"
    $result = [int](Get-Content -LiteralPath "$scratch/exit.txt" -Raw)
} finally {
    if ($user) {
        icacls.exe $workspace /remove:g $sid /q
        Remove-LocalUser -InputObject $user
    }
}

exit $result
