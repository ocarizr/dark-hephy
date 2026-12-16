# Optional OpenSSH for future commands

Use this procedure only if you choose to allow remote commands from the original build PC. It assumes a fresh Windows OpenSSH Server on the same trusted LAN. If an SSH server or configuration already exists, have its owner review any changes. Keep port 22 off internet-facing interfaces and router port forwards. Use a different standard account from the SMB publisher.

1. On the build PC, open regular Windows PowerShell. Generate a dedicated key with a passphrase at the prompt. Choose an unused filename and decline any overwrite. Copy only its `.pub` file to the share host by a trusted local transfer.

   ~~~powershell
   $key = Join-Path $env:USERPROFILE '.ssh\darkhephy-qualification'
   New-Item -ItemType Directory -Force (Split-Path $key) | Out-Null
   ssh-keygen.exe -t ed25519 -f $key
   ~~~

2. At the host console, use elevated Windows PowerShell to create a dedicated local standard account `dh-qa-ssh` with a secure local password prompt. Sign in locally as that account once, create `%USERPROFILE%\.ssh`, then copy the transferred public key to `%USERPROFILE%\.ssh\authorized_keys`. Verify folder and file access in Windows Security Properties. Keep access to that account, SYSTEM and local Administrators. Use the standard user's profile key file. [Microsoft OpenSSH key management](https://learn.microsoft.com/windows-server/administration/openssh/openssh_keymanagement)

   ~~~powershell
   $name = 'dh-qa-ssh'
   $password = Read-Host 'New SSH account password' -AsSecureString
   try { $account = New-LocalUser -Name $name -Password $password }
   finally { $password.Dispose() }
   Add-LocalGroupMember -SID 'S-1-5-32-545' -Member $account.SID
   ~~~

3. Back in elevated Windows PowerShell on the host, confirm OpenSSH Server is absent and `%ProgramData%\ssh\sshd_config` does not exist. Install the built-in capability. Keep the service stopped until access is configured. Disable the installer-created built-in rule before starting the service. Inspect the active firewall for allowances for `sshd.exe` or TCP 22. Resolve independently managed broad rules with their owner before continuing. [Microsoft OpenSSH installation](https://learn.microsoft.com/windows-server/administration/openssh/openssh_install_firstuse?pivots=windows-11)

   ~~~powershell
   Get-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0'
   Test-Path "$env:ProgramData\ssh\sshd_config"
   Add-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0'
   Get-NetFirewallRule -Name OpenSSH-Server-In-TCP | Disable-NetFirewallRule
   Set-Service sshd -StartupType Manual
   ~~~

4. Using an elevated editor, create `%ProgramData%\ssh\sshd_config` as plain text. Use these settings with the build PC's real IPv4. Start locally with `ListenAddress 127.0.0.1` to generate host keys, then stop the service. Edit `ListenAddress` to the host LAN IPv4. Validate before starting again. [Microsoft OpenSSH server configuration](https://learn.microsoft.com/windows-server/administration/openssh/openssh-server-configuration)

   ~~~text
   Port 22
   ListenAddress 127.0.0.1
   AllowUsers dh-qa-ssh@192.168.1.20
   PubkeyAuthentication yes
   PasswordAuthentication no
   AuthenticationMethods publickey
   AuthorizedKeysFile .ssh/authorized_keys
   DisableForwarding yes
   ~~~

   ~~~powershell
   Start-Service sshd
   Stop-Service sshd
   # Edit ListenAddress locally before validating.
   & "$env:SystemRoot\System32\OpenSSH\sshd.exe" -t
   if ($LASTEXITCODE -ne 0) { throw 'Fix the SSH configuration before continuing.' }
   ~~~

5. On the host, add the single-IPv4 rule on the Private LAN and start the service. Substitute the host and build IPv4 addresses. Keep the service Manual and stop it after each authorized use. Copy `%ProgramData%\ssh\ssh_host_ed25519_key.pub` directly from the physical host to the build PC by trusted local transfer.

   ~~~powershell
   $sshRule = @{
       Name='DarkHephyQualification-SSH'; DisplayName='Dark Hephy qualification SSH'
       Direction='Inbound'; Action='Allow'; Profile='Private'; Protocol='TCP'; LocalPort=22
       LocalAddress='192.168.1.50'; RemoteAddress='192.168.1.20'; EdgeTraversalPolicy='Block'
       Program="$env:SystemRoot\System32\OpenSSH\sshd.exe"
   }
   New-NetFirewallRule @sshRule
   Start-Service sshd
   ~~~

6. On the build PC, from the directory with the transferred host public key, pin it to a fresh dedicated known-hosts file. Check its fingerprint on both consoles with `ssh-keygen.exe -lf .\ssh_host_ed25519_key.pub` (use the full host-side path there). Connect with strict verification. A changed host key requires fresh physical verification. The command below reports the non-admin login identity. It does not provision the host.

   ~~~powershell
   $hostIp = '192.168.1.50'
   $known = Join-Path $env:USERPROFILE '.ssh\darkhephy-qualification-known-hosts'
   if (Test-Path $known) { throw 'Use the existing verified pin or choose a fresh file.' }
   $hostKey = (Get-Content .\ssh_host_ed25519_key.pub -Raw).Trim()
   "$hostIp $hostKey" | Set-Content -LiteralPath $known -Encoding ascii
   ssh.exe -o StrictHostKeyChecking=yes -o "UserKnownHostsFile=$known" -o IdentitiesOnly=yes -i $key "dh-qa-ssh@$hostIp" whoami
   ~~~

7. To roll back this fresh installation, on the host stop `sshd`, remove only the kit SSH firewall rule, remove the dedicated SSH account and uninstall the capability if it was installed for this procedure. Archive or remove only the new configuration, public-key authorization and host-key files you verified belong to this installation. On the original PC remove the dedicated known-hosts file and retire the dedicated key pair when finished. Keep the private key and its passphrase on the original PC.

   ~~~powershell
   Stop-Service sshd
   Remove-NetFirewallRule -Name 'DarkHephyQualification-SSH'
   Remove-LocalUser -Name 'dh-qa-ssh'
   Remove-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0'
   ~~~
