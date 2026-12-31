# M7-QUAL-03 real Unreal qualification

**D02-01 live matrix verified.** Both real Harbor preflights and all required strict Win64 Game cells have independently checked evidence. Unreal and QA own final disposition.

Candidate **Dark Hephy 0.6.37** at [`aaecd8f7a9eb4015973c722de0ca458fc20907d2`](https://github.com/ocarizr/dark-hephy/commit/aaecd8f7a9eb4015973c722de0ca458fc20907d2), tree `67382ffa0b035bd3babab755490c250a947dce37`. The live runs used the retained Windows Release executable from the Task 01 isolated build. Its `--version` output and independently measured SHA-256 matched that build record. The documentation branch started at freshly fetched main `60689baa45ddf1d60da85dc68129bc76d893503c`. [Task 01 binary provenance](milestone-7-phase-f-owner-review.md#repeatable-evidence-on-current-main) · [Exact-candidate handoff](milestone-7-exact-commit-health.md#candidate-and-run-selection)

| Product and fixture input | Identity |
| --- | --- |
| Tested `darkhephy.exe` SHA-256 | `edf858ea14385231fc305aa0177510ee993a5721023536f26383d79054f43efd` |
| Candidate Git archive SHA-256 | `5c9c6b89ffa0ace218c580ab1e7c6ab7456e70341c30a02067f241578740ba5b` |
| HarborGame fixture tree | `ab0d2b9306ac651f12305021088d503f0065a72e` |
| Map generator Git blob | `8aaf96395b79843935efbf9e1ca76d66d4e76917` |
| Host and Unreal toolchain | Windows x64 build 26300, MSVC 14.50.35741 from 14.50.35717, Windows SDK 10.0.26100.0, the engine's bundled .NET 10.0 x64 |

## Live results

### Harbor preflight and Automation

| Engine | Doctor / plan | Preflight | Automation report and log SHA-256 |
| --- | --- | --- | --- |
| Launcher | 0 / 0 | 0 · 433 selected and 433 matching log completions. 433 passed, 0 passed with warnings, 0 failed, unrun or in progress. Data Validation logged 4 warnings. | `6db86d403d6522daa03ac434bf59a3ece9fff0abe1737db087905ef3c80abc22` report · `860465f7a4449b70e4974db6c338f161d1970e48be8e1d845939722f6b192ce7` log |
| Pinned source | 0 / 0 | 0 · 433 selected and 433 matching log completions. 433 passed, 0 passed with warnings, 0 failed, unrun or in progress. Data Validation logged 4 warnings. | `7923b0dbc354d32a4da106733c6dad4c8a82a58e35f9b58aa0003e7c8e63ed14` report · `31b8f21fd5230382e99e26bfef025090b051e8420e02dd997fe8a9226aad6659` log |

### Strict Development

| Cell | CLI exit and inventory | Inventory differences | First staged play world | Inventory SHA-256 |
| --- | --- | --- | --- | --- |
| Launcher Pak | 0 · 139 packages | 0 missing, unexpected or errors | `/Game/Maps/Requested.Requested` | `4bc05278a86a24a2ac7055f5162ae2d55b3291ae55c3210df56bd1933c937a79` |
| Launcher IoStore + Pak | 0 · 139 packages | 0 missing, unexpected or errors | `/Game/Maps/Requested.Requested` | `cdd72afdc188d70b02b6e415093cd7b12e08e7876c3f91dec067653452e89ab0` |
| Pinned source Pak | 0 · 139 packages | 0 missing, unexpected or errors | `/Game/Maps/Requested.Requested` | `c696d8857e74e7b1b387b6d839ff918c46b2888e73324781a8a1e123f410dffb` |
| Pinned source IoStore + Pak | 0 · 139 packages | 0 missing, unexpected or errors | `/Game/Maps/Requested.Requested` | `8bc6e8998c0397bd4dc462e9ce4b027453aab3566a05a6d165328670bbc69034` |

The verified selected cells contain `/Game/Maps/Requested` and its required `/Game/Materials/Shared` dependency. They exclude Second and the injected map. The boot command starts the staged executable under NullRHI and passes no map path.

### Content policies and failure controls

| Cell | Prototype | Production | Missing scene | Unlisted-map guard | Clean Shipping |
| --- | --- | --- | --- | --- | --- |
| Launcher Pak | 0 · complete, 141 IDs, 14 warnings, 0 blocks · readback passed | 1 · complete, 141 IDs, 1 warnings, 7 blocks · no new receipt | 1 · incomplete, 0 IDs, 0 warnings, 0 blocks · no new receipt | 1 · complete, 141 IDs, 0 warnings, 2 blocks · no new receipt | 0 · complete, 133 IDs, 0 warnings, 0 blocks · readback passed |
| Launcher IoStore + Pak | 0 · complete, 141 IDs, 14 warnings, 0 blocks · readback passed | 1 · complete, 141 IDs, 1 warnings, 7 blocks · no new receipt | 1 · incomplete, 0 IDs, 0 warnings, 0 blocks · no new receipt | 1 · complete, 141 IDs, 0 warnings, 2 blocks · no new receipt | 0 · complete, 133 IDs, 0 warnings, 0 blocks · readback passed |
| Pinned source Pak | 0 · complete, 141 IDs, 14 warnings, 0 blocks · readback passed | 1 · complete, 141 IDs, 1 warnings, 7 blocks · no new receipt | 1 · incomplete, 0 IDs, 0 warnings, 0 blocks · no new receipt | 1 · complete, 141 IDs, 0 warnings, 2 blocks · no new receipt | 0 · complete, 133 IDs, 0 warnings, 0 blocks · readback passed |
| Pinned source IoStore + Pak | 0 · complete, 141 IDs, 14 warnings, 0 blocks · readback passed | 1 · complete, 141 IDs, 1 warnings, 7 blocks · no new receipt | 1 · incomplete, 0 IDs, 0 warnings, 0 blocks · no new receipt | 1 · complete, 141 IDs, 0 warnings, 2 blocks · no new receipt | 0 · complete, 133 IDs, 0 warnings, 0 blocks · readback passed |

The policy variants keep Second as the source default. Outside the selected-boot recipe this default remains a cook instigator. In the graybox pair the raw cook list attributes Second to `GameDefaultMap` and the injected map to `AlwaysCookMap`. Both count as policy findings. The production check compares the full package ID set with its matching prototype and compares the committed prototype drop byte-for-byte before and after the blocked attempt.

### Stage, archive and independent publication readback

The member-set digest is the SHA-256 of compact, key-sorted JSON mapping each normalized stage-relative path to its independently computed SHA-256. The independent verifier reads every native ZIP entry and every file in the directory drop. The ZIP and schema 2 receipt also have whole-file digests.

| Cell | Files | ZIP bytes | Stage / ZIP / published member-set SHA-256 | ZIP SHA-256 | Publication receipt SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Launcher Pak selected | 41 | 575221414 | `2138198fc059c90823bbff59ad157a3d16d12e3dfbd4df357d6327bdc4efcd7f` | `09bb492f77791f5bdd06c3839e9fb28033dade6ae1066138a3c2309a33e203ef` | `942eea142e624ace248b44bce0047c869a6fa8cc97df43ce39ced40312d02d11` |
| Launcher Pak prototype | 41 | 575222441 | `a44f4700e235aa151861609e487fca612bf6f01e839f4c65ace7ce053eecead9` | `17ed06f100a82f4791cce9baf04aaef741fe109f1f5216deff928c925f2fbc5a` | `a6d1d7672b2cedf3ebe117e6d451339dd30f2c964a94319e0bd2d7fcf867dff7` |
| Launcher Pak shipping | 23 | 310849219 | `3c49728c93d20083a0ce06b7698623f071d664ccff0a1ac76be96cff64f9e80f` | `e0b6d9186d58983955f259c28664682f1773f63634abec2b7bccb629430bf3bb` | `b7934314241dde33799a121813da90e909a4ba42ea783b03fa813cb2c53f2aed` |
| Launcher IoStore + Pak selected | 45 | 576888208 | `5090d88537d15e7d4463ee4d9008680991cd73f2a371909a8b13a026eff991e8` | `f63d17a43fae3220c16a3af491ab220056a86891d5e801260dc900bf8ff630dd` | `070d88933638df885c38b97688caec80bac11834da40509ab7b924b33ed9dd28` |
| Launcher IoStore + Pak prototype | 45 | 576890815 | `8560195c72c81397335c163ed4ccf953c975b67636fac58110b611e79c0c7d54` | `61af611db80f88dbad10c03181ea0039ef3f28f5d4b5c9b0cdb317d9ad922be2` | `f60d071406ce9ea451357a4cc859b9bd98bf34eb4c092803fa3fde8c3c39e617` |
| Launcher IoStore + Pak shipping | 27 | 312519447 | `0d4207340405d70bf91fb99e0ffc27b736ba180554bd603c5d682a4f28e24ee7` | `67ba6a33f0cd0040180626bf0be368a6aa7c5737d2aa7d8bd146d1161ecb7746` | `bc8963476c01ffbe6ce043b79b1aae7e378c65fa221a7e7dafd0f952dc00b434` |
| Pinned source Pak selected | 41 | 1875518406 | `9ad42452a0bdf97b7e50af4ade1c5a2afab79dc4d30a7bd5a083ac5e45cfb8e1` | `ecc19741869b3ba5ca7793ae3845c602676ebe71a1ef131c53e4875644207296` | `2253667e9476123ad2c5aba8b6d3d967b8f3ac466e8f6191e5190c180f05260f` |
| Pinned source Pak prototype | 41 | 1875430857 | `414256f59d3ab65e7e979ff388928dc5d8e8951a1a1d4f9db53a30be2725ddf7` | `2c9206b5a81a8dbfea90bf0e7178c748e9784687bd4630d87502726bfe675bca` | `f1fd8ce44d6744a0185364ffc80044b8fd9f7875467ef8ba6255328f6c7f6472` |
| Pinned source Pak shipping | 23 | 1158343925 | `58c01da6dff3ab32323f131ba79f992aaeae7ede3f52ab1822994ac60947c91a` | `20004bb17f4a42556178435b279a28687f946799b18d6ac93fd46f114d75ebe3` | `aa47fd71a1d062e905e93be698fabc440e149631d3ee0dba16ef91759b78fbb7` |
| Pinned source IoStore + Pak selected | 45 | 1877048032 | `a36418655cf70b86b213c7a5f4680420a1074c7bb6ffc73dbdc11d3b76d32020` | `1fb711b35556aeca098b0a03ea73e16a4927b990f71b4dd0a6456b84e0e40dee` | `af89fb42b0ab8549cf85f8ada2bf67c8424f6db1ba86df05a638d378cfac2297` |
| Pinned source IoStore + Pak prototype | 45 | 1876739343 | `c5339a167e00f6b5c62858102d3c70263cd34617024271c74892ddbb0c04b8a7` | `3817422bbdda71ddbbf900edb34e6b745683a9f77877a5c28c354075c085d420` | `c73872e73e1869256b2e78b8163704c3a025aa51b76f4e89a9b9051a46de3297` |
| Pinned source IoStore + Pak shipping | 27 | 1160014713 | `ee3327c23ee4f9907dc975e5cab36d015112a32647832f5186b9e2a0ed665cf4` | `9ce97e142cee2f41e1054958c90b0872abec7fa6a172630cba1b75cbe91bee3f` | `4ee110a9df0fff8a0fbc75ffd10554616e84dd13bf3a111a2db7623b987ef913` |

### Inventory and native receipt evidence

Raw listing names resolve under the cell's `step-1` directory. Each cell's `tool-evidence.json` records hashes and statuses for its tool invocations. IoStore includes a separately verified companion Pak. For successful cells, the native target receipt matches the requested engine version, Win64 x64 Game identity and the staged executable bytes.

| Cell | Inventory SHA-256 | Content report SHA-256 | Raw container listings | Native Game target receipt SHA-256 |
| --- | --- | --- | --- | --- |
| Launcher Pak selected | `4bc05278a86a24a2ac7055f5162ae2d55b3291ae55c3210df56bd1933c937a79` | Unrequested | `pak-0.stdout.log` | `35488c26de4d0493ae452cac7b620bd96e7c2f778756e7a489d15b8a226d993a` |
| Launcher Pak prototype | `80ab5ba8d2a6f692320511e29622d37848c224ef69d8db609b3682beedcf9fe2` | `988390cbdb1fdad98e8d47a88a661e81c2978a15edba2a1bf97af77f7a4a56f3` | `pak-0.stdout.log` | `35488c26de4d0493ae452cac7b620bd96e7c2f778756e7a489d15b8a226d993a` |
| Launcher Pak production | `19b87fbb7c06113529f125669dfb0883601b9c8539359952632fb34981067fc7` | `935329ec2faea985e922ce459453dd78c97e37c3d99cdffb56c9dab0c5bfe8ad` | `pak-0.stdout.log` | Compilation records only |
| Launcher Pak missing | `82b82e333541a4ca6412ece79e1094a4ed082cdf73d61438d701c11e3f1cd9a0` | `fa22c27863865086d676b43cb8744fc0ec49c0769738735ab333fc673658cfb2` | No listing produced | Compilation records only |
| Launcher Pak guard | `388361e68e80f1940abbc5ecf9fd249c23f3626aea90d4e2d2f5a57d0d4784c1` | `4d844d3ea0d30d6395b1549001d8b1b8a61554152de8b91b2ae16f05073dcd2b` | `pak-0.stdout.log` | Compilation records only |
| Launcher Pak shipping | `794b07e73408607ffd77a6a101db3a4e56e672e661bc7ad93d8c3b87a75f267e` | `d6ec97ba33eb3c3c9695f8b237b45e00aac2ce2fdbb54f4c4eb764208b7f066c` | `pak-0.stdout.log` | `f40186bad7db5122159554b0aa4e87daeb395b607aef7b3fb6b256889b473bba` |
| Launcher IoStore + Pak selected | `cdd72afdc188d70b02b6e415093cd7b12e08e7876c3f91dec067653452e89ab0` | Unrequested | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `35488c26de4d0493ae452cac7b620bd96e7c2f778756e7a489d15b8a226d993a` |
| Launcher IoStore + Pak prototype | `2d4fdbcea26539ee46cb42a1f549cac5a03b5eb8bab4b7adfa78363322fa3d1a` | `b7f849754a59ec86b3375fdffdf1a75752a398405ac11bb5bb7d0b812d1ae9bf` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `35488c26de4d0493ae452cac7b620bd96e7c2f778756e7a489d15b8a226d993a` |
| Launcher IoStore + Pak production | `93616eba787cb870b174f1ec0ccc5cac0f3a387c3171edeb9154058b649ed235` | `11701515232c602e3d5521a893be1debfd5037912597281616872dd91f98e0b6` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | Compilation records only |
| Launcher IoStore + Pak missing | `d3936b2caec677b0bf4fb943961b4f72f7b758fe23d14b6069670ea07e41a425` | `fa22c27863865086d676b43cb8744fc0ec49c0769738735ab333fc673658cfb2` | No listing produced | Compilation records only |
| Launcher IoStore + Pak guard | `bd148af5436e417dca563bc41c9556ecfd6d22bb47d6e7b3c8acb3626012e693` | `edb0b57f1b220eafa3b1e0c5e11d801c05441669228d47ca1873381e66ec8531` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | Compilation records only |
| Launcher IoStore + Pak shipping | `a07e7cc8b30d09cda284e1b7a9e0be82c9086a670305c90bd12bc62a33b1b8f9` | `c703c282b340b82caceed9545c6ff0e4bb655c717dd9b314acc2f6ee70ee374a` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `f40186bad7db5122159554b0aa4e87daeb395b607aef7b3fb6b256889b473bba` |
| Pinned source Pak selected | `c696d8857e74e7b1b387b6d839ff918c46b2888e73324781a8a1e123f410dffb` | Unrequested | `pak-0.stdout.log` | `722123ec95a1c2174962563cb6fe6f360bbde653e67b4e907b76aeae4d6fac60` |
| Pinned source Pak prototype | `35bc5da5c2a02a77b340e21f1a731d5c6c6f43ca3dc54d3e00daf52515a197a0` | `a66f2c16e0413dce23637592155d0039bd107db239602be9145865eb42693ea9` | `pak-0.stdout.log` | `ffdeb99e886e3f15edd5c1f8828cc80c588830ea2ecefa7736ecbec82215e723` |
| Pinned source Pak production | `8c2bf3cf794d032775b465dfb13bf9bd2e78851a8f78a0dca69433a1395c6dc0` | `54f9f003469b86ab120def2812a686d2439e3132838e639150d2a772c3000e99` | `pak-0.stdout.log` | Compilation records only |
| Pinned source Pak missing | `4559bdc78810240cecb547d74eec18188e8aba186a3eb05ccad2779893eb51ce` | `8f37b051f79cbb2270e534a52b8ec90b88ffad4af7a6c97130f65b5d17042bc7` | No listing produced | Compilation records only |
| Pinned source Pak guard | `585a0bf7842f4673b6fa8a0e5f275ebdbff4c0e7628a0f3493d58bfbd085d490` | `e1f2c84bb6c341f6f183c5d427bcbfc69c816ce574928b727b915d2a56afc7e9` | `pak-0.stdout.log` | Compilation records only |
| Pinned source Pak shipping | `ccb756c0e62606d81b5c228328b9fb1a50aec21f426b0932215528ef18e0aa5d` | `8a423fd2f9b71a3a8ea532b77c4ecbcdc89791b20a9b921b14b07577b7320279` | `pak-0.stdout.log` | `f900436a2618dae92ae03928aaf4a5d1ef06942cb68ca43aab8acc8d9dc87ce6` |
| Pinned source IoStore + Pak selected | `8bc6e8998c0397bd4dc462e9ce4b027453aab3566a05a6d165328670bbc69034` | Unrequested | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `a173d0d304cc383b158b6ef47d0e7f763340c12e4dacb965aa9cdb04f6d22f31` |
| Pinned source IoStore + Pak prototype | `67fbf7303eae9ad39c23cbbb00cba70aeeff6cc54b38a7586be89c74a734f135` | `03e610004740410b26832af5d0d1a9facff1c0b30b43ebf7dae056ffdc29453a` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `97089198fed9e2cbcc0709f42409a248008030bd3a8a653119c448180ee7b9ad` |
| Pinned source IoStore + Pak production | `49a620be3aca203fa5db9823fbb68409c247fb13743f8d91dbce96fdab186fca` | `468207e3d5629554ef1de4962978a4198d292ba8ec13c2a478d97fea63b48532` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | Compilation records only |
| Pinned source IoStore + Pak missing | `24155994055062be959bbe490b806401bc1a82f58bb86c994a4368cfda3997a9` | `8f37b051f79cbb2270e534a52b8ec90b88ffad4af7a6c97130f65b5d17042bc7` | No listing produced | Compilation records only |
| Pinned source IoStore + Pak guard | `df4b8d24289c179a64507c83d2a3a0a00aa92e2491131864b4851f2b7afbe84f` | `68c889b44304704dcc090f5d10310fecefd321fd8d83e2cf303a5f4160b91e30` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | Compilation records only |
| Pinned source IoStore + Pak shipping | `601b758bf3dc1dc4056ed3f7f06a4958644f71f3c6a27f99374b1b92c8aabf2e` | `e8c01ef95788ec14cb85f557a56d934276699820fd00fc5710561f8fe338ee13` | `iostore-0.csv` · `iostore-0.stdout.log` · `iostore-1.csv` · `iostore-1.stdout.log` · `pak-0.stdout.log` | `409eda039e304b52c5208b3f290654f86a257c242bd1c14d9d9381f35be96152` |

### Engine and prepared-project fingerprints

Launcher 5.9.0 CL 61469031 uses Editor BuildId `61469031`. Pinned source 5.9.0 CL 0 uses Editor BuildId `91a04f9f-aefc-451c-b973-4fbe48cf5db3` after the completed runs.

| Engine component | Launcher SHA-256 | Source SHA-256 |
| --- | --- | --- |
| `Build.version` | `1965dacf6d9f44b2d72e594db5dbc3441625f7a8a0ec996ffca9ca4e90bae624` | `df66877a980aa61ccb95e635ffeed14121991fab714de1f8a42756135edf0df7` |
| `UnrealEditor-Cmd.exe` | `54813a1029d6cf72e4dbb5306511001a095297ad9ba9ed5a088969ec0320cd60` | `ede8c3352a03374ccb80bd8e512aa65f5e58f67b19ada70624ac648d6e37f05b` |
| `UnrealEditor.modules` | `78e2f2de667138f811f5568ba7935f365381aa679d4001f60981bf37a95ebb3a` | `86f61f89001ec8e82fcd1de48e26764ede408b0b2a95dac234109af7e62dee39` |
| `UnrealEditor-UnrealEd.dll` | `2e045b99b7d20da65f7a3a94759452985287f56332326ce515078f936904b56b` | `a32b3cc9eb8b3861218a4f61b066adb9ce7fd751cc58693df0840e635f81d4f6` |
| `UnrealPak.exe` | `2ce7509ebfcfddc89647279869fb9cd865ee5aef7d1d8cda7afda3736db7c149` | `63b69be06c46c0c0a223a1eec596248be1aca9c2b1c0551637521196bcbfb9b1` |
| `UnrealBuildTool.dll` | `b79a091764bbcc3b86704419dffab3fb926637857e34819befb99594a1e6a48e` | `9db6e04c5e81734b3abd4eecfbc67093bfae04ca56869534b489571b78d65bec` |
| `AutomationTool.dll` | `3ce5db4d37dc6f6da615c7da2a2219d9dfbb0336e295827a5825e59ff696950e` | `8c67176413ebc6c7866750b41bbf0fe432d4753d1ee7e8aeafd6cbe2cc7d7f1a` |
| `DataValidation.uplugin` | `d0d847d443bd29d92aa16f3f8a6cd7f2776a042bd2140a8e6242650681600ce2` | `d0d847d443bd29d92aa16f3f8a6cd7f2776a042bd2140a8e6242650681600ce2` |

| Source snapshot | Editor BuildId | Fingerprint JSON SHA-256 |
| --- | --- | --- |
| Before build | `b0c5efcd-81a7-44e4-9039-8b3e49af4d51` | `5698e9f1f425c80f4fd8e758df5bcfcd7791a431c2d3a99995a13d9601fa862f` |
| Prepared Editor | `cb60fb7d-6a4f-4b70-826c-2a6381845893` | `a6480863e62c2dec15bbaad5a0570cff0ce9cebc1f218597fc99b393319781cf` |
| After first Game/package build | `cb60fb7d-6a4f-4b70-826c-2a6381845893` | `6e2744461439bf21987e961ecf4b75a101ebe62ac779d9089e2c784c24bdde1d` |
| At matrix completion | `91a04f9f-aefc-451c-b973-4fbe48cf5db3` | `e20dd056b61a47fd175a19747b7cb3ae1d888d75fe1d726965de933a1d60c3b7` |

Initial free space was 115 GiB on the system volume and 531 GiB on the Unreal volume. After evidence retention and scoped cleanup the respective volumes had 114 GiB and 327 GiB free.

| Prepared input | Launcher SHA-256 | Source SHA-256 |
| --- | --- | --- |
| `HarborGame.uproject` | `22cee6506fda638a62fb6a52bcdc94d40d179c99f7ab981c79af88cbe9efbac8` | `22cee6506fda638a62fb6a52bcdc94d40d179c99f7ab981c79af88cbe9efbac8` |
| `Maps/Contamination/Unrelated.umap` | `5082227720100527b48e880d2026d3af34af12291271ee366aa258566f1f7a48` | `6650f3b9ab082e2fa6fc89bd505bd1adc524b968d2a36ed7b4c833bce85168ba` |
| `Maps/Requested.umap` | `10696fe70455ff83af0559f5607698a2483b6bee49ae74db438c3aecc36e7ac4` | `8245df0c5910b32470f39954592388b6933e130027325b3b5101eef86a64642a` |
| `Maps/Second.umap` | `2eee6f10a23ac5fe2f2ac959fffd002fc0fb64059419f2f9d97d2256eddffe08` | `9a0f38b1cfab2259d6a5da3a9975f11c021b70ba8cfed0dab43004d9e5a44baf` |
| `Materials/Shared.uasset` | `543f6fb378c5293d3a475ec85d9b0c70b40b0f732c57c4e6dc7decc944300656` | `568d554beb730404e1273877e8da70b5d76547708d81767749229c1192da7b00` |

## Reproduce on the qualification host

Use the [Harbor fixture materializer and map recipe](unreal-fixture-reproduction.md#materialize-a-project) from the candidate Git archive and the same existing Launcher and pinned source engines. Materialize one Harbor project per engine. The recipe enables Cascade and Editor-only SequencerScripting when present. Enable the installed `DataValidation` plugin with `TargetAllowList = ["Editor"]` in the disposable project. The engines ran their own UBT, UAT, editor commandlet and inventory tools. The source checkout resolved `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0, with a clean tracked tree at the start. No Perforce workspaces or remote publication permissions are needed for this local matrix.

Create `Build.dh` alongside `p/HarborGame.uproject` using the following definition. From that directory, run doctor, plan and the explicit Editor build, then run the map generator for that same engine with fresh layout paths.

```text
format 2
engine unreal { project = "p/HarborGame.uproject" }
pipeline editor { build { role = editor } }
```

```powershell
& $binary doctor preflight --json --file Build.dh --engine $engine
& $binary plan preflight --json --file Build.dh --engine $engine
& $binary run editor --out editor-prepared --file Build.dh --engine $engine
$env:UE-CmdLineArgs = "-EditorLayoutINI=`"$layout/layout.ini`" -EditorPerProjectUserSettingsINI=`"$layout/preferences.ini`""
python "$candidateArchive/python/qualification/unreal/qualification_fixture.py" maps $project $engine $mapEvidence
# Set UE-CmdLineArgs again using a different, fresh layout directory for preflight.
& $binary run preflight --out preflight --file Build.dh --engine $engine
```

The live preflight used the built-in Editor build, Data Validation and `Automation RunFilter Smoke; Quit`. For evidence, compare `index.json` totals and each full test path and state with `automation.log`, including the selection count and zero-exit completion marker. Verify Data Validation's successful commandlet exit in the CLI log. Keep validation and Smoke artifacts from the same invocation.

Use one serial package lane per engine. The project packaging setting is `bUseIoStore=True` in both cases. The Pak definition requests `container = pak`. The IoStore definition requests `container = project_default`. Both target `HarborGame` on Win64 x64 with `strict = true` and `archive = zip`. Run each pipeline with a fresh output directory and fresh `UE-CmdLineArgs` layout and preferences paths. Keep the directory store inside the disposable definition root, with the production control targeting the prototype's existing store.

| Pipeline | Fixture mutation and request |
| --- | --- |
| `selected` | Set the source `GameDefaultMap` to `/Game/Maps/Second`. Package Development with `scenes = [@quay]` and `boot = @quay` for `/Game/Maps/Requested`. Use the source Asset Registry to check the shared material dependency. The staged game must bring up Requested without a map override. |
| `prototype` | Add `/Game/Maps/Contamination/Unrelated` to `[AlwaysCookMaps]`. Apply the graybox report policy to editor content, restricted paths and unlisted maps. Restrict `/Engine/BasicShapes/`, `/Game/Maps/` and `/GAME/Materials/Shared`. Allow `/Engine/BasicShapes/CUBE` and `/Game/Maps/Requested`. Publish the verified archive contents to the local directory store. |
| `production` | Use the same graybox inputs and destination. Block editor content and unlisted maps, reporting the shared material restriction. Compare destination filenames and SHA-256 before and after. |
| `missing` | Select `/Game/Maps/Missing` with the prototype policy and an empty separate destination. Require an incomplete report and failed inventory. |
| `guard` | Use the graybox cook with an unlisted-map-only blocking policy. Require the one injected map finding and an empty separate destination. |
| `shipping` | Remove the forced map entry, make the clean Unrelated map the default and sole selected scene, and exclude `/Engine/BasicShapes` with `DirectoriesToNeverCook`. Apply the production policy to Shipping, verify inventory without a runtime boot request, and publish the verified archive contents. |

```powershell
& $binary check --file $matrixDefinition
& $binary run $case --out $freshOutput --file $matrixDefinition --engine $engine
```

Independent readback compares the paths, byte sizes and SHA-256 of the staged files, every ZIP member and the committed directory payload. It recomputes the directory receipt's key from the serialized manifest and compares the launch executable with the file declared by the native Game target receipt. For each negative, retain the package tools' actual statuses and the CLI exit. Check the missing ZIP, absent publish step and absent new receipt separately from target receipts generated during compilation.

## Execution notes

The disposable project directories sit under ignored repository scratch. The CLI's optional project-source field reports the enclosing checkout's revision and unknown cleanliness. Use the candidate archive, Harbor tree and prepared-file hashes to identify the fixture. The source engine's Git pin and the tested executable provenance were checked separately.

The first child builds inside the restricted shell hit UnrealBuildTool's source log rotation and Launcher accelerator directory permissions. The live attempts used the authorized local operator account with the normal installed tools. Each Data Validation commandlet exited zero after validating five assets and logged four warnings from unavailable default ACL animation-compression assets in the fixture's plugin configuration. Each engine completed 433 Smoke tests with 433 matching successful test paths in its log.

The source Editor's first full graph had 2,194 actions. Windows commit pressure restricted progress and UBA requeued workers. The task restarted its own build incrementally. The final retry applied two process-local UBT settings, `UnrealBuildTool_BuildConfiguration__MaxParallelActions=10` and `UnrealBuildTool_UnrealBuildAccelerator__SharedMemoryTempFile=<task-scratch-file>`. The engine confirmed both settings in its generated UBT configuration and reported 1,977 remaining actions. The retry uses the same source checkout, compiler and verification steps. The earlier file-backed retry used uppercase environment key names from Python on Windows, which UBT ignored. The final invocation records the corrected case-sensitive keys. It completed the Editor build in 30m 20s, and the subsequent preflight exited zero. The source Editor BuildId changed from `b0c5efcd-81a7-44e4-9039-8b3e49af4d51` to `cb60fb7d-6a4f-4b70-826c-2a6381845893` when UBT rebuilt the engine modules at the same Git pin.

The cold source Pak Development package built 1,283 UBT actions for the Game, UnrealPak and ShaderCompileWorker. UnrealPak's executable hash changed during that build. The source Editor BuildId and Git pin were unchanged. The tool fingerprint snapshots distinguish the prepared Editor from the packaging tools.

After restarting the source runner, the native CookList log closed after successful shutdown while the CLI continued waiting without a child exit record. This repeated with a fresh output path and with a local filesystem DDC plus Zen auto-launch suppressed. A watchdog recorded and stopped these attempts. They supply no policy or completion evidence. Returning to the standard cache and adding Unreal's `-notraceserver` to the per-run `UE-CmdLineArgs` let the CLI collect zero exits from both source CookList invocations and reach BuildCookRun. The flag suppresses the optional Trace Server process. The native logs, prior stalls and exact settings remain available for process-job diagnosis.

Later source cases used one absolute scratch output path, absent at the start of every invocation. Each finished output moved to its case directory. The case's `retention.json` maps the real invocation path to the retained directory. Dark Hephy's fresh project copy rebuilt project-local UBT intermediates even at the stable path. The last sequence used the installed UBA action cache bound to loopback, with a task-local store and per-invocation build settings. Source Pak Shipping used 590 UBT actions. The first source IoStore Development run wrote 576 cache entries. The subsequent prototype run recorded 525 hits in that 576-entry lookup batch. The finished negative payloads and source project build intermediates were removed after retaining the raw evidence and verifying the required readbacks.

Source Pak Shipping's AutomationTool printed exit zero after build, cook and stage. Nineteen MSBuild node-reuse workers remained after their parent exited. The runner recorded and retired only those task-owned idle workers. Dark Hephy then collected the real AutomationTool exit zero, verified the Pak and produced the clean Shipping inventory, ZIP and publication receipt. Later source invocations use process-local `MSBUILDDISABLENODEREUSE=1`. The earlier process-wait observations limit the qualified unattended setup.

The early Launcher prototype readback expected one extra map based on the historical recipe. The native tool and policy report showed two extras from the fixture configuration. Independent readback used the real cook instigators and checked both entries and the associated policy effects against the raw evidence.

## Retention and handoff

The private local evidence directory is `out/m7-qual-03/` under the existing repository scratch. The verified executable copy and its provenance are under `candidate/`. Within the evidence directory, `launcher/` and `source/` each use these relative evidence paths. Raw outputs contain workstation paths and stay with the authorized operator.

| Evidence | Paths relative to each engine directory |
| --- | --- |
| Engine and prepared inputs | `engine.json`, the source `engine-prepared.json` and `engine-package.json`, `engine-final.json`, `inputs.json`, `fixture-input-readback.json`, `Build.dh`, `Matrix-pak.dh`, `Matrix-iostore.dh`, `maps/`, and `*.input-digests.json` |
| Real Automation report and logs | `preflight/step-3/index.json`, `preflight/step-3/automation.log`, `preflight.stdout.log` and `preflight-smoke.readback.json` |
| Exact commands and exits | `*.argv.json`, `*.exit.json`, `*.stdout.log`, with child invocation and exit records in `<cell>/step-1/` |
| Source, raw listings and boot | `<cell>/step-1/inventory.json`, `content-report.json`, `source-cook-list.*`, `engine-startup.*`, `pak-*`, `iostore-*`, `boot.game.log` where requested and `uat.stdout.log` |
| Independent digest and receipt checks | `live-matrix-summary.json` in the evidence root, `<cell>.readback.json`, `<cell>.tool-evidence.json` and the schema 2 receipt under `published/<container>/<case>/` |

For D02-02, retain the exact binary, engine tool fingerprints, fixture revisions, generated map bytes and descriptor and config hashes. Use fresh layout and report paths with the same project, engine, toolchain, target, cook policy and comparable cached state on both sides. These runs include cold and reused builds and two engine lanes on the same host. Their elapsed times identify invocations and are unsuitable as paired performance samples. [Performance protocol](milestone-7-eng04-characterization.md#dist-02-performance-reference)

The [ordered DIST-02 audit](https://github.com/ocarizr/dark-hephy/blob/1ab7145fb0d40d136afaedbf4d3bdb4ca7597625/docs/milestone-7-dist02-acceptance.md#ordered-closure-work) keeps F14-4 human review and F14-5 hosted completion separate. Unreal and QA own the D02-01 disposition.
