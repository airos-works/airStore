# Adding or updating an app

## Submit an app for review

Open an issue with the publisher, upstream source and revision, license, distribution permission, reproducible build instructions, target architectures, required system features, dependency list and test results. Include the proposed listing text and any limitations. Keep executable submissions out of Git. A maintainer builds or obtains the exact candidate packages for review.

Before publication, review the package contents, executable architecture, Deskbar links, signatures, licenses, dependency versions, writable files, install scripts, network use and background jobs. Reject collisions with system package names and other publishers’ IDs. Test install, launch, update from an earlier release and removal on a clean air/OS machine or disposable VM for each supported architecture. Record the results and any known limitations in the pull request.

## Reference an external release

Keep the approved directory in [catalog.json](catalog.json). For [Sente](https://github.com/sente-os), add a visible listing to the top-level `external` array. Existing clients that only understand airStore-hosted packages read the `apps` array, so those packages must remain installable without any external listing.

Use the publisher `Sente` and set `repository` to the GitHub slug `sente-os/<id>`. Pin each reviewed build’s exact tag in `release` and HPKG version in `version`, including the package revision. For example, Bento tag `0.3.6` provides `bento-0.3.6-1-haiku-x86_64.hpkg` and `bento-0.3.6-1-airos-arm64.hpkg`. Verify the package identity and record the size and SHA-256 of the tested download. Only list architectures that passed review.

Run `python3 tools/catalog.py check`, `python3 -m unittest discover -s tests` and `python3 tools/verify_assets.py`. Submit the metadata and test results for review. Leave packages upstream. For a Sente app, copy `package/pictures/icon.hvif` from the reviewed tag to `assets/<id>.hvif`, check that its license matches `assets/sente-LICENSE` and register it in `assets/airStore.rdef` as a `VICN` resource named after the app ID. The staging command skips external entries. The client never enumerates upstream repositories or selects a newer tag on its own.

## Prepare an airStore-hosted package

Edit the `apps` array in [catalog.json](catalog.json) on a branch. For metadata changes, edit the existing listing and open a pull request. For a new app, copy a visible listing, set its stable `id` to the HPKG name, supply the actual publisher, and start with an empty `builds` object. Use an existing group, a short category, a six-digit RGB accent, ISO date and plain text. Set `craft` and `hidden` to false. Additional apps use the system application icon until a client build includes their artwork.

For each supported architecture, pin the reviewed binaries using the matching air/OS SDK’s host `package` tool. Use a new tag for each release. The example below assumes the metadata for `example` is ready and the packages are in a local directory named `candidates`.

```sh
tag=packages-20261222
. /data1/airos/sdk/x86_64/env.sh
python3 tools/catalog.py pin --tool "$TOOLS/package/package" --release "$tag" candidates/example-*.hpkg
python3 tools/catalog.py check
python3 -m unittest discover -s tests
python3 tools/catalog.py stage candidates --tool "$TOOLS/package/package" --release "$tag"
```

The pin command reads each HPKG, verifies its canonical filename, then records its version, size and digest. Raise the HPKG revision for changed bytes so installed users see an update. Set each build’s `requires` to the IDs of other catalog packages it needs on that architecture. A support-only entry has just `id`, `hidden: true` and `builds`. For architecture-neutral support packages, use `pin --arch x86_64` or `pin --arch arm64` to specify the consuming architecture. Run the checks again after editing dependencies.

## Publish reviewed packages

Only release maintainers publish artifacts. Check the staged files against the reviewed list. Use a fresh staging directory and upload only approved binaries. Keep old releases available for earlier clients.

```sh
gh release create "$tag" build/releases/"$tag"/*.hpkg --target main --latest=false --title "$tag" --notes-file release-notes.md
python3 tools/verify_assets.py
```

Include source links, license information and build provenance in the release notes. Submit the catalog diff for maintainer review. The Catalog workflow runs without release permissions and checks every referenced asset’s name, byte count and digest through GitHub’s API. A public binary alone does not make an app appear in the store. Merge the listing only after the maintainer has approved the app and the checks pass. Test **Refresh catalog** on an existing client.

To withdraw a listing, remove the entry and update any dependents in the same change. Installed packages stay installed. If a binary must be revoked, also withdraw the affected release asset, since old embedded catalogs can still reference it.
