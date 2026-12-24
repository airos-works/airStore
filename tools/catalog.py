#!/usr/bin/env python3
"""Validate the reviewed catalog and stage immutable GitHub release assets."""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ARCHES = {"arm64", "x86_64"}
GROUPS = {"Documents", "Design & photo", "Video", "Communication", "Developer", "Utilities"}
ID = r"[a-z0-9][a-z0-9_+.]*"
VERSION = r"[a-zA-Z0-9][a-zA-Z0-9_+.~]*-[1-9][0-9]*"


def require(ok, where):
    if not ok:
        raise ValueError(where)


def validate_listing(app, key, external):
    fields = {"name": 64, "publisher": 80, "category": 48, "tagline": 100,
              "about": 600, "notes": 400, "updated": 10}
    expected = set(fields) | {"id", "group", "craft", "accent", "builds", "hidden"}
    if external:
        expected.add("repository")
        require(app.get("repository") == f"sente-os/{key}" and app.get("publisher") == "Sente",
                f"{key}: unsupported repository")
    require(set(app) == expected, key)
    for name, limit in fields.items():
        value = app[name]
        require(isinstance(value, str) and value.strip() and value.isprintable()
                and len(value) <= limit, f"{key}: {name}")
    datetime.date.fromisoformat(app["updated"])
    require(app["group"] in GROUPS and re.fullmatch("[0-9a-f]{6}", app["accent"])
            and type(app["craft"]) is bool and type(app["hidden"]) is bool, key)


def validate_build(build, app, arch):
    key = app["id"]
    require("any" not in build or (app["hidden"] and build["any"] is True), key)
    require(set(build) - {"any"} == {"version", "sha256", "bytes", "requires", "release"}
            and re.fullmatch(VERSION, build["version"]) and len(build["version"]) <= 128
            and re.fullmatch("[0-9a-f]{64}", build["sha256"])
            and type(build["bytes"]) is int and 0 < build["bytes"] < 2**31
            and re.fullmatch("[a-zA-Z0-9][a-zA-Z0-9_.-]*", build["release"])
            and len(build["release"]) <= 128 and isinstance(build["requires"], list)
            and len(set(build["requires"])) == len(build["requires"]), f"{key}: {arch}")
    if "repository" in app:
        require(build["release"] == build["version"].rsplit("-", 1)[0],
                f"{key}: upstream tag must match the version")


def validate(data):
    require(set(data) - {"external"} == {"schema", "apps"} and data["schema"] == 1, "catalog schema")
    apps = data["apps"]
    external = data.get("external", [])
    require(isinstance(apps, list) and apps and isinstance(external, list)
            and len(apps) + len(external) <= 500, "app list")
    seen = {}
    for index, app in enumerate(apps + external):
        key = app["id"]
        require(re.fullmatch(ID, key) and len(key) <= 128 and key not in seen, f"invalid or duplicate id {key}")
        seen[key] = app
        if app.get("hidden") is True:
            require(index < len(apps) and set(app) == {"id", "hidden", "builds"}, key)
        else:
            validate_listing(app, key, index >= len(apps))
        require(app["builds"] and set(app["builds"]) <= ARCHES, f"{key}: architecture")
        for arch, build in app["builds"].items():
            validate_build(build, app, arch)

    for arch in ARCHES:
        require(any(arch in app["builds"] and not app["hidden"] for app in apps),
                f"{arch}: no visible apps")
        done = set()

        def visit(key, path):
            require(key not in path and key in seen and arch in seen[key]["builds"],
                    f"{arch}: bad dependency {path} -> {key}")
            if path and "repository" not in seen[path[-1]]:
                require("repository" not in seen[key], f"{arch}: legacy dependency on {key}")
            if key not in done:
                for dep in seen[key]["builds"][arch]["requires"]:
                    visit(dep, path + [key])
                done.add(key)

        for key, app in seen.items():
            if arch in app["builds"]:
                visit(key, [])
    return seen


def inspect(tool, path):
    info = subprocess.check_output([tool, "list", "-i", path], text=True)
    def field(name):
        return re.search(rf"^\s*{name}: (.+)$", info, re.M)[1].strip()
    key, arch, version = field("name"), field("architecture"), field("version")
    require(path.name == f"{key}-{version}-{arch}.hpkg", f"wrong identity: {path}")
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return key, arch, dict(version=version, bytes=path.stat().st_size, sha256=digest.hexdigest())


def asset(app, arch, build):
    key = app["id"]
    if "repository" in app:
        platform = {"arm64": "airos", "x86_64": "haiku"}[arch]
        return f'{key}-{build["version"]}-{platform}-{arch}.hpkg'
    return f'{key}-{arch}-{build["sha256"]}.hpkg'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["check", "pin", "stage"])
    parser.add_argument("paths", type=Path, nargs="*")
    parser.add_argument("--catalog", type=Path, default=ROOT / "catalog.json")
    parser.add_argument("--tool", default="package")
    parser.add_argument("--release")
    parser.add_argument("--arch", choices=sorted(ARCHES))
    parser.add_argument("--output", type=Path, default=ROOT / "build/releases")
    args = parser.parse_args()
    data = json.loads(args.catalog.read_text())
    if args.command == "pin":
        require(args.paths and args.release, "pin requires --release TAG and HPKGs")
        apps = {app["id"]: app for app in data["apps"]}
        for path in args.paths:
            key, arch, info = inspect(args.tool, path)
            require(key in apps, f"{key}: pin only accepts airStore-hosted packages")
            if arch == "any":
                require(args.arch, "pin --arch is required for architecture-neutral packages")
                arch = args.arch
                info["any"] = True
            build = apps[key]["builds"].setdefault(arch, {"requires": []})
            build.pop("any", None)
            build.update(info, release=args.release)
    apps = validate(data)
    encoded = json.dumps(data, ensure_ascii=False, indent=2) + "\n"
    require(len(encoded.encode()) <= 1024 * 1024, "catalog too large")
    if args.command == "pin":
        args.catalog.write_text(encoded)
    else:
        require(args.catalog.read_text() == encoded, "expected canonical JSON, indent=2")
    if args.command == "stage":
        require(args.release and args.paths, "stage requires --release TAG and HPKG directories")
        # External packages stay on the publisher's release.
        for app in data["apps"]:
            key = app["id"]
            for arch, build in app["builds"].items():
                if build["release"] != args.release:
                    continue
                target = "any" if build.get("any") else arch
                name = f'{key}-{build["version"]}-{target}.hpkg'
                path = next((d / name for d in args.paths if (d / name).is_file()), None)
                require(path, f"missing {name}")
                _, _, info = inspect(args.tool, path)
                require(info.items() <= build.items(), f"unreviewed bytes: {name}")
                out = args.output / args.release
                out.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, out / asset(app, arch, build))
    print(f'{len(apps)} packages, {sum(len(a["builds"]) for a in apps.values())} builds')


if __name__ == "__main__":
    main()
