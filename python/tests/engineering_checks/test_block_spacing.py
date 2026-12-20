import subprocess
import sys
from pathlib import Path


def test_control_chains_and_nested_blocks(tmp_path):
    source = tmp_path / "sample.cpp"
    original = """void work() {
    if (ready) {
        while (running) {
            next();
        }
        finish();
    }
    else {
        stop();
    } // choice complete
    do {
        next();
    } while (running);
    finish();
}
"""
    expected = (
        original.replace("        }\n        finish", "        }\n\n        finish")
        .replace("// choice complete\n", "// choice complete\n\n")
        .replace("while (running);\n", "while (running);\n\n")
    )
    source.write_text(original)
    tool = Path(__file__).resolve().parents[2] / "formatting/block_spacing.py"
    command = [sys.executable, str(tool), str(source)]
    assert subprocess.run(command).returncode == 1
    subprocess.run([*command, "--fix"], check=True)
    assert source.read_text() == expected
    subprocess.run(command, check=True)
    first_fix = source.read_bytes()
    subprocess.run([*command, "--fix"], check=True)
    assert source.read_bytes() == first_fix
