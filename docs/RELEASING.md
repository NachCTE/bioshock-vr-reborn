# Releasing

How a build of this fork reaches a GitHub release. The workflows live in `.github/workflows/`.

## The build

`build.yml` builds the Release DLLs on a GitHub-hosted `windows-2022` runner and packs the zip with
`tools\package.ps1`, the same script a maintainer runs by hand. It checks out the submodules and the
full history, so the DLL's build id (`git describe`) matches a local build. The zip is uploaded as a
workflow artifact for seven days.

Every action is pinned to a full commit SHA, with its version in a comment beside it. To update one,
replace both with the new release's tag and the commit that tag points to.

It runs when another workflow calls it, or by hand from the Actions tab (Run workflow). A build of every
pull request into `main` is written in but commented out; remove the `#` on the two `pull_request`
lines to turn it on.

## Releases

Releases (`vX.Y.Z`) are cut by hand by the repository owner: the `v*` tags are protected by the "Protect release
tags" ruleset, and only an admin can create them. Build the zip with `tools\package.ps1` (or take it from a run of
`build.yml`) and attach it to the release.
The release text is `docs/releases/vX.Y.Z.md`, one file per release, committed with the version bump.
Notes for v0.8.3 and older are frozen in `docs/archive/RELEASE_NOTES.md`.

## Nightly builds

`nightly.yml` runs every day at 18:00 UTC (GitHub can start it a few minutes late) and can be run by
hand from the Actions tab. It publishes only when `main` has commits that neither the last nightly nor
the last release has; otherwise it stops after the check.

A nightly is a prerelease tagged `nightly-<yyyymmdd>` (UTC date), for example `nightly-20261216`, with
`bioshock-vr-v<version>-nightly-20261216.zip` attached (the version is the one in `CMakeLists.txt`). It is
never marked Latest. A second run on the same day adds the time: `nightly-20261216-1930`. The text lists
the commits since the previous nightly, or since the last release when that is newer, with a compare
link. The newest 14 nightlies are kept; older ones lose their release and their tag.

The nightly tags do not start with `v`, so the release-tag ruleset does not apply to them and the
workflow token can create and delete them.

## Repository settings the workflows need

Done once by a repository admin: Settings > Actions > General: Actions allowed, and under Workflow
permissions "Read and write permissions" (the nightly creates its release and tag with the workflow
token).
