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
