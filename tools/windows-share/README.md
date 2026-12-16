# Windows 11 qualification share kit

Use the spare Windows 11 PC as an encrypted SMB store for disposable artifacts. Both PCs need distinct IPv4 addresses on the same trusted private subnet. Keep TCP 445 and optional TCP 22 off internet-facing interfaces and router port forwards. The kit gives a standard local account access to its store and adds a TCP 445 rule scoped to the host IP, LAN interface, Private profile and build PC IP. [Microsoft SMB traffic guidance](https://learn.microsoft.com/windows-server/storage/file-server/secure-smb-traffic)

## 1. Both PCs

Use 64-bit Windows PowerShell. Verify the downloaded ZIP against its SHA-256 before transferring it. Run from the folder containing the ZIP on each PC.

~~~powershell
Get-FileHash .\dark-hephy-windows-share-kit.zip -Algorithm SHA256
Expand-Archive .\dark-hephy-windows-share-kit.zip -DestinationPath .\DarkHephyShareKit
Set-Location .\DarkHephyShareKit
~~~

If Windows marks the files as downloaded and local policy permits scripts, unblock only the verified kit scripts in the extracted folder:

~~~powershell
Get-ChildItem -File -Path *.ps1,*.psm1 | Unblock-File
~~~

## 2. Share host, elevated Windows PowerShell

Run `ipconfig` on both PCs and substitute the LAN IPv4 addresses. The default storage requirement is 20 GiB free. Choose a fixed NTFS volume with `Drive`, and raise `MinimumFreeGiB` if the planned workload needs more. Set `ShareName` and `Publisher` to unused names if the defaults collide.

~~~powershell
$settings = @{ HostAddress='192.168.1.50'; BuildAddress='192.168.1.20'; Drive='C' }
.\Set-QualificationShare.ps1 -Mode Preflight @settings
~~~

After `preflight-pass`, run:

~~~powershell
.\Set-QualificationShare.ps1 -Mode Setup @settings
~~~

Enter a new publisher password at the secure local prompt. Save it in your password manager if needed. Setup prints the exact `unc` and `publisherAccount` for the build PC. The read-only preflight checks edition/build, LAN and SMB policy, storage, identities and conflicts.

If preflight reports a Public profile, verify that the host IP belongs to your trusted LAN. On a personal host you administer, change only that connection to Private in Windows Settings under **Network & internet**, then rerun preflight. Leave guest, shared and managed networks under their existing policy. For a firewall settings error, inspect the named profiles with the read-only command below. Review managed policy with its owner.

~~~powershell
Get-NetFirewallProfile -PolicyStore ActiveStore |
    Format-Table Name, Enabled, DefaultInboundAction, AllowInboundRules, AllowLocalFirewallRules
~~~

An existing TCP 445 allow rule that may exceed the scope blocks setup. Review the named rule with its owner or choose a host with compatible firewall policy. The kit leaves unrelated rules and services alone. Existing block rules or managed policy can still prevent connectivity. The kit checks again after creating a share and withdraws its share if that check fails. [Windows Firewall rule scope](https://learn.microsoft.com/powershell/module/netsecurity/new-netfirewallrule)

Repeat setup with the same settings to reuse verified kit objects without resetting the password. After a normal interruption, rerun with the same settings. If state is missing or unreadable, inspect the reported directory locally before choosing a new unused share and publisher name. To change IPs, first roll back using the original arguments, then use a new share name. Consider DHCP reservations on the trusted LAN if addresses often change.

## 3. Build PC, regular Windows PowerShell

Use the Windows logon/session that will run qualification. Substitute the host's exact values. The asterisk prompts for the password locally. Run the test after `net use` succeeds.

~~~powershell
$unc = '\\192.168.1.50\darkhephy-qa'
$publisher = 'QUALHOST\dh-qa-publisher'
net.exe use $unc '*' "/user:$publisher" /persistent:no
.\Test-QualificationShare.ps1 -Unc $unc -PublisherAccount $publisher
~~~

Return the smoke-test JSON, including UNC, dialect and checks. If `net use` fails first, return its Windows system error number. Keep passwords, keys and credential dialog contents local. The test checks the encrypted SMB 3 connection, flushes and hashes scratch data, contests an exclusive byte-range lock through two handles, checks same-share directory rename and collision behavior, replaces a file and cleans up the scratch. [SMB connection metadata](https://learn.microsoft.com/powershell/module/smbshare/get-smbconnection)

- For reachability, use `Test-NetConnection 192.168.1.50 -Port 445` with the host IP. Check the host Private profile, the build PC's source IPv4 and guest Wi-Fi isolation.
- For error 1219, review your connections with `net.exe use`. Close your own conflicting connections after checking dependencies, or use a separate Windows logon.
- For access denied, check the publisher identity and credential. An IPv4 UNC with a workgroup account can be blocked by organization NTLM policy. Use a baseline approved for this authentication. [Microsoft SMB access diagnostics](https://learn.microsoft.com/troubleshoot/windows-client/networking/access-denied-access-smb-file-share)
- After a cleanup failure or interruption, inspect the exact scratch locally before removing it. A rerun uses new scratch.

For access across sessions, you can instead use **Control Panel > Credential Manager > Windows Credentials > Add a Windows credential** under the build logon. Use the reported host IPv4 and publisher account, enter the password locally and reconnect. Remove only that entry when finished.

## 4. Disconnect and roll back

On the build PC, close publisher processes and disconnect the qualification connection:

~~~powershell
net.exe use $unc /delete
~~~

On the host, run in elevated Windows PowerShell using the original settings:

~~~powershell
.\Set-QualificationShare.ps1 -Mode Rollback @settings
~~~

Rollback removes the kit-owned rule, share and account, then restores the store root ACL to Administrators and SYSTEM. It retains local payload and state for review. Review the exact directory printed by rollback before deleting it in Explorer. Archive retained payload before reusing a rolled-back store. Its files may retain the old account's SID.

## Later qualification

Use this UNC from the authenticated build logon for the repository's mounted provider tests. The smoke test observes file behavior from one client session. The product cases still need strict Unreal staging, provider replay, interruption and recovery, and archive checks where applicable. Strict `archive = zip` exports currently write and verify a local archive independently of directory publication. [Directory provider and ZIP qualification](https://github.com/ocarizr/dark-hephy/blob/main/docs/providers.md)

The spare PC can serve SMB or be separately prepared for real-hardware benchmark and second-client testing. Use a disposable VM or reimageable worker for cold provisioning, unattended elevation, clean baselines and OS interruption/restart tests. Use disposable storage for destructive storage-loss tests. Optional [SSH](SSH.md) is independent of SMB.
