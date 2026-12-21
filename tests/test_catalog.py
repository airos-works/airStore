import json
import unittest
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
                self.assertEqual(asset(app["id"], arch, build),
                                 f'{app["id"]}-{arch}-{build["sha256"]}.hpkg')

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
