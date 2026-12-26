# Prepare a reLink release

Use a Windows x64 checkout with the [build prerequisites](../README.md#test-the-development-build).
Close the game and wait for the companion to finish. The installer refuses
to work while either process is active, including in another installation.

## Build the packages

In the repository root, run this command with the path to a trusted
previous standalone ZIP. Verify its published checksum first. Give each
attempt a fresh version label.

```powershell
python -B tools/package_release.py 2.1.2 --previous .\build\packages\reLink-2.1.1\reLink.zip
```

The label sets the Windows file and product versions for the DLL, deployment host,
and Author Kit checker. Local builds default to `2.1.2-dev`. The build
checks each binary's name, description, and version. The player download
uses `reLink.zip`. Packaging uses the label for the Author Kit ZIP.
It does not set a tag, change repository
visibility, publish a release, or identify a source revision. Record the
revision and any uncommitted edits alongside test results. Use a clean
checkout for the final candidate.

The command runs TestBatch.cmd once. It checks imports for the standalone
DLL, host, and checker, creates two ZIPs, and reads them back. The installer
runs in a temporary game tree using an inert game file. The previous ZIP
enables upgrade, rollback to the old pair, and removal checks. Without
`--previous`, only clean installation, removal, undo removal, and removal
again are exercised. Test copies of unrelated settings and mods must
survive every step.

Only a successful run creates the named folder under `build/packages`.
Keep these three files together.

| File | Audience | Contents |
| --- | --- | --- |
| `reLink.zip` | Players | One DLL with embedded notices |
| `reLink-<version>-AuthorKit.zip` | Authors | Checker, guides, SDK, examples, templates, icon browser, and notices |
| `SHA256SUMS.txt` | Both | SHA-256 digest for each ZIP |

The player ZIP contains no client mods or profiles. Follow the [installation instructions](Installation.md). The author
kit is for use outside the game. Its local Markdown links are checked
against ZIP members. Online references and heading anchors require separate
review. Never use source-only archives as player downloads.

## Publish on GitHub

Publish the verified player and Author Kit ZIPs under the matching version tag.
Include both SHA-256 hashes from the local checksum file in the release notes.
Check the README download link after marking the release latest.

## Before public release

Complete the [source and asset review](PublicReadiness.md) before
preparing a public snapshot. Keep the MIT license in the repository and in distributed packages.

- Use the same package hashes for live checks and publication. Record the
  storefront, game version, build hashes, and outcomes in the
  [regression plan](Regression.md#standalone-release-check).
- Test standalone and paired Steam 1.004 and 1.005 with copied saves.
  Repeat startup recovery, normal restart, external deployment, and
  removal. Keep the [outstanding field checks](Steam1005Validation.md#remaining-checks)
  separate from the packaging results.
- Review third-party notices, licensing, embedded assets, source, and
  release history. Check the actual author ZIP for content intended
  for distribution. Keep private traces, test saves, and downloaded mods
  outside the repository and packages.
- Preserve a private backup before preparing the public single-commit
  history. Confirm the public repository and release plan before changing
  history, visibility, or published assets. Update player-facing version
  links when the new release is available.
