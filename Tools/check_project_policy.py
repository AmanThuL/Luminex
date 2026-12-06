#!/usr/bin/env python3
"""Check repository documentation, identity, change-message and workflow-runner policy."""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote


ROOT = Path(__file__).resolve().parents[1]
SKIP_PARTS = {".git", "build", "ThirdParty"}
SKIP_PREFIXES = (("Assets", "Fetched"),)
STATUS_DIRS = {"architecture", "conventions", "decisions", "guides", "research", "roadmap"}
TRACKING_DIRS = (("docs", "milestones"), ("docs", "plans"))
MACHINE_SCAN_SKIP_PREFIXES = (("RojoRHI",), ("ThirdParty",))
ALLOWLIST_PATH = Path("Tools") / "public_text_allowlist.txt"
LINE_BUDGETS = {
    "AGENTS.md": 250,
    "README.md": 250,
    "docs/architecture/": 300,
    "docs/conventions/": 300,
    "docs/guides/": 300,
    "docs/roadmap.md": 300,
    "docs/roadmap/": 300,
}
HOME_PATH = re.compile(
    r"(?i)(?:/" + r"Users/[^/\s`]+|/" + r"home/[^/\s`]+|[A-Z]:\\Users\\[^\\\s`]+)"
)
# A web host ends the text before an account path only when it starts at a URL boundary: the start
# of the text, whitespace, an opening quote or bracket, or "http://" or "https://". A web scheme
# accepts any host; without one only the bare host github.com is exempt, so "README.md",
# "Build.app" and "notes.me" stay paths, and other schemes such as file:// and smb:// are never
# exempt.
URL_HOST_BEFORE = re.compile(
    r"(?:(?P<scheme>https?://)[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*|[\s(<\[\"'`]github\.com)(?::\d+)?$",
    re.IGNORECASE,
)
PRIVATE_DENY_FILE: Path | None = None  # None resolves to the shared git directory's deny file
PRIVATE_DENY_NAME = Path("info") / "lmx-private-deny.txt"
MACHINE_PATTERNS = (
    # Bracketed letters keep this file from matching its own patterns.
    ("hardware model name", re.compile(
        r"(?i)(?<![A-Za-z0-9])(?:mac[\s_-]?(?:min[i]|studi[o]|pr[o])"
        r"|macboo[k](?:[\s_-]?(?:pr[o]|ai[r]))?|iMa[c])(?![A-Za-z0-9])")),
    ("hardware model identifier", re.compile(
        r"(?i)(?<![A-Za-z0-9])(?:Ma[c]|Macmin[i]|MacBoo[k](?:Pr[o]|Ai[r])|iMa[c]|MacPr[o])\d+,\d+\b")),
    ("macOS patch version", re.compile(
        r"(?i)\bmacos(?:\s+[A-Za-z]+)?\s+\d+\.\d+(?:\.\d+)?(?:\s*\([0-9A-Za-z]+\))?")),
    ("OS product version", re.compile(r"(?i)\bProductVersio[n]\s*[:=]\s*\d+\.\d+")),
    ("OS build number", re.compile(r"(?i)\bbuild(?:version)?\s*[:=]?\s*\d{2}[A-Z]\d{1,5}[a-z]?\b")),
    ("cloud-storage file id", re.compile(r"(?<![\w-])1[\w-]{32}(?![\w-])")),
    ("cloud-storage url", re.compile(r"(?i)\b(?:driv[e]|doc[s])\.google\.com\b")),
    ("local hostname", re.compile(r"(?i)\b[a-z0-9][a-z0-9-]*\.local(?![a-z0-9_-]|\.[a-z])")),
    ("IPv4 address", re.compile(r"\b(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)\b")),
)
MARKDOWN_LINK = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
STATUS_FIELD = re.compile(
    r"(?im)^\s*(?:[-*]\s*)?(?:\*\*)?status(?:\*\*)?\s*:(?:\*\*)?\s*(.+)$"
)
STATUS_PREFIXES = ("proposed", "accepted", "in progress", "implemented", "frozen", "closed")
PROCESS_PATTERNS = (
    re.compile(r"(?i)\b(?:m\d+(?:\.\d+)?\s+)?task\s*#?\d+\b"),
    re.compile(r"(?i)\breview(?:er)?[- ](?:finding|request|round)\b"),
    re.compile(r"(?i)\b(?:prompt|agent|subagent|backlog)\b"),
    re.compile(r"(?i)\b(?:opus|sonnet|haiku|fable)\b"),
    re.compile(r"(?i)\b(?:work[- ]item|plan[- ](?:checkbox|completion|amendment))\b"),
    re.compile(r"(?i)\b(?:as requested|per the prompt|controller resolution)\b"),
)
PROCESS_ROOTS = ("xmake/", "Source/", "Shaders/", "Tests/", "Tools/GpuDebug/", "Tools/Bench/", "Benchmarks/")
COMMIT_SUBJECT = re.compile(
    r"^(?:rhi|metal|render|shader|scene|asset|engine|editor|app|core|tool|build|ci|docs|test|spike): "
    r"[a-z0-9]"
)
NON_IMPERATIVE_START = re.compile(
    r"(?i)^[^:]+:\s+(?:added|changed|created|documented|fixed|implemented|made|moved|"
    r"refactored|removed|renamed|updated)\b"
)
PUBLIC_COPY = {Path("README.md")}
PUBLIC_PLANNING_LANGUAGE = re.compile(r"(?i)\bmilestones?\b|\bM\d+(?:\.\d+)?\b")
PUBLIC_UNSHIPPED_BACKEND = re.compile(r"(?i)\b(?:D3D12|Direct3D\s*12|Vulkan)\b")
WORKFLOWS = (".github", "workflows")
SELF_HOSTED = re.compile(r"(?i)self-hosted")


def git(*args: str) -> str:
    result = subprocess.run(
        ["git", *args], cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or f"git {' '.join(args)} failed")
    return result.stdout


def repository_files() -> list[Path]:
    names = git("ls-files", "--cached", "--others", "--exclude-standard", "-z").split("\0")
    files: list[Path] = []
    for name in names:
        if not name:
            continue
        path = Path(name)
        if any(part in SKIP_PARTS for part in path.parts):
            continue
        if any(path.parts[: len(prefix)] == prefix for prefix in SKIP_PREFIXES):
            continue
        full = ROOT / path
        if full.is_file():
            files.append(path)
    return sorted(files)


def read_text(path: Path) -> str | None:
    full = ROOT / path
    data = full.read_bytes()
    if b"\0" in data:
        return None
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return None


def author_identity_tokens() -> set[str]:
    """Derive private deny tokens in memory; never serialize author metadata."""
    raw = git("log", "--all", "--format=%an%x00%ae%x00")
    fields = [field.strip() for field in raw.split("\0") if field.strip()]
    tokens: set[str] = set()
    for index in range(0, len(fields) - 1, 2):
        name, email = fields[index], fields[index + 1]
        if len(name) >= 4:
            tokens.add(name.casefold())
        for word in re.findall(r"[A-Za-z][A-Za-z0-9_-]+", name):
            if len(word) >= 4:
                tokens.add(word.casefold())
        local = email.partition("@")[0]
        if len(local) >= 4 and not local.isdigit():
            tokens.add(local.casefold())
    return tokens


def home_path_match(text: str) -> re.Match[str] | None:
    """First home-directory path, ignoring a path segment that follows a web host."""
    for match in HOME_PATH.finditer(text):
        # The sentinel space makes the start of the whole text a boundary, never a slice edge.
        before = text[max(0, match.start() - 255):match.start()]
        host = URL_HOST_BEFORE.search((" " + before) if match.start() <= 255 else before)
        if host:
            continue
        return match
    return None


def line_number(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def identity_findings(text: str, tokens: set[str]) -> list[tuple[int, str]]:
    """Return (line, kind) for the first author token and the first home path in text."""
    findings: list[tuple[int, str]] = []
    folded = text.casefold()
    for token in sorted(tokens, key=len, reverse=True):
        match = re.search(rf"(?<![\w]){re.escape(token)}(?![\w])", folded)
        if match:
            findings.append((line_number(text, match.start()), "author identity outside metadata"))
            break
    match = home_path_match(text)
    if match:
        findings.append((line_number(text, match.start()), "absolute home path"))
    return findings


def check_identity(files: list[Path], errors: list[str]) -> None:
    tokens = author_identity_tokens()
    for path in files:
        folded_path = path.as_posix().casefold()
        if any(
            re.search(rf"(?<![\w]){re.escape(token)}(?![\w])", folded_path)
            for token in tokens
        ):
            errors.append(f"{path}: author identity in repository-relative path")
        text = read_text(path)
        if text is None:
            continue
        for number, kind in identity_findings(text, tokens):
            errors.append(f"{path}:{number}: {kind}")


def private_deny_path() -> Path:
    """The deny file lives in the shared git directory, so worktrees find the same one."""
    if PRIVATE_DENY_FILE is not None:
        return PRIVATE_DENY_FILE
    return ROOT / git("rev-parse", "--git-common-dir").strip() / PRIVATE_DENY_NAME


def private_deny_tokens() -> set[str]:
    """Literal tokens from the untracked deny file, casefolded; absent file means none."""
    path = private_deny_path()
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except FileNotFoundError:
        return set()
    except UnicodeDecodeError:
        raise RuntimeError(f"deny file {path} is not UTF-8 text") from None
    return {line.strip().casefold() for line in lines if line.strip()}


_DENY_PATTERN_CACHE: dict[Path | None, re.Pattern[str] | None] = {}


def reset_private_deny_cache() -> None:
    """Forget the deny file contents so the next scan rereads them."""
    _DENY_PATTERN_CACHE.clear()


def private_deny_pattern() -> re.Pattern[str] | None:
    """One pattern matching any deny token as a whole word, built once per run."""
    key = PRIVATE_DENY_FILE
    if key not in _DENY_PATTERN_CACHE:
        tokens = private_deny_tokens()
        _DENY_PATTERN_CACHE[key] = re.compile(
            r"(?<![A-Za-z0-9_])(?:" + "|".join(re.escape(t) for t in sorted(tokens)) + r")(?![A-Za-z0-9_])",
            re.IGNORECASE,
        ) if tokens else None
    return _DENY_PATTERN_CACHE[key]


def machine_findings(text: str) -> list[tuple[int, str]]:
    """Return (line, kind) for machine, network and private-deny strings; never the match."""
    findings: list[tuple[int, str]] = []
    for kind, pattern in MACHINE_PATTERNS:
        for match in pattern.finditer(text):
            findings.append((line_number(text, match.start()), kind))
    deny = private_deny_pattern()
    if deny:
        for number, line in enumerate(text.splitlines(), 1):
            if deny.search(line):
                findings.append((number, "private deny token"))
    return sorted(findings)


def public_text_findings(path: Path) -> list[tuple[int, str]]:
    """Scan a file anywhere on disk with the identity and machine checks."""
    try:
        text = path.read_bytes().decode("utf-8")
    except UnicodeDecodeError:
        raise RuntimeError(f"{path}: not UTF-8 text") from None
    if "\0" in text:
        raise RuntimeError(f"{path}: not UTF-8 text")
    return sorted(identity_findings(text, author_identity_tokens()) + machine_findings(text))


def check_commit_messages(commit_range: str | None, errors: list[str]) -> None:
    if not commit_range:
        return
    tokens = author_identity_tokens()
    records = git("log", "--format=%H%x00%B%x00", commit_range).split("\0")
    for index in range(0, len(records) - 1, 2):
        oid, body = records[index].strip(), records[index + 1]
        if not oid:
            continue
        folded = body.casefold()
        if any(re.search(rf"(?<![\w]){re.escape(token)}(?![\w])", folded) for token in tokens):
            errors.append(f"commit {oid[:12]}: author identity appears in message")
        if home_path_match(body):
            errors.append(f"commit {oid[:12]}: absolute home path appears in message")
        subject = body.splitlines()[0] if body.splitlines() else ""
        if not COMMIT_SUBJECT.match(subject):
            errors.append(f"commit {oid[:12]}: subject must use '<scope>: <lowercase outcome>'")
        if NON_IMPERATIVE_START.match(subject):
            errors.append(f"commit {oid[:12]}: subject outcome must use imperative mood")
        if len(subject) > 72:
            errors.append(f"commit {oid[:12]}: subject exceeds 72 characters")
        if re.match(r"(?i)^(?:wip|fixup!|squash!)", subject):
            errors.append(f"commit {oid[:12]}: unpublished-work marker in subject")
        if any(pattern.search(body) for pattern in PROCESS_PATTERNS):
            errors.append(f"commit {oid[:12]}: implementation-history narration in message")


def check_markdown(files: list[Path], errors: list[str]) -> None:
    markdown = [path for path in files if path.suffix.lower() == ".md"]
    for path in markdown:
        text = read_text(path) or ""
        for match in MARKDOWN_LINK.finditer(text):
            target = match.group(1).strip().split(maxsplit=1)[0].strip("<>")
            if target.startswith(("#", "http://", "https://", "mailto:")):
                continue
            target = unquote(target.split("#", 1)[0])
            resolved = (ROOT / path.parent / target).resolve()
            try:
                resolved.relative_to(ROOT)
            except ValueError:
                errors.append(
                    f"{path}:{line_number(text, match.start())}: link escapes repository: {target}"
                )
                continue
            if not resolved.exists():
                errors.append(
                    f"{path}:{line_number(text, match.start())}: broken local link: {target}"
                )

        if path == Path("docs/roadmap.md") or (
            len(path.parts) >= 3 and path.parts[0] == "docs" and path.parts[1] in STATUS_DIRS
        ):
            status = STATUS_FIELD.search("\n".join(text.splitlines()[:30]))
            if not status:
                errors.append(f"{path}: missing status field in first 30 lines")
            else:
                value = status.group(1).strip().casefold()
                valid = any(
                    value == prefix or value.startswith((prefix + " ", prefix + "("))
                    for prefix in STATUS_PREFIXES
                ) or value.startswith("superseded by ")
                if not valid:
                    errors.append(f"{path}: unsupported document status: {status.group(1).strip()}")


def check_tracking_paths(files: list[Path], errors: list[str]) -> None:
    """Refuse the retired milestone and plan folders; milestone state lives on the project board."""
    for path in files:
        if any(path.parts[: len(prefix)] == prefix for prefix in TRACKING_DIRS):
            errors.append(f"{path}: milestone tracking lives on the project board, not in docs/")


def parse_allowlist(text: str) -> tuple[dict[tuple[str, str], int], list[str]]:
    """Return {(path, kind): line} and malformed-line errors for `<path>\\t<kind>\\t<reason>` rows."""
    entries: dict[tuple[str, str], int] = {}
    errors: list[str] = []
    for number, line in enumerate(text.splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) != 3 or not all(field.strip() for field in fields):
            errors.append(
                f"{ALLOWLIST_PATH}:{number}: malformed allowlist entry; "
                "expected <repo path>, <kind> and <reason> separated by tabs"
            )
            continue
        key = (fields[0].strip(), fields[1].strip())
        if key in entries:
            errors.append(
                f"{ALLOWLIST_PATH}:{number}: duplicate allowlist entry: {key[0]} ({key[1]}) "
                f"repeats line {entries[key]}"
            )
            continue
        entries[key] = number
    return entries, errors


def check_machine_strings(files: list[Path], errors: list[str]) -> None:
    """Flag machine, network and private-deny strings in tracked text unless allowlisted.

    A finding is allowed only when its (path, kind) pair is listed in the allowlist file, and a
    listed pair that matches no finding is itself an error, so the file cannot go stale.
    """
    try:
        allow_text = (ROOT / ALLOWLIST_PATH).read_text(encoding="utf-8")
    except FileNotFoundError:
        allow_text = ""
    allowed, allow_errors = parse_allowlist(allow_text)
    errors.extend(allow_errors)
    used: set[tuple[str, str]] = set()
    for path in files:
        if any(path.parts[: len(prefix)] == prefix for prefix in MACHINE_SCAN_SKIP_PREFIXES):
            continue
        text = read_text(path)
        if text is None:
            continue
        reported: set[str] = set()
        for number, kind in machine_findings(text):
            key = (path.as_posix(), kind)
            if key in allowed:
                used.add(key)
            elif kind not in reported:
                reported.add(kind)
                errors.append(f"{path}:{number}: {kind}")
    for (name, kind), number in sorted(allowed.items()):
        if (name, kind) not in used:
            errors.append(f"{ALLOWLIST_PATH}:{number}: stale allowlist entry: {name} ({kind})")


def check_line_budgets(files: list[Path], errors: list[str]) -> None:
    for path in files:
        text = read_text(path)
        if text is None:
            continue
        name = path.as_posix()
        for prefix, budget in LINE_BUDGETS.items():
            if name == prefix or (prefix.endswith("/") and name.startswith(prefix)):
                lines = len(text.splitlines())
                if lines > budget:
                    errors.append(f"{path}: {lines} lines exceeds {budget}-line budget")
                break


def semantic_cpp_code(text: str) -> tuple[str, list[int]] | None:
    """Return nonliteral, nondirective C++ code with offsets into the original source."""
    # C++ splices physical lines before recognizing comments or directives. Keep the
    # source offsets so the final narration scan still sees every original character.
    splice = re.compile(r"\\[ \t\v\f]*\r?\n")
    offsets: list[int] = []
    start = 0
    for match in splice.finditer(text):
        offsets.extend(range(start, match.start()))
        start = match.end()
    offsets.extend(range(start, len(text)))
    logical = "".join(text[index] for index in offsets)

    lexemes = re.compile(
        r'(?P<comment>//[^\n]*|/\*[\s\S]*?(?:\*/|\Z))'
        # Consume preprocessing numbers so digit separators cannot open character literals.
        r"|\b[0-9](?:[eEpP][+-]|[\w.]|'[\w])*"
        r'|(?P<raw>(?:u8|u|U|L)?R"(?P<delimiter>[^ ()\\\t\r\n]{0,16})'
        r'\([\s\S]*?(?:\)(?P=delimiter)"|\Z))'
        r'|(?:u8|u|U|L)?"(?:\\(?:[\s\S]|\Z)|[^"\\])*(?:"|\Z)'
        r"|(?:u8|u|U|L)?'(?:\\(?:[\s\S]|\Z)|[^'\\])*(?:'|\Z)",
    )
    code = list(logical)
    for match in lexemes.finditer(logical):
        start, end = match.span()
        if match.group("raw") is not None:
            # Raw strings restore splices in their bodies. Fail closed if that could
            # change the apparent terminator in this bounded lexical recognition.
            if splice.search(text[offsets[start]:offsets[end - 1] + 1]):
                return None
        # A block comment's embedded newlines cannot end a directive. Line comments
        # leave their terminating newline outside the matched span.
        replacement = " " if match.group("comment") is not None else "@"
        code[start:end] = replacement * (end - start)

    # Comments are whitespace before directive recognition, including a prefix before
    # either spelling of '#'. Directives and literals remain distinct barriers.
    code = re.sub(
        r"(?:#|%:)[^\n]*",
        lambda match: "!" * len(match.group(0)),
        "".join(code),
        flags=re.MULTILINE,
    )
    return code, offsets


def mask_session_actor_copy(text: str) -> str:
    """Mask the actor identifiers and visible labels permitted in App C++ code."""
    parsed = semantic_cpp_code(text)
    if parsed is None:
        return text
    code, offsets = parsed
    masked = list(text)

    def mask_span(start: int, end: int) -> None:
        for index in offsets[start:end]:
            masked[index] = " "

    declaration = re.compile(
        r"\benum\s+class\s+Actor\s*\{\s*Operator\s*,\s*System\s*,\s*"
        r"(?P<actor>Agent)\s*,?\s*\}\s*;"
    )
    for match in declaration.finditer(code):
        mask_span(*match.span("actor"))
    for match in re.finditer(r"\bActor\s*::\s*(?P<actor>Agent)\b", code):
        mask_span(*match.span("actor"))
    for match in re.finditer(r"@+", code):
        start, end = match.span()
        literal = "".join(text[index] for index in offsets[start:end])
        if literal in ('"Agent"', '"Agent · working"'):
            mask_span(start, end)
    return "".join(masked)


def check_process_narration(files: list[Path], errors: list[str]) -> None:
    for path in files:
        name = path.as_posix()
        if not (name == "xmake.lua" or name.startswith(PROCESS_ROOTS)):
            continue
        text = read_text(path)
        if text is None:
            continue
        if name.startswith(("Source/App/", "Tests/App/")) and path.suffix in (".h", ".cpp"):
            text = mask_session_actor_copy(text)
        reported_lines: set[int] = set()
        for pattern in PROCESS_PATTERNS:
            for match in pattern.finditer(text):
                line = line_number(text, match.start())
                if line in reported_lines:
                    continue
                reported_lines.add(line)
                errors.append(
                    f"{path}:{line}: implementation-history narration"
                )


def check_public_copy(files: list[Path], errors: list[str]) -> None:
    for path in files:
        if path not in PUBLIC_COPY:
            continue
        text = read_text(path)
        if text is None:
            continue
        for pattern, description in (
            (PUBLIC_PLANNING_LANGUAGE, "internal milestone language"),
            (PUBLIC_UNSHIPPED_BACKEND, "unimplemented backend"),
        ):
            match = pattern.search(text)
            if match:
                errors.append(f"{path}:{line_number(text, match.start())}: {description} in public copy")


def check_workflow_runners(files: list[Path], errors: list[str]) -> None:
    """Reject every workflow line that names a self-hosted runner, comments included.

    The repository is public, so a fork's pull request runs its workflows; a self-hosted runner
    would run that code on the project's own machines. The scan is for the word, not for
    `runs-on`, so a label list, a string, an expression, a matrix value or a `labels:` object all
    match. GitHub reads runner labels case-insensitively, and so does the scan.
    """
    for path in files:
        if path.parts[: len(WORKFLOWS)] != WORKFLOWS:
            continue
        text = read_text(path)
        if text is None:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            if SELF_HOSTED.search(line):
                errors.append(f"{path}:{number}: names a self-hosted runner")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument(
        "--commits",
        default=os.environ.get("POLICY_COMMIT_RANGE"),
        help="git revision or range whose message text is checked; author fields are ignored",
    )
    group.add_argument(
        "--public-text",
        nargs="+",
        metavar="FILE",
        type=Path,
        help="scan these files, wherever they live, for identity, home-path and machine strings",
    )
    return parser.parse_args()


def run_public_text(paths: list[Path]) -> int:
    failed = 0
    try:
        for path in paths:
            for number, kind in public_text_findings(path):
                print(f"{path}:{number}: {kind}", file=sys.stderr)
                failed += 1
    except (OSError, RuntimeError) as exc:
        print(f"public text scan could not run: {exc}", file=sys.stderr)
        return 2
    if failed:
        print(f"public text scan failed with {failed} finding(s)", file=sys.stderr)
        return 1
    print(f"public text scan passed ({len(paths)} files checked)")
    return 0


def main() -> int:
    reset_private_deny_cache()
    args = parse_args()
    if args.public_text:
        return run_public_text(args.public_text)
    errors: list[str] = []
    try:
        files = repository_files()
        check_identity(files, errors)
        check_tracking_paths(files, errors)
        check_machine_strings(files, errors)
        check_commit_messages(args.commits, errors)
        check_markdown(files, errors)
        check_line_budgets(files, errors)
        check_process_narration(files, errors)
        check_public_copy(files, errors)
        check_workflow_runners(files, errors)
    except (OSError, RuntimeError) as exc:
        print(f"policy check could not run: {exc}", file=sys.stderr)
        return 2

    if errors:
        for error in errors:
            print(f"error: {error}", file=sys.stderr)
        print(f"project policy failed with {len(errors)} error(s)", file=sys.stderr)
        return 1
    print(f"project policy passed ({len(files)} repository files checked)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
