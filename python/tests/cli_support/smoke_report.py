"""Small UE Automation report fixtures based on the installed controller schema."""

import json

RUNNING_ONE = b"[2026.12.10-20.52.41:471][158]LogAutomationCommandLine: Display: Running 1 Automation Tests\r\n"


def smoke_result(state="Success", warnings=0, errors=0):
    return {
        "testDisplayName": "Channel",
        "fullTestPath": "HarborGame.Runtime.Channel",
        "state": state,
        "warnings": warnings,
        "errors": errors,
        "entries": [],
    }


def smoke_report():
    return {
        "devices": [],
        "reportCreatedOn": "2026.12.10-20.52.41",
        "totalDuration": 0.125,
        "succeeded": 1,
        "succeededWithWarnings": 0,
        "failed": 0,
        "notRun": 0,
        "inProcess": 0,
        "tests": [smoke_result()],
    }


def encode_report(report):
    return json.dumps(report, ensure_ascii=False).encode("utf-8-sig")
