# Secret stores and approved consumers

A format 2 definition names a secret store and declares the input required by a consuming step. A store can supply several independently granted inputs. A workflow can consume each declared input once. Artifact stores use a separate namespace, so `store release_keys` and `secret_store release_keys` can coexist. The project owns the aliases. The operator owns the provider identity, remote secret, pinned version and consumer executable.

The [two-provider example](../examples/secret-stores/Build.dh) defines separate workflows for Azure and AWS. Copy it into an approved worker checkout and adapt its project path. The example workflows only run the approved consumer and require no installed engine.

## Worker installation and identities

Install Python 3.12 or later in an operator-owned directory. Install the [worker SDK requirements](../python/worker/requirements-secret-worker.txt) there and copy the matching [secret worker](../python/worker/secret_worker.py) from the reviewed source into the same trusted area. Lock down that installation, provider configuration, workload identity, profile and consumer executables to the worker operator. Keep them outside the game checkout. Run this job on a worker reserved for the approved checkout and identity. Any code with access to the worker's workload identity can use the cloud permissions granted to it.

| Store provider | Identity, permission and input format |
| --- | --- |
| `azure_key_vault` | Uses the Azure Identity SDK's `ManagedIdentityCredential`. Set `identity` to the user-assigned managed identity's client ID, or omit it for the host's system-assigned managed identity. The worker needs a managed-identity-enabled host such as an Azure VM and access to the public Azure vault endpoint. Grant the identity secret-value read access at the narrowest scope, for example Key Vault Secrets User scoped to the specific secret. The grant pins the vault name, secret name and 32-character lowercase hex version. The worker requests that version with `SecretClient.get_secret` and uses its text value. [ManagedIdentityCredential](https://learn.microsoft.com/en-us/python/api/azure-identity/azure.identity.managedidentitycredential?view=azure-python) · [Key Vault client](https://learn.microsoft.com/en-us/python/api/azure-keyvault-secrets/azure.keyvault.secrets.secretclient?view=azure-python) · [Key Vault RBAC](https://learn.microsoft.com/en-us/azure/key-vault/general/rbac-guide) |
| `aws_secrets_manager` | Uses botocore with EC2 instance roles, ECS task roles, or AssumeRoleWithWebIdentity. Configure the identity on the worker. Web identity uses the operator's role ARN and token file through the SDK. Allow `secretsmanager:GetSecretValue` on the exact secret ARN, and `kms:Decrypt` on its key if encrypted with a customer-managed KMS key. The grant pins a commercial AWS region, full ARN including the six-character suffix, and the exact 32–64 character alphanumeric or hyphenated version ID. The worker calls `get_secret_value` and passes the complete `SecretString`. [AWS role credential sources](https://docs.aws.amazon.com/boto3/latest/guide/credentials.html) · [GetSecretValue](https://docs.aws.amazon.com/botocore/latest/reference/services/secretsmanager/client/get_secret_value.html) · [Endpoint configuration](https://docs.aws.amazon.com/botocore/latest/reference/config.html) |

Both providers require nonempty text without NUL, within the OS child environment limits. A JSON secret string is passed whole. AWS binary secrets are rejected. The worker constructs the Azure public domain from the approved vault name and disables configured AWS service endpoint overrides. Identity endpoints, network trust and SDK configuration belong to the worker operator.

## Authorize the exact step

Create the following schema 1 profile outside the checkout. Replace all sample paths and remote identifiers with operator-approved values. Give the worker account read access to the file and set `DARKHEPHY_PROFILE` to its absolute path in the worker service environment. `step` is the one-based pipeline ordinal as a decimal string. The matching definition path, workflow, ordinal, store alias, provider and input name must all agree. Rotate by updating the grant's exact version after approving the new version.

~~~json
{
  "schema": 1,
  "effects": ["read_secret"],
  "secretAccess": {
    "python": "D:/Worker/Python/python.exe",
    "worker": "D:/Worker/DarkHephy/secret_worker.py",
    "stores": {
      "release_keys": {
        "provider": "azure_key_vault",
        "grants": {
          "release_token": {
            "definition": "D:/WorkerJobs/Harbor/Build.dh",
            "workflow": "validate_release_access",
            "step": "1",
            "scope": "harbor-sandbox",
            "identifier": "release-token",
            "version": "0123456789abcdef0123456789abcdef",
            "consumer": "D:/Worker/Consumers/check-release-token.exe"
          }
        }
      },
      "signing_keys": {
        "provider": "aws_secrets_manager",
        "grants": {
          "signing_token": {
            "definition": "D:/WorkerJobs/Harbor/Build.dh",
            "workflow": "validate_signing_access",
            "step": "1",
            "scope": "us-east-1",
            "identifier": "arn:aws:secretsmanager:us-east-1:123456789012:secret:signing-token-Ab12Cd",
            "version": "01234567-89ab-cdef-0123-456789abcdef",
            "consumer": "D:/Worker/Consumers/check-signing-token.exe"
          }
        }
      }
    }
  }
}
~~~

Install an approved executable for each grant. Its interface is a single process environment entry, `DARKHEPHY_SECRET`. For a validation-only consumer, read the entry, validate the intended token format in memory and exit zero on success. Use a failing exit code for an absent or invalid token. Consumers run from their installation directory with no project arguments and no inherited worker environment apart from Windows `SystemRoot`. On Windows use native `.exe` applications. On Unix use executables with an absolute interpreter path when needed. Keep the consumer and anything it launches free of secret logging, persistence and dumps. The consumer is trusted to handle the value.

From the approved checkout, run the two workflows with fresh output directories.

~~~powershell
darkhephy check
darkhephy doctor validate_release_access --json
darkhephy plan validate_signing_access --json
darkhephy run validate_release_access --out reports/azure-access
darkhephy run validate_signing_access --out reports/aws-access
~~~

For an approved `consume_secret` step, only execution fetches the value. Check, plan, doctor and unselected workflows do zero reads. Secret references cannot be overridden through public parameters or `--input`, read in ordinary fields, used as artifact identities, or interpolated into paths. The provider value stays out of native CLI memory, arguments, plan output, reports and log files. The worker discards the provider process streams, discards the consumer's standard output and error, and reports fixed failure diagnostics. Provider and consumer errors exit the run. Use operator-controlled service telemetry for infrastructure availability without recording secret payloads.

An HTTP archive store can select `authorization = @secret_input` with a store-specific authorization grant and a version-pinned secret grant whose `consumer` is `"http"`. Supply the bearer token as the secret's complete text value. The private worker pipe delivers it for the selected HTTPS request. The CLI accepts bearer token characters and rejects whitespace, control characters and empty values. [HTTP operator grant](providers.md#http-operator-grant-and-receipts)

A UNC archive store can select the built-in SMB consumer through `credential = @secret_input`. This requires a store-specific credential grant plus a version-pinned secret grant whose `consumer` is `"smb"`. Only the authorized publish step can retrieve that credential. The worker sends it to the publishing process over a private pipe for the isolated Windows logon. [Explicit UNC authentication](providers.md#explicit-unc-authentication)

## Opt-in read-only probes

On a worker with an explicitly provisioned sandbox identity and disposable text fixture, invoke the installed worker by absolute path. The probe prints pass or fail and never sends the value to a consumer. Supply only remote identifiers and pinned versions on the command line. Use your actual fixture coordinates.

~~~powershell
& 'D:/Worker/Python/python.exe' -I 'D:/Worker/DarkHephy/secret_worker.py' --probe azure_key_vault 'harbor-sandbox' 'release-token' '0123456789abcdef0123456789abcdef' ''
& 'D:/Worker/Python/python.exe' -I 'D:/Worker/DarkHephy/secret_worker.py' --probe aws_secrets_manager 'us-east-1' 'arn:aws:secretsmanager:us-east-1:123456789012:secret:signing-token-Ab12Cd' '01234567-89ab-cdef-0123-456789abcdef' ''
~~~

Use PowerShell 7.3 or later in standard native argument mode to preserve the final empty identity argument. The provider SDK contracts and child environment are covered by offline tests with disposable values and mocked SDK clients. No live Azure, AWS or CI service calls were exercised for this change.
