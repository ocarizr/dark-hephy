"""Exercise the portable kit with local fixtures, without configuring SMB."""

from pathlib import Path
import shutil
import subprocess

import pytest


KIT = Path(__file__).resolve().parents[2] / "tools" / "windows-share"
POWERSHELL = shutil.which("powershell.exe")
pytestmark = pytest.mark.skipif(
    not POWERSHELL, reason="requires Windows PowerShell 5.1"
)


def run_powershell(command):
    result = subprocess.run(
        [POWERSHELL, "-NoProfile", "-NonInteractive", "-Command", command],
        stdin=subprocess.DEVNULL,
        capture_output=True,
        text=True,
        timeout=30,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout


def ps_literal(path):
    return "'" + str(path).replace("'", "''") + "'"


def test_scripts_parse_in_windows_powershell():
    run_powershell(
        f"$ErrorActionPreference = 'Stop'; Get-ChildItem -LiteralPath {ps_literal(KIT)} "
        "| Where-Object Extension -in '.ps1', '.psm1' | ForEach-Object { "
        "$tokens = $null; $errors = $null; "
        "[void][Management.Automation.Language.Parser]::ParseFile("
        "$_.FullName, [ref]$tokens, [ref]$errors); "
        "if ($errors) { throw ($errors | Out-String) } }"
    )


def test_probe_local_semantics_and_preserves_unrelated_data(tmp_path):
    existing = tmp_path / "keep.txt"
    existing.write_text("existing data", encoding="utf-8")
    result = run_powershell(
        "$ErrorActionPreference = 'Stop'; "
        f"Import-Module {ps_literal(KIT / 'QualificationShare.psm1')}; "
        f"Invoke-QualificationFileProbe -Root {ps_literal(tmp_path)} | ConvertTo-Json"
    )
    for outcome in (
        "hash",
        "byte-range-lock",
        "directory-rename",
        "rename-collision",
        "replace",
        "cleanup",
    ):
        assert f'"{outcome}"' in result

    assert list(tmp_path.iterdir()) == [existing]
    assert existing.read_text(encoding="utf-8") == "existing data"


def test_probe_refuses_preexisting_scratch(tmp_path):
    scratch = tmp_path / ".darkhephy-smoke-00000000000000000000000000000000"
    scratch.mkdir()
    existing = scratch / "source.bin"
    existing.write_bytes(b"existing")
    run_powershell(
        "$ErrorActionPreference = 'Stop'; "
        f"$module = Import-Module {ps_literal(KIT / 'QualificationShare.psm1')} -PassThru; "
        "& $module { function script:New-SmokeId { '00000000000000000000000000000000' } }; "
        f"try {{ Invoke-QualificationFileProbe -Root {ps_literal(tmp_path)}; throw 'unexpected success' }} "
        "catch { if ($_.Exception.Message -notmatch 'already exists') { throw }; exit 0 }"
    )
    assert existing.read_bytes() == b"existing"


def test_ipv4_scope_and_firewall_port_matching():
    run_powershell(
        "$ErrorActionPreference = 'Stop'; "
        f"$module = Import-Module {ps_literal(KIT / 'QualificationShare.psm1')} -PassThru; "
        "& $module { "
        "if (-not (Test-SharedLan '192.168.1.10' '192.168.1.24' 24)) { throw 'same subnet' }; "
        "if (Test-SharedLan '192.168.1.10' '192.168.2.24' 24) { throw 'other subnet' }; "
        "if (Test-SharedLan '203.0.113.10' '203.0.113.24' 24) { throw 'public subnet' }; "
        "if (Test-SharedLan '192.168.1.10' '192.168.1.10' 24) { throw 'same host' }; "
        "if (Test-SharedLan '192.168.1.10' '192.168.1.255' 24) { throw 'broadcast' }; "
        "if (-not (Test-TcpPort @('443', '440-450') 445)) { throw 'port range' }; "
        "if (Test-TcpPort @('443', '446-450') 445) { throw 'different port' } }"
    )


@pytest.mark.parametrize(
    "remote, category, enabled, inbound, inbound_rules, local_rules, expected, package",
    [
        (
            "192.168.1.20",
            "Private",
            "True",
            "Block",
            "True",
            "True",
            "preflight-pass",
            "Any",
        ),
        (
            "Any",
            "Private",
            "True",
            "Block",
            "True",
            "True",
            "can exceed the requested scope",
            "Any",
        ),
        (
            "Any",
            "Public",
            "True",
            "Block",
            "True",
            "True",
            "interface index 1 with network category 'Public'",
            "Any",
        ),
        (
            "Any",
            "Private",
            "False",
            "Block",
            "True",
            "True",
            "Private (Enabled=False, DefaultInboundAction=Block)",
            "Any",
        ),
        (
            "Any",
            "Private",
            "True",
            "Allow",
            "True",
            "True",
            "Private (Enabled=True, DefaultInboundAction=Allow)",
            "Any",
        ),
        (
            "Any",
            "Private",
            "True",
            "Block",
            "True",
            "False",
            "AllowLocalFirewallRules=False",
            "Any",
        ),
        (
            "Any",
            "Private",
            "True",
            "Block",
            "False",
            "True",
            "AllowInboundRules=False",
            "Any",
        ),
        (
            "Any",
            "Private",
            "True",
            "Block",
            "True",
            "True",
            "preflight-pass",
            "S-1-15-2-4292807980-2381230043-3108820062-1451069988-2614848061-670482394-695399705",
        ),
    ],
)
def test_host_preflight_with_mocked_network(
    remote, category, enabled, inbound, inbound_rules, local_rules, expected, package
):
    script = ps_literal(KIT / "Set-QualificationShare.ps1")
    module = ps_literal(KIT / "QualificationShare.psm1")
    result = run_powershell(
        "$ErrorActionPreference = 'Stop'; "
        "function Get-CimInstance { param($Name, $Filter) "
        "if ($Name -eq 'Win32_OperatingSystem') { @{ ProductType=1; BuildNumber='26100' } } "
        "else { @{ DriveType=3; FileSystem='NTFS'; FreeSpace=30GB } } }; "
        "function Get-ItemProperty { @{ EditionID='Professional' } }; "
        "function Test-Path { $false }; function Get-LocalUser {}; function Get-SmbShare {}; "
        "function Get-NetFirewallRule { param($PolicyStore, $Enabled, $Direction, $Action) "
        "if ($PolicyStore -eq 'ActiveStore') { [pscustomobject]@{ Name='fixture'; DisplayName='Test rule'; Profile='Private' } } }; "
        "function Get-NetFirewallPortFilter { @{ Protocol='TCP'; LocalPort='445' } }; "
        f"function Get-NetFirewallApplicationFilter {{ @{{ Program='Any'; Package='{package}' }} }}; "
        "function Get-NetFirewallServiceFilter { @{ Service='LanmanServer' } }; "
        f"function Get-NetFirewallAddressFilter {{ @{{ RemoteAddress='{remote}' }} }}; "
        "function Get-NetIPAddress { @{ AddressState='Preferred'; PrefixLength=24; InterfaceIndex=1 } }; "
        f"function Get-NetConnectionProfile {{ @{{ NetworkCategory='{category}' }} }}; "
        "function Get-NetFirewallProfile { [pscustomobject]@{ Name='Private'; "
        f"Enabled='{enabled}'; DefaultInboundAction='{inbound}'; "
        f"AllowInboundRules='{inbound_rules}'; AllowLocalFirewallRules='{local_rules}' }} }}; "
        "function Get-Service { @{ Status='Running' } }; "
        "function Get-SmbServerConfiguration { @{ EnableSMB1Protocol=$false; EnableSMB2Protocol=$true } }; "
        f"Import-Module {module}; "
        f"$source = [IO.File]::ReadAllText({script}) -replace '(?m)^(#Requires |Import-Module ).*$', ''; "
        "try { & ([scriptblock]::Create($source)) -Mode Preflight -HostAddress 192.168.1.50 "
        "-BuildAddress 192.168.1.20 } catch { "
        "Write-Output $_.Exception.Message }; exit 0"
    )
    assert expected in result
