"""Shared identities and thresholds for engineering quality checks."""

from dataclasses import dataclass
from enum import StrEnum
import json


class Rule(StrEnum):
    FILE = "file-lines"
    SPAN = "function-lines"
    COMPLEXITY = "complexity"
    NESTING = "nesting"
    DUPLICATE = "duplicate"
    INCLUDE = "include-edge"
    REFERENCE = "project-edge"
    PRIVATE = "private-header"
    VISIBILITY = "project-visibility"
    ESCAPE = "include-escape"
    UNRESOLVED = "unresolved-dependency"
    INCLUDE_CYCLE = "include-cycle"
    PROJECT_CYCLE = "project-cycle"
    OS = "native-platform"
    PROVIDER = "concrete-provider"
    ARCHIVE = "archive-ownership"


LIMITS = {
    Rule.FILE: (300, 600),
    Rule.SPAN: (40, 100),
    Rule.COMPLEXITY: (10, 15),
    Rule.NESTING: (3, 4),
}
DUPLICATE_TOKENS = 65
DUPLICATE_LINES = 8


@dataclass(frozen=True)
class Finding:
    rule: Rule
    path: str
    line: int
    subject: str
    value: int = 1
    detail: str = ""

    @property
    def key(self):
        return json.dumps([self.rule, self.path, self.subject], ensure_ascii=False)

    def diagnostic(self):
        return f"{self.path}:{self.line}: {self.rule} {self.subject} ({self.value}) {self.detail}".rstrip()
