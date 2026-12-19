"""Compare independently measured debt with the reviewed register on main."""

from collections import defaultdict
from datetime import date
from enum import StrEnum
import json
import re


class Disposition(StrEnum):
    NEW = "new finding"
    INCREASED = "increased finding"
    STALE = "stale or inaccurate inventory"
    EXPIRED = "expired exception"
    USED = "remove resolved exception"
    RELEASE = "outstanding release debt"


def observed(findings):
    groups = defaultdict(list)
    for finding in findings:
        groups[finding.key].append(finding)

    return {key: sum(item.value for item in items) for key, items in groups.items()}


IDENTITY_PARTS = 3
EXCEPTION_FIELDS = {"expires", "reviewer", "review"}
REGISTER_FIELDS = {"value", "owner", "reason", "task", "line"}
NUMERIC_FIELDS = {"value", "line"}
REVIEW_LINK = re.compile(
    r"https://github\.com/ocarizr/dark-hephy/pull/[1-9]\d*#pullrequestreview-[1-9]\d*"
)
REVIEWER_LOGIN = re.compile(r"[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?")


def validate_entry(key, entry, fields):
    identity = json.loads(key)
    if (
        not isinstance(identity, list)
        or len(identity) != IDENTITY_PARTS
        or not all(isinstance(part, str) and part.strip() for part in identity)
    ):
        raise ValueError(f"invalid finding identity {key}")

    if not isinstance(entry, dict) or set(entry) != fields:
        raise ValueError(f"{key}: expected fields {', '.join(sorted(fields))}")

    for field in fields - NUMERIC_FIELDS:
        if not isinstance(entry[field], str) or not entry[field].strip():
            raise ValueError(f"{key}: {field} must be nonempty")

    for field in NUMERIC_FIELDS:
        if type(entry[field]) is not int or entry[field] < 1:
            raise ValueError(f"{key}: {field} must be a positive integer")


def validate_approval(key, entry):
    if date.fromisoformat(entry["expires"]).isoformat() != entry["expires"]:
        raise ValueError(f"{key}: use YYYY-MM-DD for exception expiry")

    if not REVIEWER_LOGIN.fullmatch(entry["reviewer"]) or not REVIEW_LINK.fullmatch(
        entry["review"]
    ):
        raise ValueError(
            f"{key}: record the reviewer login and repository PR review permalink"
        )


def validate_register(register, exceptions=False):
    fields = REGISTER_FIELDS | EXCEPTION_FIELDS if exceptions else REGISTER_FIELDS
    if not isinstance(register, dict):
        raise ValueError("debt register must be an object")

    for key, entry in register.items():
        validate_entry(key, entry, fields)
        if exceptions:
            validate_approval(key, entry)


def active_for(approval, value, today):
    return (
        approval is not None
        and date.fromisoformat(approval["expires"]) >= today
        and value <= approval["value"]
    )


def compare(findings, base, candidate, approvals, release, today=None):
    today = today or date.today()
    measured = observed(findings)
    expected = {}
    issues = []
    for key, value in sorted(measured.items()):
        if active_for(approvals.get(key), value, today):
            continue

        expected[key] = value
        if key not in base:
            issues.append((Disposition.NEW, key))
        elif value > base[key]["value"]:
            issues.append((Disposition.INCREASED, key))

    for key in sorted(expected.keys() | candidate.keys()):
        if expected.get(key) != candidate.get(key, {}).get("value"):
            issues.append((Disposition.STALE, key))

    if release:
        issues.extend((Disposition.RELEASE, key) for key in sorted(measured))

    return issues


def approval_issues(candidate, trusted, base_debt, current_debt, today, release):
    for key, entry in sorted(candidate.items()):
        if date.fromisoformat(entry["expires"]) < today:
            yield Disposition.EXPIRED, key

        if key in trusted and key in base_debt and key not in current_debt:
            yield Disposition.USED, key

        if release:
            yield Disposition.RELEASE, key
