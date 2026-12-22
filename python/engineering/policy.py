"""Shared identities and thresholds for engineering quality checks."""

from dataclasses import dataclass
from enum import StrEnum
import json


SYSTEM_HEADERS = set(
    """
    windows.h winhttp.h aclapi.h bcrypt.h shlobj.h sddl.h io.h fcntl.h spawn.h
    unistd.h pthread.h dlfcn.h winsock2.h ws2tcpip.h processthreadsapi.h
    securitybaseapi.h shellapi.h process.h winbase.h winreg.h ntdef.h mach/mach.h
    windows.foundation.h
""".split()
)
NATIVE_SYMBOLS = set(
    """
    _WIN32 _WIN64 _M_X64 __APPLE__ __linux__ __unix__ WINAPI HANDLE DWORD HRESULT
    HWND HINTERNET SECURITY_ATTRIBUTES STARTUPINFOW PROCESS_INFORMATION HMODULE HKEY
    BOOL LPWSTR LPCWSTR SOCKET pid_t mode_t uid_t gid_t ssize_t pthread_t
    posix_spawn_file_actions_t CreateProcessW CreateProcessA CreateFileW CloseHandle
    GetLastError WaitForSingleObject GetEnvironmentVariableW SetEnvironmentVariableW
    fork execve waitpid posix_spawn posix_spawnp dlopen LoadLibraryW WinHttpOpen
    WinHttpConnect WinHttpSendRequest TerminateProcess
""".split()
)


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
    SOURCE_LAYOUT = "source-layout"
    SOURCE_NAME = "source-name"
    PATH_COLLISION = "path-collision"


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
