"""Verify pinned HPKGs against their public GitHub releases."""
import json
from urllib.request import urlopen

from catalog import ROOT, asset, validate


def verify(apps):
    releases = {}
    for app in apps.values():
        repository = app.get("repository", "airos-works/airStore")
        for arch, build in app["builds"].items():
            tag = build["release"]
            key = (repository, tag)
            if key not in releases:
                url = f"https://api.github.com/repos/{repository}/releases/tags/{tag}"
                with urlopen(url, timeout=30) as response:
                    release = json.load(response)
                if release["draft"]:
                    raise ValueError(f"{repository} {tag} is unpublished")
                releases[key] = {entry["name"]: entry for entry in release["assets"]}
            name = asset(app, arch, build)
            entry = releases[key].get(name, {})
            download = f"https://github.com/{repository}/releases/download/{tag}/{name}"
            if (entry.get("size") != build["bytes"] or entry.get("state") != "uploaded"
                    or entry.get("browser_download_url") != download
                    or entry.get("digest") != "sha256:" + build["sha256"]):
                raise ValueError(f"missing or mismatched asset: {repository} {tag}/{name}")
    print(f"Verified {len(apps)} packages in {len(releases)} releases")


if __name__ == "__main__":
    verify(validate(json.loads((ROOT / "catalog.json").read_text())))
