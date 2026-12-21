"""Verify that each pinned HPKG is publicly available in the airStore repository."""
import json
from urllib.request import urlopen

from catalog import ROOT, asset, validate


def verify(apps):
    releases = {}
    for key, app in apps.items():
        for arch, build in app["builds"].items():
            tag = build["release"]
            if tag not in releases:
                url = f"https://api.github.com/repos/airos-works/airStore/releases/tags/{tag}"
                with urlopen(url, timeout=30) as response:
                    release = json.load(response)
                if release["draft"]:
                    raise ValueError(f"{tag} is unpublished")
                releases[tag] = {entry["name"]: entry for entry in release["assets"]}
            name = asset(key, arch, build)
            entry = releases[tag].get(name, {})
            if (entry.get("size") != build["bytes"] or entry.get("state") != "uploaded"
                    or entry.get("digest") != "sha256:" + build["sha256"]):
                raise ValueError(f"missing or mismatched asset: {tag}/{name}")
    print(f"Verified {len(apps)} packages in {len(releases)} releases")


if __name__ == "__main__":
    verify(validate(json.loads((ROOT / "catalog.json").read_text())))
