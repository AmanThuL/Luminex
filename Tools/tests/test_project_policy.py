from __future__ import annotations

import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from Tools import check_project_policy as policy


class ProjectPolicyTests(unittest.TestCase):
    def setUp(self) -> None:
        policy.reset_private_deny_cache()
        self.addCleanup(policy.reset_private_deny_cache)

    def test_session_actor_allowlist_applies_across_app_code_and_tests(self) -> None:
        code = (
            "enum class Actor { Operator, System, Agent };\n"
            "Actor::Agent; Provenance::AgentApplied; ThemeRole::AccentAgentText;\n"
            'ThemeRole::ActorAgent; const char* label = "Agent";\n'
        )
        for path in ("Source/App/Model/Session/SessionLog.cpp",
                     "Tests/App/Model/Session/AppSessionLogTests.cpp"):
            with self.subTest(path=path):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([Path(path)], errors)
                self.assertEqual(errors, [])

    def test_session_actor_allowlist_does_not_hide_comments_or_other_units(self) -> None:
        for path, code in (
            ("Source/App/Model/Session/SessionLog.cpp", "// agent action\nActor::Agent;"),
            ("Tests/App/Model/Session/AppSessionLogTests.cpp", "/* Agent */ Actor::Agent;"),
            ("Source/Render/Renderer/Renderer.cpp", 'Actor::Agent; "Agent";'),
        ):
            with self.subTest(path=path, code=code):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([Path(path)], errors)
                self.assertTrue(errors)

    def test_session_actor_allowlist_does_not_apply_to_commit_subjects(self) -> None:
        errors: list[str] = []
        with (
            mock.patch.object(policy, "git", return_value="0123456789abcdef\0tool: allow agent names\0"),
            mock.patch.object(policy, "author_identity_tokens", return_value=set()),
        ):
            policy.check_commit_messages("base..head", errors)
        self.assertTrue(any("implementation-history" in error for error in errors))

    def test_read_text_accepts_utf8_without_extension_allowlist(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "scene.json").write_text('{"scene": "test"}', encoding="utf-8")
            with mock.patch.object(policy, "ROOT", root):
                self.assertEqual(policy.read_text(Path("scene.json")), '{"scene": "test"}')

    def test_read_text_skips_binary_data(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "capture.bin").write_bytes(b"capture\0payload")
            with mock.patch.object(policy, "ROOT", root):
                self.assertIsNone(policy.read_text(Path("capture.bin")))

    def test_identity_check_covers_repository_relative_paths(self) -> None:
        errors: list[str] = []
        path = Path("docs/privatehandle-notes.md")
        with (
            mock.patch.object(policy, "author_identity_tokens", return_value={"privatehandle"}),
            mock.patch.object(policy, "read_text", return_value="safe content"),
        ):
            policy.check_identity([path], errors)
        self.assertEqual(len(errors), 1)
        self.assertIn("repository-relative path", errors[0])

    def test_identity_check_covers_text_regardless_of_suffix(self) -> None:
        errors: list[str] = []
        with (
            mock.patch.object(policy, "author_identity_tokens", return_value={"privatehandle"}),
            mock.patch.object(policy, "read_text", return_value='owner = "privatehandle"'),
        ):
            policy.check_identity([Path("settings.toml")], errors)
        self.assertEqual(len(errors), 1)
        self.assertIn("outside metadata", errors[0])

    def test_machine_findings_flags(self) -> None:
        samples = {
            "desktop model": "tested on a Mac" + " mini",
            "laptop model": "tested on a Mac" + "Book Pro",
            "workstation model": "tested on a Mac" + " Studio",
            "os patch with build": "mac" + "OS 26.7 (25" + "A123)",
            "os build": "build 25" + "A12",
            "drive id": "shared as 1" + "Ab3" * 10 + "Zz",
            "local hostname": "host ci-host" + ".local",
            "ipv4": "server 10.0.0" + ".12",
            "hyphenated hostname": "Someones-Mac" + "-mini",
            "hyphenated studio": "Mac" + "-Studio",
            "hyphenated pro": "Mac" + "-Pro",
            "model identifier": "Mac16" + ",10",
            "mini identifier": "Macmini9" + ",1",
            "laptop identifier": "Mac" + "BookPro18,3",
            "sw_vers product version": "Product" + "Version: 26.7",
            "sw_vers build version": "Build" + "Version: 25" + "A123",
            "named os release": "mac" + "OS Tahoe 26.7.1",
            "drive url": "https://drive." + "google.com/file/d/x",
            "docs url": "https://docs." + "google.com/document/d/x",
        }
        for name, text in samples.items():
            with self.subTest(name):
                self.assertEqual(len(policy.machine_findings(text + "\n")), 1)

    def test_machine_findings_reports_line_and_kind_without_match(self) -> None:
        findings = policy.machine_findings("clean\nserver 10.0.0" + ".12\n")
        self.assertEqual(findings, [(2, "IPv4 address")])

    def test_local_hostname_ignores_local_file_names(self) -> None:
        for text in ("see CLAUDE.local.md", "settings.local.json is ignored", "x.local.d"):
            with self.subTest(text):
                self.assertEqual(policy.machine_findings(text), [])
        for text in ("host ci-host" + ".local.", "ssh ci-host" + ".local", "(ci-host" + ".local)"):
            with self.subTest(text):
                self.assertEqual(len(policy.machine_findings(text)), 1)

    def test_machine_findings_allows(self) -> None:
        for text in (
            "macOS 26+", "Metal 4", "M5-class device", "Apple M5 Neural Accelerators",
            "Xcode 26", "RojoRHI 1.1.0", "x1" + "a" * 32 + "y",
        ):
            with self.subTest(text):
                self.assertEqual(policy.machine_findings(text), [])

    def test_private_deny_tokens(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            deny = Path(directory) / "deny.txt"
            deny.write_text("\nSecret-Account\n\n", encoding="utf-8")
            with mock.patch.object(policy, "PRIVATE_DENY_FILE", deny):
                self.assertEqual(
                    policy.machine_findings("ok\nowner secret-ACCOUNT here"),
                    [(2, "private deny token")],
                )
                self.assertEqual(policy.machine_findings("nothing private"), [])

    def test_private_deny_token_inside_a_longer_word_is_not_flagged(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            deny = Path(directory) / "deny.txt"
            deny.write_text("zork\n", encoding="utf-8")
            with mock.patch.object(policy, "PRIVATE_DENY_FILE", deny):
                for text in ("zorkful", "unzork", "a_zork", "zork9", "zorks"):
                    with self.subTest(text):
                        self.assertEqual(policy.machine_findings(text), [])

    def test_private_deny_token_as_a_standalone_word_is_flagged(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            deny = Path(directory) / "deny.txt"
            deny.write_text("zork\n", encoding="utf-8")
            with mock.patch.object(policy, "PRIVATE_DENY_FILE", deny):
                for text in ("zork", "the Zork file", "(zork)", "zork.", "zork, then", "a-zork-b"):
                    with self.subTest(text):
                        self.assertEqual(policy.machine_findings(text), [(1, "private deny token")])

    def test_private_deny_file_is_read_once_per_run(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            deny = Path(directory) / "deny.txt"
            deny.write_text("zork\n", encoding="utf-8")
            with (
                mock.patch.object(policy, "PRIVATE_DENY_FILE", deny),
                mock.patch.object(policy, "private_deny_tokens", return_value={"zork"}) as read,
            ):
                policy.machine_findings("one")
                policy.machine_findings("two")
                self.assertEqual(read.call_count, 1)

    def test_private_deny_file_is_optional(self) -> None:
        with mock.patch.object(policy, "PRIVATE_DENY_FILE", Path("/nonexistent/deny.txt")):
            self.assertEqual(policy.machine_findings("nothing private"), [])

    def run_cli(self, files: dict[str, bytes], deny: Path | None = None) -> tuple[int, str]:
        with tempfile.TemporaryDirectory() as directory:
            paths = []
            for name, data in files.items():
                path = Path(directory) / name
                if data is not None:
                    path.write_bytes(data)
                paths.append(str(path))
            err = io.StringIO()
            with (
                mock.patch.object(policy, "author_identity_tokens", return_value=set()),
                mock.patch.object(policy, "PRIVATE_DENY_FILE", deny or Path(directory) / "none.txt"),
                mock.patch.object(sys, "argv", ["check_project_policy.py", "--public-text", *paths]),
                mock.patch.object(sys, "stderr", err),
                mock.patch.object(sys, "stdout", io.StringIO()),
            ):
                return policy.main(), err.getvalue()

    def run_public_text(self, text: str) -> int:
        return self.run_cli({"draft.md": text.encode("utf-8")})[0]

    def test_public_text_cli_rejects_home_path(self) -> None:
        self.assertEqual(self.run_public_text("see /" + "Users/someone/notes\n"), 1)

    def test_public_text_cli_accepts_clean_file(self) -> None:
        self.assertEqual(self.run_public_text("A clean draft about Metal 4.\n"), 0)

    def test_public_text_cli_fails_closed_on_utf16(self) -> None:
        data = ("see /" + "Users/someone/notes\n").encode("utf-16")
        code, err = self.run_cli({"draft.md": data})
        self.assertEqual(code, 2)
        self.assertIn("not UTF-8 text", err)

    def test_public_text_cli_fails_closed_on_invalid_utf8(self) -> None:
        self.assertEqual(self.run_cli({"draft.md": b"caf\xe9 /" + b"Users/someone"})[0], 2)

    def test_public_text_cli_exits_2_on_missing_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            missing = str(Path(directory) / "absent.md")
            with (
                mock.patch.object(policy, "author_identity_tokens", return_value=set()),
                mock.patch.object(sys, "argv", ["check_project_policy.py", "--public-text", missing]),
                mock.patch.object(sys, "stderr", io.StringIO()),
                mock.patch.object(sys, "stdout", io.StringIO()),
            ):
                self.assertEqual(policy.main(), 2)

    def test_public_text_cli_scans_every_file_in_one_call(self) -> None:
        code, err = self.run_cli({
            "one.md": b"clean\n",
            "two.md": ("server 10.0.0" + ".12\n").encode(),
            "three.md": ("see /" + "Users/someone\n").encode(),
        })
        self.assertEqual(code, 1)
        self.assertIn("two.md:1: IPv4 address", err)
        self.assertIn("three.md:1: absolute home path", err)
        self.assertNotIn("one.md", err)

    def test_public_text_cli_names_only_the_path_of_a_non_utf8_deny_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            deny = Path(directory) / "deny.txt"
            deny.write_bytes(b"sec\xffret\n")
            code, err = self.run_cli({"draft.md": b"clean\n"}, deny=deny)
        self.assertEqual(code, 2)
        self.assertIn(str(deny), err)
        self.assertNotIn("sec", err.replace(str(deny), ""))

    def test_public_text_and_commits_are_mutually_exclusive(self) -> None:
        argv = ["check_project_policy.py", "--public-text", "a.md", "--commits", "a..b"]
        with mock.patch.object(sys, "argv", argv), mock.patch.object(sys, "stderr", io.StringIO()):
            with self.assertRaises(SystemExit) as raised:
                policy.parse_args()
        self.assertEqual(raised.exception.code, 2)

    def test_private_deny_path_follows_the_common_git_directory(self) -> None:
        with (
            mock.patch.object(policy, "PRIVATE_DENY_FILE", None),
            mock.patch.object(policy, "git", return_value="/shared/repo/.git\n"),
        ):
            self.assertEqual(
                policy.private_deny_path(), Path("/shared/repo/.git/info/lmx-private-deny.txt")
            )

    def test_machine_findings_in_a_worktree_where_dot_git_is_a_file(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / ".git").write_text("gitdir: elsewhere\n", encoding="utf-8")
            with (
                mock.patch.object(policy, "ROOT", root),
                mock.patch.object(policy, "PRIVATE_DENY_FILE", None),
                mock.patch.object(policy, "git", return_value=str(root / "common") + "\n"),
            ):
                self.assertEqual(policy.machine_findings("nothing private"), [])

    def test_home_path_ignores_account_paths_inside_web_addresses(self) -> None:
        for text in (
            "board: https://github.com/users/Someone/projects/2",
            "see https://example.com/users/x and http://localhost.dev:8080/home/x",
        ):
            with self.subTest(text):
                self.assertEqual(self.run_public_text(text + "\n"), 0)

    def test_home_path_allows_bare_hosts_in_prose(self) -> None:
        for text in (
            "see github.com/users/Someone/projects/2",
            "(github.com/users/x)",
            '"github.com/home/x"',
        ):
            with self.subTest(text):
                self.assertEqual(self.run_public_text(text + "\n"), 0)

    def test_home_path_flags_non_web_schemes(self) -> None:
        for text in (
            "file://nas.example.com/" + "Users/bob/x",
            "smb://Backup.disk/" + "Users/bob",
            "sftp://host.example.org/" + "home/bob",
        ):
            with self.subTest(text):
                self.assertEqual(self.run_public_text(text + "\n"), 1)

    def test_home_path_start_boundary_is_the_start_of_the_text_only(self) -> None:
        host = "github.com"
        path = "/" + "Users/bob/x"
        # Exactly at the start of the text, the bare host is a boundary.
        self.assertEqual(self.run_public_text(host + path + "\n"), 0)
        # After 300 characters the 255-character slice must not start inside the host.
        self.assertEqual(self.run_public_text("x" * 300 + host + path + "\n"), 1)
        self.assertEqual(self.run_public_text("x" * 300 + " " + host + path + "\n"), 0)

    def test_home_path_flags_a_path_that_only_looks_like_a_host(self) -> None:
        for text in (
            "/Volumes/Backup.disk/" + "Users/someone/x",
            "see README.md/" + "Users/someone",
            "Source/App.cpp/" + "Users/someone",
            "/mnt/data.disk/" + "home/someone",
            "Build.app/" + "Users/x",
            "notes.me/" + "Users/x",
            "x.dev/" + "home/y",
            "example.org/" + "home/x",
            "smb://github.com/" + "Users/bob",
        ):
            with self.subTest(text):
                self.assertEqual(self.run_public_text(text + "\n"), 1)

    def test_home_path_still_flagged_in_prose_and_code(self) -> None:
        for text in (
            "open /" + "Users/someone/x",
            "`/" + "Users/someone/x`",
            "cd /" + "home/someone",
            "C:\\" + "Users\\someone",
            "https://example.com then /" + "Users/someone/x",
        ):
            with self.subTest(text):
                self.assertEqual(self.run_public_text(text + "\n"), 1)

    def test_commit_message_allows_board_url(self) -> None:
        errors: list[str] = []
        with (
            mock.patch.object(policy, "git", return_value="0123456789abcdef\0docs: link the board https://github.com/users/Someone/projects/2\0"),
            mock.patch.object(policy, "author_identity_tokens", return_value=set()),
        ):
            policy.check_commit_messages("base..head", errors)
        self.assertFalse(any("home path" in error for error in errors))

    def test_markdown_check_rejects_unknown_status(self) -> None:
        path = Path("docs/guides/example.md")
        errors: list[str] = []
        with mock.patch.object(policy, "read_text", return_value="# Example\n\n**Status**: Maybe\n"):
            policy.check_markdown([path], errors)
        self.assertTrue(any("unsupported document status" in error for error in errors))

    def test_status_tables_drop_removed_folders(self) -> None:
        for name in ("specs", "postmortems", "milestones", "plans"):
            with self.subTest(name):
                self.assertNotIn(name, policy.STATUS_DIRS)
                self.assertNotIn(f"docs/{name}/", policy.LINE_BUDGETS)

    def test_design_documents_are_not_budget_exempt(self) -> None:
        errors: list[str] = []
        path = Path("docs/guides/x-design.md")
        with mock.patch.object(policy, "read_text", return_value="line\n" * 301):
            policy.check_line_budgets([path], errors)
        self.assertEqual(len(errors), 1)
        tracking: list[str] = []
        policy.check_tracking_paths([Path("docs/milestones/x-design.md")], tracking)
        self.assertEqual(len(tracking), 1)

    def test_refuses_milestones_dir(self) -> None:
        errors: list[str] = []
        policy.check_tracking_paths([Path("docs/milestones/m7/m7.1.md")], errors)
        self.assertEqual(len(errors), 1)
        self.assertIn("project board", errors[0])

    def test_refuses_plans_dir(self) -> None:
        errors: list[str] = []
        policy.check_tracking_paths([Path("docs/plans/2026-12-05-example.md")], errors)
        self.assertEqual(len(errors), 1)
        self.assertIn("project board", errors[0])

    def test_tracking_paths_accept_other_docs(self) -> None:
        errors: list[str] = []
        policy.check_tracking_paths(
            [Path("docs/roadmap.md"), Path("docs/decisions/0001-x.md"), Path("docs/milestones.md")],
            errors,
        )
        self.assertEqual(errors, [])

    def test_line_budget_no_longer_exempts_designs_or_budgets_removed_folders(self) -> None:
        errors: list[str] = []
        paths = [Path("docs/guides/example-design.md"), Path("docs/plans/example.md")]
        with mock.patch.object(policy, "read_text", return_value="line\n" * 301):
            policy.check_line_budgets(paths, errors)
        self.assertEqual(len(errors), 1)
        self.assertIn("example-design.md", errors[0])

    def machine_tree(self, files: dict[str, str], allowlist: str | None = None):
        """Write files under a temp root and return (root context, paths)."""
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        for name, text in files.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_text(text, encoding="utf-8")
        if allowlist is not None:
            (root / "Tools").mkdir(exist_ok=True)
            (root / "Tools" / "public_text_allowlist.txt").write_text(allowlist, encoding="utf-8")
        return root, [Path(name) for name in files]

    def run_machine_scan(self, files: dict[str, str], allowlist: str | None = None) -> list[str]:
        root, paths = self.machine_tree(files, allowlist)
        errors: list[str] = []
        with (
            mock.patch.object(policy, "ROOT", root),
            mock.patch.object(policy, "PRIVATE_DENY_FILE", root / "no-deny.txt"),
        ):
            policy.check_machine_strings(paths, errors)
        return errors

    def test_tree_scan_flags_machine_string(self) -> None:
        errors = self.run_machine_scan({"docs/guides/notes.md": "run on a Mac" + " mini\n"})
        self.assertEqual(len(errors), 1)
        self.assertIn("docs/guides/notes.md:1", errors[0])
        self.assertIn("hardware model name", errors[0])
        self.assertNotIn("Mac" + " mini", errors[0])

    def test_tree_scan_accepts_clean_files(self) -> None:
        self.assertEqual(self.run_machine_scan({"docs/guides/notes.md": "Metal 4, macOS 26+\n"}), [])

    def test_tree_scan_skips_the_component_and_third_party_trees(self) -> None:
        errors = self.run_machine_scan({
            "RojoRHI/docs/notes.md": "a Mac" + " mini\n",
            "ThirdParty/lib/notes.md": "a Mac" + " mini\n",
        })
        self.assertEqual(errors, [])

    def test_allowlist_permits_listed_kind(self) -> None:
        allow = "docs/guides/notes.md\thardware model name\tcitation of a vendor product page\n"
        errors = self.run_machine_scan({"docs/guides/notes.md": "a Mac" + " mini\n"}, allow)
        self.assertEqual(errors, [])

    def test_allowlist_does_not_permit_another_kind_or_path(self) -> None:
        allow = "docs/guides/notes.md\tIPv4 address\treason\n"
        errors = self.run_machine_scan(
            {"docs/guides/notes.md": "a Mac" + " mini\n", "docs/guides/other.md": "x 10.0.0" + ".12\n"}, allow
        )
        self.assertEqual(len(errors), 3)
        self.assertTrue(any("notes.md:1: hardware model name" in error for error in errors))
        self.assertTrue(any("other.md:1: IPv4 address" in error for error in errors))
        self.assertTrue(any("stale allowlist entry" in error for error in errors))

    def test_stale_allowlist_entry_fails(self) -> None:
        allow = (
            "# a comment\n\n"
            "docs/guides/notes.md\thardware model name\treason\n"
        )
        errors = self.run_machine_scan({"docs/guides/notes.md": "clean text\n"}, allow)
        self.assertEqual(len(errors), 1)
        self.assertIn("stale allowlist entry", errors[0])
        self.assertIn("docs/guides/notes.md", errors[0])

    def test_allowlist_rejects_a_malformed_line(self) -> None:
        errors = self.run_machine_scan({"docs/guides/notes.md": "clean\n"}, "docs/guides/notes.md only two\n")
        self.assertTrue(any("malformed allowlist entry" in error for error in errors))

    def test_allowlist_rejects_a_duplicate_entry(self) -> None:
        allow = (
            "docs/guides/notes.md\thardware model name\tfirst\n"
            "docs/guides/notes.md\thardware model name\tsecond\n"
        )
        errors = self.run_machine_scan({"docs/guides/notes.md": "a Mac" + " mini\n"}, allow)
        self.assertEqual(len(errors), 1)
        self.assertIn("duplicate allowlist entry", errors[0])

    def test_allowlist_requires_a_reason(self) -> None:
        allow = "docs/guides/notes.md\thardware model name\t\n"
        errors = self.run_machine_scan({"docs/guides/notes.md": "a Mac" + " mini\n"}, allow)
        self.assertTrue(any("malformed allowlist entry" in error for error in errors))

    def test_repository_tree_has_no_unlisted_machine_strings(self) -> None:
        """Tree gate: every tracked text file passes the machine-string scan or is allowlisted."""
        errors: list[str] = []
        policy.check_machine_strings(policy.repository_files(), errors)
        self.assertEqual(errors, [])

    def test_commit_policy_rejects_process_transcript_and_past_tense_subject(self) -> None:
        records = (
            "0123456789abcdef\0scene: added Sponza\n\nClose the backlog after subagent review.\0"
        )
        errors: list[str] = []
        with (
            mock.patch.object(policy, "git", return_value=records),
            mock.patch.object(policy, "author_identity_tokens", return_value=set()),
        ):
            policy.check_commit_messages("base..head", errors)
        self.assertTrue(any("imperative mood" in error for error in errors))
        self.assertTrue(any("implementation-history" in error for error in errors))

    def test_commit_policy_accepts_an_engineering_outcome(self) -> None:
        records = "0123456789abcdef\0render: establish the Metal baseline\0"
        errors: list[str] = []
        with (
            mock.patch.object(policy, "git", return_value=records),
            mock.patch.object(policy, "author_identity_tokens", return_value=set()),
        ):
            policy.check_commit_messages("base..head", errors)
        self.assertEqual(errors, [])

    def test_commit_policy_accepts_a_squash_merged_spike(self) -> None:
        records = "0123456789abcdef\0spike: decide the RHI execution model (#11)\0"
        errors: list[str] = []
        with (
            mock.patch.object(policy, "git", return_value=records),
            mock.patch.object(policy, "author_identity_tokens", return_value=set()),
        ):
            policy.check_commit_messages("base..head", errors)
        self.assertEqual(errors, [])

    def test_public_copy_rejects_internal_milestones_and_unshipped_backends(self) -> None:
        errors: list[str] = []
        with mock.patch.object(
            policy,
            "read_text",
            return_value="M4 adds a Vulkan backend after the current renderer.",
        ):
            policy.check_public_copy([Path("README.md")], errors)
        self.assertEqual(len(errors), 2)

    def test_public_copy_accepts_shipped_features_and_plain_future_themes(self) -> None:
        errors: list[str] = []
        with mock.patch.object(
            policy,
            "read_text",
            return_value="Metal 4 renderer. Next: HDR and physically based materials.",
        ):
            policy.check_public_copy([Path("README.md")], errors)
        self.assertEqual(errors, [])

    def test_process_policy_covers_extracted_build_scripts(self) -> None:
        for path in ("xmake/setup.lua", "Source/Core/xmake.lua"):
            with self.subTest(path=path):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value="-- Close the backlog."):
                    policy.check_process_narration([Path(path)], errors)
                self.assertEqual(len(errors), 1)

    def test_session_labels_are_allowed_without_site_exemptions(self) -> None:
        for label in ('"Agent"', '"Agent · working"'):
            for path in ("Source/App/Panels/Gallery/StyleGalleryPanel.cpp",
                         "Source/App/Shell/EditorShell.cpp",
                         "Tests/App/Model/Session/AppSessionLogTests.cpp"):
                with self.subTest(label=label, path=path):
                    errors: list[str] = []
                    with mock.patch.object(policy, "read_text", return_value=f"label({label});"):
                        policy.check_process_narration([Path(path)], errors)
                    self.assertEqual(errors, [])

    def test_session_actor_identifiers_are_exact(self) -> None:
        path = Path("Source/App/Model/Session/SessionLog.cpp")
        for code in ("Actor::Agent;", "Actor /* actor */ :: Agent;",
                     "enum class Actor { Operator, System, Agent };",
                     "Provenance::AgentApplied;", "ThemeRole::AccentAgentText;",
                     "ThemeRole::ActorAgent;"):
            with self.subTest(code=code):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertEqual(errors, [])
        for code in ("OtherActor::Agent;", "enum class Other { Operator, System, Agent };",
                     "enum class Actor { Agent };", '"Agent implementation";'):
            with self.subTest(code=code):
                errors = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertTrue(errors)

    def test_session_actor_copy_rejects_noncode_and_adjacent_narration(self) -> None:
        path = Path("Source/App/Panels/Shared/EditorStyle.cpp")
        for code in ("// Actor::Agent", "/* Actor::Agent */", '"Actor::Agent"',
                     '"Actor::Agent', '"Actor::Agent\\',
                     'R"(Actor::Agent)"', "#define ACTOR Actor::Agent",
                     "%:define ACTOR Actor::Agent", '#define LABEL "Agent"',
                     '%:define LABEL "Agent"', 'R"(Agent)"',
                     "// continued \\\nActor::Agent", "/\\\n/ Actor::Agent",
                     "/\\\r\n/ Actor::Agent", "/\\ \t\n/ Actor::Agent",
                     "/* prefix */ #define ACTOR Actor::Agent",
                     "#define ACTOR /* continued\n*/ Actor::Agent",
                     "%:define ACTOR \\\nActor::Agent",
                     'u8R"copy(Actor::Agent)copy"',
                     'R"copy()copy\\\n" Actor::Agent)copy";',
                     'R"copy("quoted"\nActor::Agent',
                     'Actor::Agent; // agent narration',
                     'label("Agent"); // agent narration'):
            with self.subTest(code=code):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertTrue(errors)

    def test_session_actor_declaration_rejects_lexical_lookalikes(self) -> None:
        path = Path("Source/App/Model/Workspace/Provenance.h")
        declaration = "enum class Actor { Operator, System, Agent };"
        for code in (
            "// " + declaration,
            "/*\n" + declaration + "\n*/",
            "/*\n" + declaration,
            'const char* text = "' + declaration + '";',
            'const char* text = "' + declaration,
            'const char* text = "' + declaration + "\\",
            'const char* text = R"(' + declaration + ')";',
            'const char* text = u8R"copy(\n' + declaration + '\n)copy";',
            'const char* text = R"copy("quoted"\n' + declaration,
            'R"copy()copy\\\n" ' + declaration + ')copy";',
            "const auto text = '" + declaration + "';",
            "const auto text = '" + declaration,
            "const auto text = '" + declaration + "\\",
            "// continued comment \\\n" + declaration,
            "#define DECLARATION " + declaration,
            "%:define DECLARATION " + declaration,
            "/* prefix */ #define DECLARATION " + declaration,
            "#define DECLARATION /* continued\n*/ " + declaration,
            "enum class Actor { Operator, System, Agent, Extra };",
        ):
            with self.subTest(code=code):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertTrue(errors)

    def test_session_label_rejects_lexical_lookalikes(self) -> None:
        path = Path("Tests/App/Model/Session/AppSessionLogTests.cpp")
        for code in (
            '// label("Agent");',
            '/* label("Agent"); */',
            'R"(label("Agent");)"',
            'u8R"copy(label("Agent");)copy"',
            '#define LABEL "Agent"',
            '%:define LABEL "Agent"',
            '#define LABEL /* continued\n*/ "Agent"',
            '// continued \\\nlabel("Agent");',
            'label("Agent implementation");',
        ):
            with self.subTest(code=code):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertTrue(errors)

    def test_session_actor_allowlist_keeps_preprocessor_and_literal_barriers(self) -> None:
        path = Path("Source/App/Model/Workspace/Provenance.h")
        fixtures = (
            "enum class Actor { Operator, System, Agent };",
            "Actor::Agent;",
            '"Agent"',
            '"Agent · working"',
        )
        prefixes = (
            "/* prefix */ #define DECLARATION ",
            "/* prefix\n*/ #define DECLARATION ",
            "%:define DECLARATION ",
            "/* prefix */ %:define DECLARATION ",
            "/\\\n/ ",
            "/\\\r\n/ ",
            "/\\ \t\n/ ",
            "/\\\n* ",
            "#define DECLARATION /* continued\n*/ ",
            "%:define DECLARATION \\\n",
            "#define DECLARATION /\\\n* continued\n*/ ",
        )
        for fixture in fixtures:
            variants = [prefix + fixture for prefix in prefixes]
            variants.extend((
                'R"copy()copy\\\n" ' + fixture + ')copy";',
                'u8R"copy(\n' + fixture + '\n)copy";',
                "constexpr auto count = 1'000;\n"
                'const char* text = "don\'t ' + fixture.replace('"', '\\"') + '";',
            ))
            for code in variants:
                with self.subTest(fixture=fixture, code=code):
                    errors: list[str] = []
                    with mock.patch.object(policy, "read_text", return_value=code):
                        policy.check_process_narration([path], errors)
                    self.assertEqual(
                        errors,
                        [f"{path}:{code.count(chr(10), 0, code.index('Agent')) + 1}: "
                         "implementation-history narration"],
                    )

    def test_session_actor_allowlist_accepts_logical_code_after_splicing(self) -> None:
        path = Path("Tests/App/Model/Session/AppSessionLogTests.cpp")
        for newline in ("\n", "\r\n"):
            code = newline.join((
                "#pragma once",
                "enum /* attribution */ class Actor { Operator, \\",
                "System, /* software source */ Agent, };",
                "auto actor = Actor /* source */ :: Agent;",
                'const char* label = "Agent";',
            ))
            with self.subTest(newline=newline):
                errors: list[str] = []
                with mock.patch.object(policy, "read_text", return_value=code):
                    policy.check_process_narration([path], errors)
                self.assertEqual(errors, [])

    def test_session_actor_copy_keeps_original_line_numbers(self) -> None:
        path = Path("Tests/App/Model/Session/AppSessionLogTests.cpp")
        code = 'Actor::Agent;\n// agent narration\nlabel("Agent");\n'
        errors: list[str] = []
        with mock.patch.object(policy, "read_text", return_value=code):
            policy.check_process_narration([path], errors)
        self.assertEqual(errors, [f"{path}:2: implementation-history narration"])

    def test_component_paths_are_not_process_roots(self) -> None:
        self.assertFalse(any(root.startswith("RojoRHI") for root in policy.PROCESS_ROOTS))

    def workflow_errors(self, text: str, name: str = ".github/workflows/ci.yml") -> list[str]:
        errors: list[str] = []
        with mock.patch.object(policy, "read_text", return_value=text):
            policy.check_workflow_runners([Path(name)], errors)
        return errors

    def test_workflow_policy_rejects_a_self_hosted_label_in_any_case(self) -> None:
        text = (
            "jobs:\n  a:\n    runs-on: [self-hosted, macOS]\n"
            "  b:\n    runs-on: 'Self-Hosted'\n"
        )
        self.assertEqual(
            self.workflow_errors(text),
            [".github/workflows/ci.yml:3: names a self-hosted runner",
             ".github/workflows/ci.yml:5: names a self-hosted runner"],
        )

    def test_workflow_policy_rejects_every_spelling_of_the_runner(self) -> None:
        text = (
            "    runs-on:\n      - self-hosted\n"
            "    runs-on:\n      group: g\n      labels: [\"self-hosted\"]\n"
            "    strategy: {matrix: {runner: [ubuntu-latest, self-hosted]}}\n"
            "    runs-on: ${{ github.event_name == 'push' && 'self-hosted' || 'ubuntu-latest' }}\n"
            "    # runs-on: self-hosted\n"
        )
        errors = self.workflow_errors(text, ".github/workflows/gpu.yaml")
        self.assertEqual(
            errors,
            [f".github/workflows/gpu.yaml:{line}: names a self-hosted runner"
             for line in (2, 5, 6, 7, 8)],
        )

    def test_workflow_policy_accepts_hosted_runners(self) -> None:
        text = "    runs-on: ${{ matrix.os }}\n    runs-on: ubuntu-latest\n    runs-on: macos-26\n"
        self.assertEqual(self.workflow_errors(text), [])

    def test_workflow_policy_checks_only_the_workflow_folder(self) -> None:
        for name in ("README.md", ".github/pull_request_template.md", "docs/workflows/ci.yml"):
            with self.subTest(name=name):
                self.assertEqual(self.workflow_errors("runs-on: self-hosted\n", name), [])

    def test_repository_workflows_use_hosted_runners(self) -> None:
        workflows = [
            path for path in policy.repository_files()
            if path.parts[: len(policy.WORKFLOWS)] == policy.WORKFLOWS
        ]
        self.assertTrue(workflows)
        errors: list[str] = []
        policy.check_workflow_runners(workflows, errors)
        self.assertEqual(errors, [])


if __name__ == "__main__":
    unittest.main()
