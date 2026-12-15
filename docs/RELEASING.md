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

## Releases: release-please

`release-please.yml` runs on every push to `main`. It reads the conventional commits since the last
release and keeps one release pull request open that bumps `VERSION` in `CMakeLists.txt` (the line
marked `x-release-please-version`) and adds the new entry to `CHANGELOG.md`. The changelog follows
the conventional-changelog sections: `feat` (Features), `fix` (Bug Fixes), `perf`, `revert` and
breaking changes. `docs`, `build`, `tools`, `chore` and merge commits stay out. A `feat` raises the
minor version, a `fix` the patch, a `!` or `BREAKING CHANGE:` the major.

Merging the release pull request makes release-please tag the merge commit `vX.Y.Z` and create the
GitHub release. The same run then builds that commit and attaches `bioshock-vr-vX.Y.Z.zip`.

The release text is the generated changelog entry, unless `docs/releases/vX.Y.Z.md` exists in the
released commit: then that file becomes the release text. To write the notes by hand, take the
version from the release PR's title and land that file on `main` (a `docs:` commit, which stays out
of the changelog) before merging the release PR. Do not push it to the release PR's branch:
release-please rewrites that branch whenever `main` moves.

**Rebase a pull request onto `main` before merging it** (or merge it with GitHub's Rebase or Squash
button). release-please reads `main` newest first by commit date and stops at the last release
commit. A commit dated before the last release that arrives later through a plain merge sorts below
that point, so it is left out of the changelog and of the version bump. A rebase gives the commits
the date of the rebase.

Configuration: `release-please-config.json` and `.release-please-manifest.json` (the last released
version). Counting starts after v1.2.0 (`bootstrap-sha` is the v1.2.0 commit).

## Nightly builds

`nightly.yml` runs every day at 18:00 UTC (GitHub can start it a few minutes late) and can be run by
hand from the Actions tab. It publishes only when `main` has commits that neither the last nightly nor
the last release has; otherwise it stops after the check.

A nightly is a prerelease tagged `v<last release>-nightly-<yyyymmdd>` (UTC date), for example
`v1.1.0-nightly-20261215`, with `bioshock-vr-v1.1.0-nightly-20261215.zip` attached. It is never marked
Latest. A second run on the same day adds the time: `v1.1.0-nightly-20261215-1930`. The text lists
the commits since the previous nightly, or since the last release when that is newer, with a compare
link. The newest 14 nightlies are kept; older ones lose their release and their tag.

release-please ignores the nightlies: it only takes a release whose version equals the one in
`.release-please-manifest.json`.

## Repository settings the workflows need

Done once by a repository admin:

1. Settings > Actions > General: Actions allowed. Under Workflow permissions, "Read and write
   permissions" and "Allow GitHub Actions to create and approve pull requests" (release-please opens
   its PR with the workflow token).
2. Settings > Rules > Rulesets > "Protect release tags": add "GitHub Actions" to the bypass list.
   Without it the workflow token cannot create the `v*` tags, nor delete old nightly tags.
