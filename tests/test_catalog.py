import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from tools.catalog import ROOT, asset, validate


class CatalogTest(unittest.TestCase):
    def setUp(self):
        self.data = json.loads((ROOT / "catalog.json").read_text())
        self.apps = self.data["apps"]
        self.first = self.apps[0]
        self.build = next(iter(self.first["builds"].values()))

    def reject(self):
        with self.assertRaises(ValueError):
            validate(self.data)

    def test_catalog(self):
        validate(self.data)
        for app in self.apps:
            for arch, build in app["builds"].items():
                self.assertEqual(asset(app, arch, build),
                                 f'{app["id"]}-{arch}-{build["sha256"]}.hpkg')

    def test_sente_releases(self):
        self.assertTrue(self.data["external"])
        for app in self.data["external"]:
            self.assertFalse(app["hidden"])
            self.assertEqual(app["repository"], "sente-os/" + app["id"])
            for arch, build in app["builds"].items():
                platform = "airos" if arch == "arm64" else "haiku"
                self.assertEqual(asset(app, arch, build),
                                 f'{app["id"]}-{build["version"]}-{platform}-{arch}.hpkg')

    def test_sente_icons(self):
        assets = ROOT / "assets"
        resources = (assets / "airStore.rdef").read_text()
        for app in self.data["external"]:
            key = app["id"]
            with self.subTest(app=key):
                self.assertIn(f""", "{key}") #'VICN' import "{key}.hvif";""", resources)
                self.assertTrue((assets / f"{key}.hvif").read_bytes().startswith(b"ncif"))

    def test_stage_skips_external_releases(self):
        build = next(iter(self.data["external"][0]["builds"].values()))
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run([sys.executable, ROOT / "tools/catalog.py", "stage", folder,
                            "--release", build["release"], "--output", folder],
                           capture_output=True, check=True)
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_legacy_catalog(self):
        external = self.data.pop("external")
        apps = validate(self.data)
        self.assertTrue(all(app["id"] not in apps for app in external))

    def test_external_repository(self):
        app = self.data["external"][0]
        for invalid in ("sente-os/other", "other/" + app["id"], "sente-os/../other", ""):
            with self.subTest(invalid=invalid):
                app["repository"] = invalid
                self.reject()

    def test_external_tag(self):
        self.data["external"][0]["builds"]["arm64"]["release"] = "latest"
        self.reject()

    def test_external_in_legacy_catalog(self):
        self.apps.append(self.data["external"].pop())
        self.reject()

    def test_legacy_dependency_on_external(self):
        self.build["requires"] = [self.data["external"][0]["id"]]
        self.reject()

    def test_duplicate(self):
        self.apps.append(self.first)
        self.reject()

    def test_dependency_cycle(self):
        self.build["requires"] = [self.first["id"]]
        self.reject()

    def test_missing_dependency(self):
        self.build["requires"] = ["unknown_dependency"]
        self.reject()

    def test_digest(self):
        self.build["sha256"] = "xyz"
        self.reject()

    def test_release_path(self):
        self.build["release"] = "../latest"
        self.reject()

    def test_id(self):
        self.first["id"] = "foo/bar"
        self.reject()

    def test_long_tag(self):
        self.build["release"] = "v" * 129
        self.reject()

    def test_no_visible_apps(self):
        self.data["apps"] = [dict(id="support", hidden=True, builds=self.first["builds"])]
        self.reject()

    def test_architecture(self):
        self.first["builds"]["x86"] = self.build
        self.reject()

    def test_third_party(self):
        self.first.update(id="sample", name="Sample", publisher="Independent developer", craft=False)
        self.assertIn("sample", validate(self.data))

    def test_explicit_url(self):
        self.build["url"] = "https://example.com"
        self.reject()
