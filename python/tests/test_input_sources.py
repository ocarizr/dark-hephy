"""Local CLI contracts for typed triggers and authorized secret consumption."""

import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
from uuid import uuid4
from xml.etree import ElementTree

import pytest
import yaml


ROOT = Path(__file__).resolve().parents[2]
CI = ROOT / "examples" / "ci"
RECIPE_ENV = "DARKHEPHY_INPUT_STUDIO_RECIPE"


@pytest.fixture
def cli(tmp_path, monkeypatch):
    for name in (
        "DARKHEPHY_PROFILE",
        "DARKHEPHY_ENGINE_ROOT",
        RECIPE_ENV,
        "CI_TEST_SCENE",
    ):
        monkeypatch.delenv(name, raising=False)

    binary = Path(os.environ["DARKHEPHY_BINARY"]).resolve(strict=True)

    def invoke(*args, env=None):
        return subprocess.run(
            [binary, *args],
            cwd=tmp_path,
            env=env,
            capture_output=True,
            text=True,
            timeout=20,
        )

    return invoke


def test_required_inputs_remain_checkable_and_use_existing_package_checks(
    tmp_path, cli, monkeypatch
):
    (tmp_path / "Build.dh").write_text(
        """format 2
parameter scene { type = scene source = env("CI_TEST_SCENE") }
parameter count { type = integer default = 0 }
engine unreal {
  project = "Absent.uproject"
  scenes = { harbor = "/Game/Harbor" night = "/Game/Night" }
}
pipeline qa { package { scenes = [@harbor, $scene] boot = @harbor } }
pipeline smoke { validate }
""",
        encoding="utf-8",
    )
    assert cli("check").returncode == 0
    for command in ("doctor", "plan", "run"):
        assert "missing required input 'scene'" in cli(command, "qa").stderr

    empty_input = {**os.environ, "CI_TEST_SCENE": ""}
    for command in ("doctor", "plan", "run"):
        assert "invalid input 'scene'" in cli(command, "qa", env=empty_input).stderr

    monkeypatch.setenv("CI_TEST_SCENE", "@missing")
    overrides = ("--input", "scene=@night", "--input", "count=-20")
    checked = cli("check", *overrides)
    assert checked.returncode == 0, checked.stderr
    result = cli("plan", "smoke", *overrides)
    assert result.returncode == 0, result.stderr
    assert result.stdout == "validate\n"
    assert "duplicate scene" in cli("plan", "qa", "--input", "scene=@harbor").stderr
    assert "invalid input 'count'" in cli("plan", "qa", "--input", "count=01").stderr
    assert (
        "Duplicate input: scene"
        in cli(
            "plan", "qa", "--input", "scene=@night", "--input", "scene=@harbor"
        ).stderr
    )
    assert (
        "Unknown public input: unused"
        in cli("plan", "qa", "--input", "unused=true").stderr
    )
    assert not (tmp_path / ".darkhephy").exists()


@pytest.mark.parametrize(
    ("wrapper", "recipe"),
    [
        ("jenkins", "@engine.default"),
        ("horde", "@engine.default"),
        ("teamcity", "@studio"),
        ("circleci", "@studio"),
    ],
)
def test_trigger_contracts_resolve_the_same_recipe(
    tmp_path, cli, wrapper, recipe, monkeypatch
):
    path = tmp_path / "Build.dh"
    path.write_bytes((CI / "Build.dh").read_bytes())
    argv = []
    if wrapper == "jenkins":
        source = (CI / "jenkins" / "Jenkinsfile").read_text(encoding="utf-8")
        assert re.search(r"choices: \['@studio', '@engine\.default'\]", source)
        assert "$recipeInput = 'recipe=' + $env:" + RECIPE_ENV in source
        assert "--input $recipeInput" in source
        monkeypatch.setenv(RECIPE_ENV, "@studio")
        argv.extend(("--input", f"recipe={recipe}"))
    elif wrapper == "horde":
        template = json.loads(
            (CI / "horde" / "template.json").read_text(encoding="utf-8")
        )
        selection = template["parameters"][0]["items"][1]["argumentIfEnabled"]
        assert selection == "-Set:Recipe=engine"
        graph = ElementTree.parse(CI / "horde" / "DarkHephy.xml")
        option = graph.find("{*}Option")
        assert option is not None
        restriction = option.attrib["Restrict"].removeprefix("\\A").removesuffix("\\z")
        assert re.fullmatch(restriction, "engine")
        assert not re.fullmatch(restriction, "engine --input injected=true")
        properties = graph.findall("{*}Property")
        assert properties[1].attrib["Value"] == recipe
        spawn = graph.find(".//{*}Spawn")
        assert spawn is not None
        command = shlex.split(
            spawn.attrib["Arguments"].replace("$(DarkHephyRecipe)", recipe)
        )
        assert command[:4] == ["run", "studio_validate", "--out", "reports/run"]
        argv.extend(command[4:])
    elif wrapper == "teamcity":
        source = (CI / "teamcity" / "settings.kts").read_text(encoding="utf-8")
        assert f'select("env.{RECIPE_ENV}", "{recipe}"' in source
        assert (
            'scriptContent = "darkhephy run studio_validate --out reports/run"'
            in source
        )
        monkeypatch.setenv(RECIPE_ENV, recipe)
    else:
        config = yaml.safe_load(
            (CI / "circleci" / "config.yml").read_text(encoding="utf-8")
        )
        assert recipe in config["parameters"]["recipe"]["enum"]
        assert (
            config["jobs"]["validate"]["environment"][RECIPE_ENV]
            == "<< pipeline.parameters.recipe >>"
        )
        monkeypatch.setenv(RECIPE_ENV, recipe)

    result = cli("doctor", "studio_validate", "--json", *argv)
    # A developer without the provisioned Unreal worker can still inspect the selected recipe.
    assert result.returncode in {0, 3}, result.stderr
    assert json.loads(result.stdout)["environment"]["recipe"] == recipe.removeprefix(
        "@"
    )


@pytest.mark.parametrize("provider", ["azure_key_vault", "aws_secrets_manager"])
def test_secret_runtime_authorizes_only_selected_consumer(
    tmp_path, cli, provider, monkeypatch
):
    project = tmp_path / "project"
    project.mkdir()
    definition = project / "Build.dh"
    definition.write_text(
        f"""format 2
engine unreal {{ project = "Absent.uproject" }}
pipeline read_fixture {{ consume_secret {{ input = @canary }} }}
pipeline denied {{ consume_secret {{ input = @canary }} }}
secret canary {{ store = @release }}
secret_store release {{ provider = {provider} }}
""",
        encoding="utf-8",
    )
    canary = str(uuid4())
    marker = tmp_path / "invocations"
    worker = tmp_path / "test worker.py"
    worker.write_text(
        "from pathlib import Path\nimport sys\n"
        f"assert sys.argv[1:5] == {[provider, 'scope', 'id', 'version']!r}\n"
        f"with Path({str(marker)!r}).open('a') as f: f.write('called\\n')\n"
        f"print({canary!r}); print({canary!r}, file=sys.stderr)\n",
        encoding="utf-8",
    )
    profile = tmp_path / "profile.json"
    config = {
        "schema": 1,
        "effects": ["read_secret"],
        "secretAccess": {
            "python": sys.executable,
            "worker": str(worker),
            "stores": {
                "release": {
                    "provider": provider,
                    "grants": {
                        "canary": {
                            "definition": str(definition),
                            "workflow": "read_fixture",
                            "step": "1",
                            "scope": "scope",
                            "identifier": "id",
                            "version": "version",
                            "consumer": sys.executable,
                        }
                    },
                }
            },
        },
    }
    profile.write_text(json.dumps(config), encoding="utf-8")
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    for args in [
        ("check",),
        ("plan", "read_fixture", "--json"),
        ("doctor", "read_fixture", "--json"),
    ]:
        result = cli(*args, "--file", definition)
        assert result.returncode == 0, result.stderr
        assert canary not in result.stdout + result.stderr

    assert (
        "Unknown public input: canary"
        in cli(
            "run", "read_fixture", "--file", definition, "--input", f"canary={canary}"
        ).stderr
    )
    assert (
        "denies the selected secret consumer"
        in cli("run", "denied", "--file", definition, "--out", "denied-run").stderr
    )
    assert not marker.exists()
    result = cli("run", "read_fixture", "--file", definition, "--out", "read-run")
    assert result.returncode == 0, result.stderr
    assert canary not in result.stdout + result.stderr
    assert marker.read_text(encoding="utf-8").splitlines() == ["called"]
    assert not list((tmp_path / "read-run").rglob("*"))

    worker.write_text(
        worker.read_text(encoding="utf-8") + "raise SystemExit(2)\n", encoding="utf-8"
    )
    result = cli("run", "read_fixture", "--file", definition, "--out", "failed-run")
    assert result.returncode == 3
    assert (
        result.stderr.strip()
        == "Secret retrieval failed or the secret provider is unavailable"
    )
    assert canary not in result.stdout + result.stderr
    assert not list((tmp_path / "failed-run").rglob("*"))


@pytest.mark.parametrize(
    ("marker", "diagnostic"),
    [
        ("${}", "invalid interpolation"),
        ("${a.b.c}", "invalid interpolation"),
        ("${a b}", "invalid interpolation"),
        ("${unfinished", "unclosed interpolation"),
        ("${other}", "unknown variable 'other'"),
        ("${vault_input}", "secret input 'vault_input'"),
        ("${destination}", "cannot interpolate"),
    ],
)
def test_interpolation_diagnostics_precede_workflow_effects(
    tmp_path, cli, marker, diagnostic
):
    source = (
        "\ufeff# Café\r\nformat 2\r\n"
        'engine unreal { project = "Missing.uproject" }\r\n'
        'store qa { provider = directory path = "artifacts/qa" }\r\n'
        "let destination = @qa\r\n"
        "secret_store vault { provider = azure_key_vault }\r\n"
        "secret vault_input { store = @vault }\r\n"
        "pipeline qa { consume_secret { input = @vault_input } "
        f'let label = "été/{marker}" }}\r\n'
    ).encode("utf-8")
    (tmp_path / "Build.dh").write_bytes(source)
    byte = source.index(marker.encode()) + 1
    for args in (("check",), ("run", "qa", "--out", "forbidden")):
        result = cli(*args)
        assert result.returncode == 2
        assert f"Build.dh: byte {byte}:" in result.stderr
        assert diagnostic in result.stderr

    assert not (tmp_path / "forbidden").exists()
    assert not (tmp_path / ".darkhephy").exists()


def test_interpolation_defaults_cycles_and_offline_required_input(
    tmp_path, cli, monkeypatch
):
    definition = tmp_path / "Build.dh"
    source = """format 2
parameter major { type = integer source = env("CI_BUILD_MAJOR") }
parameter version { type = string default = "${major}.2" }
let pin = "${version}"
engine unreal { project = "Absent.uproject" }
environment studio { tool python { version = $pin } }
pipeline smoke { environment = @studio validate }
"""
    definition.write_text(source, encoding="utf-8")
    monkeypatch.delenv("CI_BUILD_MAJOR", raising=False)
    assert cli("check").returncode == 0
    for command in ("doctor", "plan", "run"):
        assert "missing required input 'major'" in cli(command, "smoke").stderr

    monkeypatch.setenv("CI_BUILD_MAJOR", "invalid")
    assert cli("check").returncode == 0
    assert "invalid input 'major'" in cli("plan", "smoke").stderr
    assert cli("check", "--input", "major=3").returncode == 0

    definition.write_text(
        source.replace('default = "${major}.2"', 'default = "${pin}"'), encoding="utf-8"
    )
    result = cli("check", "--input", "version=3.2")
    assert "cyclic variable binding: pin -> version -> pin" in result.stderr


@pytest.mark.parametrize(
    ("field", "value", "diagnostic"),
    [
        ('tool python { version = "${part}.2" }', "x", "expected a version"),
        (
            'pipeline compile { build { target = "Game${part}" } }',
            "!",
            "invalid build target",
        ),
        ('engine unreal { project = "${part}" }', "", "expected a project path"),
        (
            'engine unreal { project = "Game.uproject" scenes = { map = "/Game/${part}" } }',
            "Map+Other",
            "Invalid or unsupported Unreal package ID",
        ),
    ],
)
def test_check_validates_concrete_interpolated_fields(
    tmp_path, cli, field, value, diagnostic
):
    source = "format 2\nparameter part { type = string }\n"
    if not field.startswith("engine"):
        source += 'engine unreal { project = "Game.uproject" }\n'

    if field.startswith("tool"):
        field = "environment studio { " + field + " }"

    (tmp_path / "Build.dh").write_text(source + field + "\n", encoding="utf-8")
    assert cli("check").returncode == 0
    result = cli("check", "--input", f"part={value}")
    assert result.returncode == 2
    assert "Build.dh: byte " in result.stderr
    assert diagnostic in result.stderr


@pytest.mark.parametrize(
    ("declaration", "message"),
    [
        ('import "${name}.dh" as settings', "expected a literal string"),
        (
            'parameter name { type = string source = env("${name}") }',
            "expected a literal string",
        ),
        ('secret_store vault { provider = "${name}" }', "expected a secret provider"),
    ],
)
def test_interpolation_is_rejected_in_structural_fields(
    tmp_path, cli, declaration, message
):
    (tmp_path / "Build.dh").write_text(
        f'format 2\n{declaration}\nengine unreal {{ project = "Game.uproject" }}\n',
        encoding="utf-8",
    )
    result = cli("check")
    assert result.returncode == 2
    assert message in result.stderr


def test_templates_respect_module_privacy_and_report_the_original_file(tmp_path, cli):
    (tmp_path / "first.dh").write_text(
        'format 2\nlet helper = "private"\n', encoding="utf-8"
    )
    module = (
        '\ufeff# Québec\r\nformat 2\r\nimport "first.dh" as first\r\n'
        'export let label = "été/${first.helper}"\r\n'
    ).encode("utf-8")
    (tmp_path / "second.dh").write_bytes(module)
    (tmp_path / "Build.dh").write_text(
        'format 2\nimport "second.dh" as second\nengine unreal { project = "${second.label}" }\n',
        encoding="utf-8",
    )
    result = cli("check")
    assert result.returncode == 2
    assert f"second.dh: byte {module.index(b'${') + 1}: " in result.stderr
    assert "is private in module 'first'" in result.stderr


def test_shipped_interpolated_drop_checks_publication_containment(
    tmp_path, cli, monkeypatch
):
    sample = ROOT / "examples" / "interpolated-drop" / "Build.dh"
    (tmp_path / "Build.dh").write_bytes(sample.read_bytes())
    assert cli("check").returncode == 0
    assert (
        cli(
            "check", "--input", "branch=preview", "--input", "build_number=42"
        ).returncode
        == 0
    )

    for branch in ("../outside", r"mixed\slash", "CON", "invalid:drive"):
        result = cli("check", "--input", f"branch={branch}")
        assert result.returncode == 2
        assert "Build.dh: byte " in result.stderr

    branch = "${missing}$(literal)"
    allowed = tmp_path / "artifacts" / branch
    allowed.mkdir(parents=True)
    profile = tmp_path / "profile.json"
    monkeypatch.setenv("DARKHEPHY_PROFILE", str(profile))
    profile.write_text(
        json.dumps(
            {
                "schema": 1,
                "effects": ["publish"],
                "stores": {"qa": {"allowedRoot": str(allowed)}},
            }
        ),
        encoding="utf-8",
    )
    assert cli("check", "--input", f"branch={branch}").returncode == 0
    result = cli("check", "--input", "branch=elsewhere")
    assert result.returncode == 2
    assert "outside the allowed root" in result.stderr
    assert not (allowed / "1").exists()
    assert not (tmp_path / "outside").exists()
    assert not (tmp_path / ".darkhephy").exists()
