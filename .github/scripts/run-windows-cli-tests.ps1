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
        & $settings.Python -m pytest python > "$Scratch/pytest.log" 2>&1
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
$task = $null
try {
    $user = New-LocalUser -Name $name -Password (ConvertTo-SecureString $password -AsPlainText -Force)
    $account = "$env:COMPUTERNAME\$name"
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
    $action = New-ScheduledTaskAction -Execute (Join-Path $PSHOME 'pwsh.exe') -Argument $arguments
    $task = Register-ScheduledTask -TaskName $name -Action $action -User $account -Password $password -RunLevel Limited
    Start-ScheduledTask -InputObject $task

    $deadline = (Get-Date).AddMinutes(10)
    while (!(Test-Path -LiteralPath "$scratch/exit.txt")) {
        if ((Get-Date) -ge $deadline) {
            Get-ScheduledTaskInfo -TaskName $name | Out-Host
            throw 'The standard Windows worker did not report a test result.'
        }

        Start-Sleep -Seconds 2
    }

    Get-Content -LiteralPath "$scratch/pytest.log"
    $result = [int](Get-Content -LiteralPath "$scratch/exit.txt" -Raw)
} finally {
    if ($task) {
        Stop-ScheduledTask -InputObject $task -ErrorAction SilentlyContinue
        Unregister-ScheduledTask -InputObject $task -Confirm:$false
    }

    if ($user) {
        icacls.exe $workspace /remove:g $sid /q
        Remove-LocalUser -InputObject $user
    }
}

exit $result
