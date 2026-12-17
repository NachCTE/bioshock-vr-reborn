# Roadmap and backlog

The [GitHub Project "BioShock VR roadmap"](https://github.com/users/NachCTE/projects/3) is the only record of open work: what is left, in what state, in what order, and what comes next.
No file in this repository tracks open work.
Do not add checkboxes, "next steps" lists or status tables to any file; the docs say how things work and why, the board says what is left to do.
The full milestone text, with every acceptance test and checkbox as of 2026-12-16, is frozen in [`archive/ROADMAP.md`](archive/ROADMAP.md) and [`archive/bioshockinfinite/ROADMAP.md`](archive/bioshockinfinite/ROADMAP.md).

## What goes on the board

- Every task is an issue in `NachCTE/bioshock-vr-reborn` with the `backlog` label.
- Player reports are issues without that label; once one is accepted as work, it gets the label and joins the board.
- Open pull requests sit on the board with the status In review.
- Draft items are not used: a draft cannot have sub-issues, dependencies or a linked pull request.

## Fields

| Field | Values | Meaning |
|---|---|---|
| Status | Todo, In Progress, In review, Headset check, Done | Headset check: built and checked in the simulator, waiting for a verdict in the headset |
| Game | BS1, BS2, Infinite, All games | which mod the work is for |
| Area | Controls, Aim, Hands & body, Comfort, UI/HUD, Rendering, Tools, Release, Port | the part of the mod it touches |
| Kind | Feature, Bug, Headset check, Research, Chore | Headset check: the task itself is a verdict in the headset |
| Step | M7.5 ... M10.2, I7 ... I11, I-next, Polish, Post-v1 | the milestone it belongs to (see below) |
| Feature | Arm IK, Recenter & height, Controller glyphs, ... | the same capability across games; set it when another game has or may want the same thing |

Every item has Game, Area, Kind and Step set; the Triage view lists the ones that do not.

## Structure

- A task with parts is a parent issue with sub-issues; it closes when its parts do.
  Each open milestone's acceptance issue is the parent of that milestone's tasks.
- Order between tasks is a "blocked by" relationship on the issue (the issue's Relationships sidebar), never a line in a title or body.
- A pull request names its issue with `Closes #N`, so merging it closes the issue and the board moves it to Done.
- Titles read `[Area] Game: what`, for example `[Hands] BS2: grip calibration press and step buttons in F10`.
  The body says what is wrong or wanted and ends with "Done when".

## Views

| View | Shows |
|---|---|
| All | every item |
| Board | open items by Status |
| BS1, BS2 | that game's open items (and All games), by Area |
| Infinite | Infinite's open items, by Step |
| Feature parity | every item with a Feature, by Feature: a feature with no item for a game is a gap |
| Headset queue | open Headset check items by Game, to plan one headset session per game |
| Steps | open items by milestone |
| Epics | parent issues with their sub-issue progress |
| Triage | items missing their Area |
| Done | finished items |

## From the command line

```
gh project item-list 3 --owner NachCTE -L 300 --format json   # every item with its fields
gh issue list -R NachCTE/bioshock-vr-reborn -l backlog         # open backlog issues
```

## Creating an issue

Search the board first (`gh issue list -R NachCTE/bioshock-vr-reborn -l backlog --search "<words>"`); extend an existing issue rather than open a second one.
An issue is complete when it has all of these:

1. A title `[Area] Game: what` and a body that says what is wrong or wanted and ends with "Done when ...".
2. The label `backlog`.
3. A place on the board, with Status Todo and Game, Area, Kind and Step set.
4. Feature set, when the same capability exists or is wanted in another game.
5. A parent, when it is part of a bigger task or of an open milestone (the milestone's acceptance issue).
6. A "blocked by" link to each issue that has to land first.

**On github.com:** Issues > New issue > blank issue, write the title and body.
In the sidebar pick the `backlog` label, then under Projects pick "BioShock VR roadmap" and set Status, Game, Area, Kind, Step and Feature right there.
Under Relationships, "Add parent" sets the parent and "Mark as blocked by" adds a dependency.

**With gh:**

```
gh issue create -R NachCTE/bioshock-vr-reborn -l backlog -t "[Area] Game: what" -b "What is wrong or wanted. Done when ..."
gh project item-add 3 --owner NachCTE --url <issue url> --format json   # prints the item id
gh project field-list 3 --owner NachCTE --format json                    # each field's id and its options' ids
gh project item-edit --project-id PVT_kwHOBD23r84Bv7bz --id <item id> --field-id <field id> --single-select-option-id <option id>
```

Run `gh project item-edit` once per field: Status, Game, Area, Kind, Step, and Feature when it applies.
Parent and dependency take the issues' node ids (`gh issue view <N> -R NachCTE/bioshock-vr-reborn --json id`):

```
gh api graphql -f query='mutation($p:ID!,$c:ID!){addSubIssue(input:{issueId:$p,subIssueId:$c}){clientMutationId}}' -f p=<parent id> -f c=<issue id>
gh api graphql -f query='mutation($a:ID!,$b:ID!){addBlockedBy(input:{issueId:$a,blockingIssueId:$b}){clientMutationId}}' -f a=<issue id> -f b=<blocking issue id>
```

## Milestones

The Step field names the milestone.
A milestone with no open issue on the board is done.
I-next is Infinite work that waits on the game's newer build, Polish is cleanup before a release, Post-v1 is new work after the first full release.

| Step | BioShock Remastered and BioShock 2 Remastered |
|---|---|
| M0 | Skeleton: inject, log, overlay |
| M1 | De-risk battery |
| M2 | Headset bring-up: mono big screen |
| M3 | 6DoF head camera |
| M4 | Stereo |
| M5 | Motion controllers and menu interaction |
| M6 | Decoupled aim |
| M7 | Visible hands and weapons |
| M7.5 | Body and head decoupling |
| M8 | Release and HUD usability |
| M9 | Comfort, UI, config and release polish |
| M10 | BioShock 2 Remastered adapter (M10.1 motion controls, M10.2 presentation) |

BioShock Infinite's milestones I0-I11 are listed in [`bioshockinfinite/ROADMAP.md`](bioshockinfinite/ROADMAP.md).
