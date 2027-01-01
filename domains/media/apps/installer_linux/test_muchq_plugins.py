#!/usr/bin/env python3
"""Runs muchq-plugins as players do, against a stand-in for GitHub."""

import hashlib
import http.server
import io
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import unittest
import urllib.parse

SCRIPT = pathlib.Path(__file__).with_name("muchq-plugins")

# Its own choice of list, with the real GitHub out of reach.
NO_CONNECTION = {"MUCHQ_RELEASES": "", "https_proxy": "http://127.0.0.1:1", "HTTPS_PROXY": "http://127.0.0.1:1"}

# Runs the script with something going wrong as the new bundle is put in place.
SABOTAGE = """
import importlib.machinery, os, pathlib, signal, sys
script = importlib.machinery.SourceFileLoader("script", {script!r}).load_module()
rename = pathlib.Path.rename
def sabotaged(self, target):
    if self.name == "old":
        os.kill(os.getpid(), signal.SIGHUP)
    if self.name == "Moono.vst3" and self.parent.name.startswith(".muchq-"):
        {trouble}
    return rename(self, target)
pathlib.Path.rename = sabotaged
sys.exit(script.main(["install", "moono"]))
"""


def digest(content):
    return hashlib.sha256(content.encode()).hexdigest()


def archive(name, content=b"MuchQ", extra=None, library=None):
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w:gz") as tar:
        members = [(f"{name}.vst3/Contents/x86_64-linux/{library or name}.so", content)]
        for path, data in members + ([extra] if extra else []):
            member = tarfile.TarInfo(path)
            if data is None:
                member.type, member.linkname = tarfile.SYMTYPE, "/etc/passwd"
            member.size = len(data or b"")
            tar.addfile(member, io.BytesIO(data or b""))
    return out.getvalue()


def studio_archive(content, path="MuchQ-Studio"):
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w:gz") as tar:
        member = tarfile.TarInfo(path)
        member.size = len(content)
        tar.addfile(member, io.BytesIO(content))
    return out.getvalue()


class GitHub(http.server.ThreadingHTTPServer):
    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.releases, self.files, self.status, self.raw = [], {}, 200, None
        self.meanwhile = lambda: None  # Happens during each download of an archive.
        self.url = f"http://127.0.0.1:{self.server_address[1]}"
        threading.Thread(target=self.serve_forever, args=(0.01,), daemon=True).start()

    def page(self, start, end):
        return (json.dumps(self.releases[start:end]) if self.raw is None else self.raw).encode()

    def studio(self, version, beta=True, data=None):
        data = data or studio_archive(f"Studio {version}".encode())
        self.release("MuchQ-Studio", version, beta, data, tag=f"studio-v{version}", mac=".zip")

    def release(self, name, version, beta=False, data=None, checksum=None, linux=True, synth=False, tag=None,
                mac=".pkg"):
        file = f"{name}-{version}-linux-x86_64.tar.gz"
        data = data or archive(name, f"MuchQ {name} {version}".encode())
        checksum = checksum or f"{hashlib.sha256(data).hexdigest()}  {file}\n"
        assets = {f"{name}-{version}{mac}": b"mac"}
        if synth:
            assets[f"{name}-{version}-app.zip"] = b"app"
        if linux:
            assets.update({file: data, f"{file}.sha256": checksum.encode()})
        tag = tag or f"{name.lower()}-v{version}"
        self.files.update({f"/{tag}/{asset}": body for asset, body in assets.items()})
        self.releases.insert(0, {
            "tag_name": tag, "prerelease": beta, "html_url": f"https://notes/{tag}",
            "assets": [{"name": asset, "size": len(body), "browser_download_url": f"{self.url}/{tag}/{asset}"}
                       for asset, body in assets.items()],
        })


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        github = self.server
        if url.path == "/releases":
            query = {key: int(value) for key, value in urllib.parse.parse_qsl(url.query)}
            start = (query["page"] - 1) * query["per_page"]
            status, body = github.status, github.page(start, start + query["per_page"])
        else:
            status, body = (200, github.files[url.path]) if url.path in github.files else (404, b"")
            if url.path.endswith(".tar.gz"):
                github.meanwhile()
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body[:-1] if url.path.endswith(getattr(github, "cut", "nothing")) else body)

    def log_message(self, *args):
        pass


class PluginsTest(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.home = pathlib.Path(home.name)
        self.folder = self.home / ".vst3"
        self.studio = self.home / ".local/share/MuchQ-Studio/MuchQ-Studio"
        self.launcher = self.home / ".local/share/applications/com.muchq.studio.desktop"
        self.github = GitHub()
        self.addCleanup(self.github.server_close)
        self.addCleanup(self.github.shutdown)

    def run_script(self, *args, command=None, stdin=None, cwd=None, **env):
        env = {**os.environ, "HOME": str(self.home), "MUCHQ_RELEASES": f"{self.github.url}/releases",
               "no_proxy": "127.0.0.1", "TMPDIR": "/dev/shm", **env}  # As where /tmp is another disk.
        return subprocess.run(command or [sys.executable, str(SCRIPT), *args], env=env, input=stdin, cwd=cwd,
                              capture_output=True, text=True, timeout=30)

    def succeeds(self, *args):
        result = self.run_script(*args)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout

    def fails(self, *args, **kwargs):
        result = self.run_script(*args, **kwargs)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertNotIn("Traceback", result.stderr)
        return result.stderr

    def holds(self, name, content):
        library = self.folder / f"{name}.vst3/Contents/x86_64-linux/{name}.so"
        self.assertEqual(library.read_text(), content)
        self.assertEqual([p.name for p in self.folder.iterdir() if p.name.startswith(".")], [], "left behind")

    def by_hand(self, name, content):
        library = self.folder / f"{name}.vst3/Contents/x86_64-linux/{name}.so"
        library.parent.mkdir(parents=True)
        library.write_text(content)

    def unpack_over(self, name, content):
        with tarfile.open(fileobj=io.BytesIO(archive(name, content.encode()))) as tar:
            tar.extractall(self.folder)

    def record(self, name, version):
        record = self.folder / f"{name}.vst3/Contents/Resources/muchq-version"
        record.parent.mkdir(exist_ok=True)
        record.write_text(version)

    def installed(self, name, content, version="0.1.0"):
        self.by_hand(name, content)
        self.record(name, f"{version} {digest(content)}")

    # Installing

    def test_installs_the_newest_stable_version_by_any_case(self):
        for version in ("1.9.0", "1.10.0", "1.2.0"):
            self.github.release("Moono", version)
        self.github.release("Moono", "2.0.0", beta=True)
        self.assertIn("https://notes/moono-v1.10.0", self.succeeds("install", "MOONO"))
        self.holds("Moono", "MuchQ Moono 1.10.0")

    def test_installs_one_named_twice_once(self):
        self.github.release("Moono", "1.0.0")
        self.assertEqual(self.succeeds("install", "moono", "Moono").count("Downloading"), 1)

    def test_beta_offers_the_newest_of_all(self):
        self.github.release("Moono", "1.0.0", beta=True)
        self.github.release("Moono", "1.0.1")
        self.succeeds("install", "moono", "--beta")
        self.holds("Moono", "MuchQ Moono 1.0.1")
        self.github.release("Moono", "1.1.0", beta=True)
        self.succeeds("update", "--beta")
        self.holds("Moono", "MuchQ Moono 1.1.0")

    def test_says_when_there_is_only_a_beta(self):
        self.github.release("Moono", "1.0.0", beta=True)
        self.assertIn("1.0.0 is out as a beta. Add --beta", self.fails("install", "moono"))

    def test_says_when_an_installed_beta_has_a_newer_one(self):
        self.github.release("Moono", "1.0.0", beta=True)
        self.succeeds("install", "moono", "--beta")
        self.assertIn("up to date", self.succeeds("update"))
        self.github.release("Moono", "1.0.1", beta=True)
        self.assertIn("1.0.1 is out as a beta", self.succeeds("update"))
        self.assertIn("1.0.0, and 1.0.1 is out as a beta", self.succeeds("list"))
        self.github.release("Moono", "0.9.0")
        self.assertIn("1.0.1 is out as a beta", self.succeeds("update"))
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_an_unknown_name_doesnt_stop_the_others(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Trucks", "1.0.0", beta=True)
        self.assertIn("nothing. There are: Moono, Trucks.", self.fails("install", "nothing", "moono"))
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_finds_plugins_behind_a_page_of_other_apps(self):
        self.github.release("Moono", "1.0.0")
        for n in range(100):
            self.github.release("Other", f"1.0.{n}", linux=False)
        self.succeeds("install", "moono")
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_passes_over_releases_without_a_linux_file_and_its_checksum(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Moono", "1.0.1", linux=False)
        self.github.release("Moono", "1.0.2")
        self.github.releases[0]["assets"].pop()
        self.succeeds("install", "moono")
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_doesnt_take_an_app_for_a_plugin(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Moono", "1.0.1", linux=False)
        file = "Moono-1.0.1-app-linux-x86_64.tar.gz"
        self.github.releases[0]["assets"] += [{"name": name, "size": 3, "browser_download_url": self.github.url}
                                              for name in (file, file + ".sha256")]
        self.succeeds("install", "moono")
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_runs_piped_into_python(self):
        self.github.release("Moono", "1.0.0")
        # Beside a file that Python would import without -I.
        (self.home / "json.py").write_text("raise SystemExit('hijacked')")
        result = self.run_script(command=[sys.executable, "-I", "-", "install", "moono"],
                                 stdin=SCRIPT.read_text(), cwd=self.home)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_does_nothing_if_the_piped_script_is_cut_short(self):
        self.github.release("Moono", "1.0.0")
        source = SCRIPT.read_text()
        for tenth in range(10):
            self.run_script(command=[sys.executable, "-", "install", "moono"],
                            stdin=source[:len(source) * tenth // 10])
        self.run_script(command=[sys.executable, "-", "install", "moono"], stdin=source.rstrip().rpartition("\n")[0])
        self.assertFalse(self.folder.exists())

    # MuchQ Studio

    def studio_holds(self, content):
        self.assertEqual(self.studio.read_text(), content)
        self.assertTrue(os.access(self.studio, os.X_OK))
        self.assertEqual([*self.studio.parents[1].glob(".*")], [], "left behind")

    def test_installs_studio_among_the_apps(self):
        self.github.studio("0.4.0")
        said = self.succeeds("install", "studio")
        self.assertIn("Installed Studio 0.4.0. What's new: https://notes/studio-v0.4.0", said)
        self.assertNotIn("DAW", said)
        self.studio_holds("Studio 0.4.0")
        self.assertIn("Open MuchQ Studio from your desktop's apps.", said)
        heading, *entry = self.launcher.read_text().splitlines()
        self.assertEqual(heading, "[Desktop Entry]")
        self.assertLessEqual({
            "Type": "Application", "Name": "MuchQ Studio", "Exec": f'"{self.studio}"',
            "TryExec": str(self.studio),  # So that deleting the folder hides it.
            "StartupWMClass": "MuchQ Studio",  # As main.cc names its window.
        }.items(), dict(line.split("=", 1) for line in entry).items())
        self.assertFalse(self.folder.exists())

    def test_offers_studios_betas_until_it_has_a_stable_version(self):
        self.github.studio("0.3.0")
        self.github.studio("0.4.0")
        self.assertIn("Studio    not installed (0.4.0, a beta)", self.succeeds("list"))
        self.github.studio("1.0.0", beta=False)
        self.github.studio("1.1.0")
        self.assertIn("Studio    not installed (1.0.0)", self.succeeds("list"))
        self.succeeds("install", "studio")
        self.studio_holds("Studio 1.0.0")
        self.assertIn("1.1.0 is out as a beta", self.succeeds("update"))
        self.succeeds("update", "--beta")
        self.studio_holds("Studio 1.1.0")

    def test_updates_studio_with_the_plugins(self):
        self.github.studio("0.3.0")
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "studio", "moono")
        self.github.studio("0.4.0")
        self.github.release("Moono", "1.0.1")
        self.succeeds("update")
        self.studio_holds("Studio 0.4.0")
        self.holds("Moono", "MuchQ Moono 1.0.1")

    def test_install_all_is_every_plugin_and_not_studio(self):
        self.github.studio("0.4.0", beta=False)
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "--all")
        self.holds("Moono", "MuchQ Moono 1.0.0")
        self.assertFalse(self.studio.exists())

    def test_leaves_studio_alone_while_it_is_open(self):
        # A shell stays open until its input closes, and runs by any name.
        self.github.studio("0.3.0", data=studio_archive(pathlib.Path(shutil.which("sh")).read_bytes()))
        self.succeeds("install", "studio")
        before = self.studio.read_bytes()
        self.github.studio("0.4.0")
        self.github.release("Moono", "1.0.0")
        running = subprocess.Popen(["sh"], executable=self.studio, stdin=subprocess.PIPE)
        try:
            for args in (["update"], ["remove", "studio"]):
                self.assertIn("Studio is open. Save your song and quit it, then try again.", self.fails(*args))
                self.assertEqual(self.studio.read_bytes(), before)
                self.assertTrue(self.launcher.exists())
            # Its README says to install plug-ins while it is open.
            self.succeeds("install", "moono")
            self.succeeds("remove", "moono")
        finally:
            running.communicate()
        self.succeeds("update")
        self.studio_holds("Studio 0.4.0")

    def test_mends_studios_place_among_the_apps(self):
        self.github.studio("0.4.0")
        self.succeeds("install", "studio")
        entry = self.launcher.read_text()
        for args in (["update"], ["install", "studio"]):
            for broken in (self.launcher.unlink, lambda: self.launcher.write_text("")):
                with self.subTest(args):
                    broken()
                    self.assertIn("up to date", self.succeeds(*args))
                    self.assertEqual(self.launcher.read_text(), entry)

    def test_removes_studio_without_its_place_among_the_apps(self):
        self.github.studio("0.4.0")
        self.succeeds("install", "studio")
        self.launcher.unlink()
        self.succeeds("remove", "studio")
        self.assertFalse(self.studio.parent.exists())

    def test_studio_stays_if_its_place_among_the_apps_cant_be_removed(self):
        self.github.studio("0.4.0")
        self.succeeds("install", "studio")
        self.launcher.unlink()
        self.launcher.mkdir()
        self.fails("remove", "studio")
        self.studio_holds("Studio 0.4.0")

    def test_removes_studio_and_not_its_songs(self):
        self.github.studio("0.4.0")
        self.succeeds("install", "studio")
        settings = self.home / ".config/MuchQ/Studio"
        settings.mkdir(parents=True)
        self.assertIn("Your songs and settings are still there", self.succeeds("remove", "studio"))
        self.assertFalse(self.studio.parent.exists())
        self.assertFalse(self.launcher.exists())
        self.assertTrue(settings.exists())
        self.assertIn("isn't installed", self.fails("remove", "studio"))

    def test_leaves_alone_a_studio_that_it_didnt_install(self):
        self.github.studio("0.4.0")
        self.studio.parent.mkdir(parents=True)
        self.studio.write_text("by hand")
        for args in (["install", "studio"], ["remove", "studio"]):
            self.assertIn(f"{self.studio.parent} was left alone", self.fails(*args))
        self.assertEqual(self.studio.read_text(), "by hand")

    def test_doesnt_take_another_makers_plugin_for_studio(self):
        self.github.studio("0.4.0")
        self.by_hand("Studio", "another maker's")
        self.assertIn("isn't installed", self.fails("remove", "studio"))
        self.by_hand("studio", "another maker's")
        self.succeeds("install", "studio")
        self.succeeds("remove", "studio")
        self.assertFalse(self.studio.exists())
        for name in ("Studio", "studio"):
            self.holds(name, "another maker's")

    def test_a_bad_download_leaves_the_old_studio(self):
        self.github.studio("0.3.0")
        self.succeeds("install", "studio")
        for path in ("../outside", f"{self.home}/outside", "MuchQ-Studio/../../outside", "Other"):
            with self.subTest(path):
                self.github.studio("0.4.0", data=studio_archive(b"bad", path))
                self.fails("update")
                self.studio_holds("Studio 0.3.0")
                del self.github.releases[0]

    # Updating

    def test_updates_what_is_installed_and_nothing_else(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        self.github.release("Moono", "1.0.1")
        self.github.release("Trucks", "1.0.0")
        self.assertIn("from 1.0.0 to 1.0.1", self.succeeds("update"))
        self.holds("Moono", "MuchQ Moono 1.0.1")
        self.assertFalse((self.folder / "Trucks.vst3").exists())

    def test_replaces_the_whole_bundle(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        (self.folder / "Moono.vst3/stale").touch()
        self.github.release("Moono", "1.0.1")
        self.succeeds("update")
        self.assertFalse((self.folder / "Moono.vst3/stale").exists())

    def test_leaves_an_installed_beta_until_stable_catches_up(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Moono", "1.1.0", beta=True)
        self.succeeds("install", "moono", "--beta")
        self.assertEqual(self.succeeds("list").split()[1:3], ["Moono", "1.1.0"])
        for args in (["update"], ["install", "moono"]):
            self.succeeds(*args)
            self.holds("Moono", "MuchQ Moono 1.1.0")
        self.github.release("Moono", "1.2.0")
        self.succeeds("update")
        self.holds("Moono", "MuchQ Moono 1.2.0")

    def test_doesnt_download_what_is_already_there(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        self.github.files.clear()
        self.succeeds("install", "moono")
        self.assertIn("up to date", self.succeeds("update"))

    def test_a_terminal_without_unicode_stops_nothing(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        self.github.release("Moono", "1.0.1")
        result = self.run_script("update", PYTHONIOENCODING="ascii")
        self.assertEqual(result.returncode, 0, result.stderr)

    # What goes wrong leaves the installed one working

    def test_refuses_a_bad_download(self):
        self.installed("Moono", "MuchQ old")
        cases = {
            "a wrong checksum": {"checksum": "0" * 64},
            "an unreadable checksum": {"checksum": "\n"},
            "not an archive": {"data": b"not an archive"},
            "a path outside": {"data": archive("Moono", extra=("Moono.vst3/../../outside", b"x"))},
            "an absolute path": {"data": archive("Moono", extra=(f"{self.home}/outside", b"x"))},
            "a link": {"data": archive("Moono", extra=("Moono.vst3/link", None))},
            "another plug-in": {"data": archive("Trucks")},
            "no plug-in": {"data": archive("Moono", library="Other")},
        }
        for case, release in cases.items():
            with self.subTest(case):
                self.github.releases.clear()
                self.github.release("Moono", "1.0.0", **release)
                self.assertIn("Moono", self.fails("install", "moono"))
                self.holds("Moono", "MuchQ old")
                self.assertFalse((self.home / "outside").exists())

    def test_a_download_cut_short_leaves_the_old_one(self):
        self.installed("Moono", "MuchQ old")
        self.github.release("Moono", "1.0.0")
        self.github.cut = ".tar.gz"
        self.fails("update")
        self.holds("Moono", "MuchQ old")

    def sabotage(self, trouble):
        code = SABOTAGE.format(script=str(SCRIPT), trouble=trouble)
        return self.fails(command=[sys.executable, "-B", "-W", "ignore", "-c", code])

    def test_a_failed_swap_puts_the_old_one_back(self):
        self.installed("Moono", "MuchQ old")
        self.github.release("Moono", "1.0.0")
        self.sabotage("raise OSError('No space left on device')")
        self.holds("Moono", "MuchQ old")

    def test_a_swap_finishes_before_stopping(self):
        self.github.release("Moono", "1.0.0")
        for stop in ("SIGTERM", "SIGINT", "SIGHUP"):
            with self.subTest(stop):
                shutil.rmtree(self.folder, ignore_errors=True)
                self.installed("Moono", "MuchQ old")
                self.assertIn("Stopped", self.sabotage(f"os.kill(os.getpid(), signal.{stop})"))
                self.holds("Moono", "MuchQ Moono 1.0.0")

    def test_another_install_that_finishes_first_is_left_whole(self):
        self.installed("Moono", "MuchQ old")
        self.github.release("Moono", "1.0.0")
        trouble = "os.makedirs(target); (target / 'theirs').touch()"
        self.sabotage(trouble)
        self.assertEqual([p.name for p in self.folder.iterdir()], ["Moono.vst3"])
        self.assertEqual([p.name for p in (self.folder / "Moono.vst3").iterdir()], ["theirs"])

    def test_says_why_github_cant_be_read(self):
        for self.github.status in (403, 429):
            self.assertIn("hour", self.fails("list"))
        self.github.status = 200
        for self.github.raw in ('{"message": "no"}', "<html>", "[{}]"):
            self.assertIn("can't be read", self.fails("list"))
        self.github.status = 500
        self.assertIn("500", self.fails("list"))
        self.github.shutdown()
        self.github.server_close()
        self.assertIn("GitHub", self.fails("list"))

    # With no connection

    def offline(self, *plugins):
        """Unpacks an offline installer, as scripts/offline-installer makes it, and returns its script."""
        folder = self.home / "Sound & Music 100%" / "MuchQ-Plug-Ins-2027.01.15"
        folder.mkdir(parents=True)
        for name, version in plugins:
            self.github.release(name, version)
        listed = []
        for release in self.github.releases:
            assets = [{"name": asset["name"], "browser_download_url": asset["name"]} for asset in release["assets"]]
            listed.append({**release, "assets": assets})
            for asset in assets:
                (folder / asset["name"]).write_bytes(self.github.files[f"/{release['tag_name']}/{asset['name']}"])
        (folder / "muchq-releases.json").write_text(json.dumps(listed))
        self.github.releases = []
        return shutil.copy(SCRIPT, folder)

    def runs_offline(self, script, *args):
        result = self.run_script(command=[sys.executable, script, *args], **NO_CONNECTION)
        self.assertNotIn("Traceback", result.stderr)
        return result

    def test_installs_everything_from_the_files_beside_it(self):
        script = self.offline(("Moono", "1.2.0"), ("Quokka", "1.0.0"))
        result = self.runs_offline(script, "install", "--all")
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertNotIn("Downloading", result.stdout)
        self.holds("Moono", "MuchQ Moono 1.2.0")
        self.holds("Quokka", "MuchQ Quokka 1.0.0")

    def test_asks_github_when_piped_beside_an_offline_list(self):
        folder = pathlib.Path(self.offline(("Moono", "1.2.0"))).parent
        for flags in (["-I", "-"], ["-"]):
            said = self.fails(command=[sys.executable, *flags, "install", "moono"],
                              stdin=SCRIPT.read_text(), cwd=folder, **NO_CONNECTION)
            self.assertIn("Couldn't download from GitHub", said)

    def test_runs_piped_from_a_folder_that_is_gone(self):
        self.github.release("Moono", "1.0.0")
        gone = self.home / "gone"
        gone.mkdir()
        result = self.run_script(command=["sh", "-c", 'rmdir "$PWD" && exec "$0" -I - list', sys.executable],
                                 stdin=SCRIPT.read_text(), cwd=gone)
        self.assertEqual((result.returncode, result.stderr), (0, ""))

    def test_offline_leaves_a_newer_version(self):
        self.installed("Moono", "MuchQ Moono 1.10.0", "1.10.0")
        self.installed("Quokka", "MuchQ Quokka 0.9.0", "0.9.0")
        script = self.offline(("Moono", "1.2.0"), ("Quokka", "1.0.0"))
        self.assertEqual(self.runs_offline(script, "install", "--all").returncode, 0)
        self.holds("Moono", "MuchQ Moono 1.10.0")
        self.holds("Quokka", "MuchQ Quokka 1.0.0")

    def test_updates_online_what_was_installed_offline(self):
        self.runs_offline(self.offline(("Moono", "1.2.0")), "install", "moono")
        self.github.status = 200
        self.github.release("Moono", "1.3.0")
        self.succeeds("update")
        self.holds("Moono", "MuchQ Moono 1.3.0")

    def test_says_which_file_is_missing_offline(self):
        script = self.offline(("Moono", "1.2.0"), ("Quokka", "1.0.0"))
        file = pathlib.Path(script).with_name("Moono-1.2.0-linux-x86_64.tar.gz")
        file.unlink()
        result = self.runs_offline(script, "install", "--all")
        self.assertEqual(result.returncode, 1)
        self.assertIn(file.name, result.stderr)
        self.assertNotIn("GitHub", result.stderr)
        self.holds("Quokka", "MuchQ Quokka 1.0.0")

    def test_says_to_unpack_a_damaged_folder_again(self):
        script = pathlib.Path(self.offline(("Moono", "1.2.0")))
        archive_file = script.with_name("Moono-1.2.0-linux-x86_64.tar.gz")
        archive_file.write_bytes(archive_file.read_bytes()[:-1])
        self.assertIn("Unpack it again", self.runs_offline(script, "install", "moono").stderr)
        script.with_name("muchq-releases.json").write_text("[{")
        result = self.runs_offline(script, "list")
        self.assertIn("Unpack it again", result.stderr)
        self.assertNotIn("GitHub", result.stderr)

    def test_offline_speaks_only_for_its_folder(self):
        self.installed("Panini", "MuchQ Panini 1.0.0", "1.0.0")
        script = self.offline(("Moono", "1.2.0"))
        self.assertIn("Panini 1.0.0 stays, as there is nothing newer in this folder",
                      self.runs_offline(script, "update").stdout)
        self.assertIn("in this folder", self.runs_offline(script, "install", "quokka").stderr)

    def test_install_all_goes_by_the_channel(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Panini", "1.0.0", beta=True)
        self.succeeds("install", "--all")
        self.assertEqual([p.name for p in self.folder.iterdir()], ["Moono.vst3"])
        self.succeeds("install", "--all", "--beta")
        self.holds("Panini", "MuchQ Panini 1.0.0")

    def test_install_needs_names_or_all_and_not_both(self):
        self.github.release("Moono", "1.0.0")
        for names in ([], ["--all", "moono"]):
            self.assertIn("usage", self.fails("install", *names))
        self.assertFalse(self.folder.exists())

    def test_doesnt_take_the_offline_installer_for_a_plugin(self):
        self.github.release("MuchQ-Plug-Ins", "2027.01.15")
        self.assertEqual(self.succeeds("list"), "")

    # What it didn't install

    def test_leaves_alone_what_it_didnt_install(self):
        self.github.release("Moono", "1.0.0")
        self.github.release("Moono", "2.0.0", beta=True)
        cases = {
            "another maker's": ("Other vendor. Compatible with MuchQ", None),
            "a newer beta unpacked by hand": ("MuchQ Moono 2.0.0", None),
            "an unreadable record": ("MuchQ Moono 2.0.0", "garbage"),
            "a record without a digest": ("MuchQ Moono 2.0.0", "0.1.0"),
        }
        for case, (content, version) in cases.items():
            with self.subTest(case):
                shutil.rmtree(self.folder, ignore_errors=True)
                self.by_hand("Moono", content)
                if version:
                    self.record("Moono", version)
                why = "muchq-plugins didn't install this copy"
                self.assertIn(why, self.succeeds("update"))
                self.assertIn(why, self.fails("install", "moono"))
                self.assertIn(why, self.fails("remove", "moono"))
                self.assertIn(why, self.succeeds("list"))
                self.holds("Moono", content)

    def test_leaves_alone_what_was_unpacked_over_what_it_installed(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        self.github.release("Moono", "1.1.0")
        self.unpack_over("Moono", "MuchQ Moono 2.0.0")
        why = "muchq-plugins didn't install this copy"
        self.assertIn(why, self.succeeds("update"))
        self.assertIn(why, self.fails("install", "moono"))
        self.assertIn(why, self.fails("remove", "moono"))
        self.holds("Moono", "MuchQ Moono 2.0.0")

    def test_leaves_alone_what_changes_during_the_download(self):
        self.github.release("Moono", "1.1.0")
        bundle = self.folder / "Moono.vst3"
        ours, theirs = "MuchQ Moono 1.0.0", "MuchQ Moono 2.0.0"
        cases = {
            "another copy unpacked over it": (ours, lambda: self.unpack_over("Moono", theirs), theirs),
            "one unpacked where there was none": (None, lambda: self.unpack_over("Moono", theirs), theirs),
            "another version installed": (ours, lambda: self.record("Moono", "2.0.0 " + digest(ours)), ours),
            "the one there deleted": (ours, lambda: shutil.rmtree(bundle), None),
        }
        for case, (before, meanwhile, after) in cases.items():
            with self.subTest(case):
                shutil.rmtree(self.folder, ignore_errors=True)
                self.folder.mkdir()
                if before:
                    self.installed("Moono", before, "1.0.0")
                self.github.meanwhile = meanwhile
                self.assertIn("changed during the download", self.fails("install", "moono"))
                if after:
                    self.holds("Moono", after)
                else:
                    self.assertEqual(list(self.folder.iterdir()), [])

    def test_says_nothing_of_plugins_with_other_names(self):
        self.github.release("Moono", "1.0.0")
        self.by_hand("Other", "another maker's")
        self.assertNotIn("Other", self.succeeds("update") + self.succeeds("list"))

    def test_installs_once_the_other_is_gone(self):
        self.github.release("Moono", "1.0.0")
        self.by_hand("Moono", "MuchQ by hand")
        self.assertIn("Delete it", self.fails("install", "moono"))
        shutil.rmtree(self.folder / "Moono.vst3")
        self.succeeds("install", "moono")
        self.holds("Moono", "MuchQ Moono 1.0.0")

    # Removing

    def test_removes_offline_and_leaves_everything_else(self):
        self.github.release("Moono", "1.0.0")
        self.succeeds("install", "moono")
        self.by_hand("Other", "another maker's")
        presets = self.home / ".config/MuchQ/Moono"
        presets.mkdir(parents=True)
        self.github.shutdown()
        self.github.server_close()
        self.succeeds("remove", "moono")
        self.assertEqual([p.name for p in self.folder.iterdir()], ["Other.vst3"])
        self.assertTrue(presets.exists())
        self.assertIn("isn't installed", self.fails("remove", "moono"))

    def test_removes_the_one_named_exactly(self):
        self.installed("Moono", "MuchQ")
        self.installed("moono", "MuchQ")
        self.succeeds("remove", "moono")
        self.assertEqual([p.name for p in self.folder.iterdir()], ["Moono.vst3"])

    def test_removes_a_link_and_not_what_it_points_to(self):
        self.installed("Moono", "MuchQ build")
        build = self.home / "build"
        (self.folder / "Moono.vst3").rename(build)
        (self.folder / "Moono.vst3").symlink_to(build)
        self.succeeds("remove", "moono")
        self.assertEqual(list(self.folder.iterdir()), [])
        self.assertTrue((build / "Contents/x86_64-linux/Moono.so").exists())

    # Listing

    def test_lists_what_is_installed_and_what_is_newer(self):
        for name in ("Moono", "Quokka", "Trucks"):
            self.github.release(name, "1.0.0")
        self.github.release("Panini", "1.0.0", beta=True)
        self.succeeds("install", "moono", "quokka")
        self.github.release("Moono", "1.0.1")
        lines = [line for line in self.succeeds().splitlines() if line and not line.startswith(" ")]
        self.assertEqual([line.split(None, 1) for line in lines], [
            ["EFFECTS"],
            ["Moono", "1.0.0, and 1.0.1 is out"],
            ["Panini", "not installed (1.0.0, a beta)"],
            ["Quokka", "1.0.0"],
            ["Trucks", "not installed (1.0.0)"],
        ])
        self.assertEqual(self.succeeds(), self.succeeds("list"))
        for args in (["list", "--beta"], ["--beta"]):
            self.assertIn("Panini    not installed (1.0.0)", self.succeeds(*args))

    def sections(self, output):
        """The plug-ins under each heading, in order."""
        found = {}
        for line in output.splitlines():
            if line.isupper():
                names = found.setdefault(line, [])
            elif line and not line.startswith(" "):
                names.append(line.split()[0])
        return found

    def test_lists_instruments_apart_from_effects(self):
        # Neither is known to the script, and only a synth's release has an app.
        self.github.release("Zither", "1.0.0", synth=True)
        self.github.release("Airy", "1.0.0")
        self.github.release("Gong", "1.0.0", beta=True, synth=True)
        self.github.release("Chorus", "1.0.0", beta=True)
        expected = {"INSTRUMENTS": ["Gong", "Zither"], "EFFECTS": ["Airy", "Chorus"]}
        for channel in ([], ["--beta"]):
            output = self.succeeds("list", *channel)
            self.assertEqual(self.sections(output), expected)
            self.assertEqual(list(self.sections(output)), ["INSTRUMENTS", "EFFECTS"])
            self.assertIn("\n\nEFFECTS\n", output)

    def test_lists_studio_first_as_an_app(self):
        self.github.studio("0.4.0")
        self.github.release("Moono", "1.0.0", synth=True)
        self.github.release("Quokka", "1.0.0")
        sections = self.sections(self.succeeds("list"))
        self.assertEqual(list(sections.items()),
                         [("APPS", ["Studio"]), ("INSTRUMENTS", ["Moono"]), ("EFFECTS", ["Quokka"])])

    def test_a_synth_goes_by_its_newest_version_of_all(self):
        self.github.release("Moono", "1.0.0")  # From before synths had apps.
        self.succeeds("install", "moono")
        self.github.release("Moono", "1.10.0", beta=True, synth=True)
        self.github.release("Moono", "1.9.0")
        self.assertEqual(self.sections(self.succeeds("list")), {"INSTRUMENTS": ["Moono"]})

    def test_lists_what_is_installed_and_no_longer_released(self):
        self.github.release("Moono", "1.0.0", synth=True)
        self.github.release("Quokka", "1.0.0")
        self.succeeds("install", "quokka")
        del self.github.releases[0]
        self.assertEqual(self.sections(self.succeeds("list")), {"INSTRUMENTS": ["Moono"], "OTHERS": ["Quokka"]})

    def test_says_what_each_is_as_the_mac_installer_does(self):
        apps = SCRIPT.parent.parent
        about = {path.parts[-3]: json.loads(path.read_text())["about"] for path in apps.glob("*/docs/poster.json")}
        self.assertGreater(len(about), 10)
        self.github.studio("1.0.0")
        for name in {*about} - {"studio"}:
            self.github.release(name.capitalize(), "1.0.0")
        self.github.release("Newer", "1.0.0")  # Than the script, so there is nothing to say of it.
        listed = {}
        for line in self.succeeds("list").splitlines():
            self.assertLessEqual(len(line), 80)
            if not line or line.isupper():
                continue
            if line.startswith(" "):
                listed[name] = f"{listed[name]} {line.strip()}".strip()
            else:
                name = line.split()[0].lower()
                listed[name] = ""
        self.assertEqual(listed, {**about, "newer": ""}, "ABOUT in muchq-plugins should say what docs/poster.json does")

    def test_refuses_other_systems(self):
        self.github.release("Moono", "1.0.0")
        for other in ("machine = lambda: 'aarch64'", "system = lambda: 'Darwin'"):
            code = SABOTAGE.format(script=str(SCRIPT), trouble="pass").replace(
                "rename =", f"import platform; platform.{other}\nrename =", 1)
            self.assertIn("x86_64", self.fails(command=[sys.executable, "-B", "-W", "ignore", "-c", code]))


if __name__ == "__main__":
    unittest.main()
