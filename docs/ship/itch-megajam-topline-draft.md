# Draft: a top line for the MegaJam page (B3, 29 Nov)

A draft only. `itch-megajam.md` and `itch-megajam.html` stay as submitted; whether this line goes on the live MegaJam page is the owner's call (see "What the saved rules say" below).

Why: the two itch pages look nearly the same side by side, so each says at the top which one it is and links the other. The Game Off page's first line of About now reads: *This is the current version of Leafline, made for Game Off 2026, and it keeps getting updates. My Epic AI MegaJam entry stays as it was submitted on 15 November: inventivetalent.itch.io/leafline-megajam.*

## The line

Fill `[GAME OFF PAGE URL]` once the Game Off page is published (no address for it is recorded in the repo yet).

Markdown:

```
*This is the version submitted to the Epic AI MegaJam on 15 November 2026, kept as it was. The game has grown since; the current version, made for Game Off 2026, is here: [GAME OFF PAGE URL]([GAME OFF PAGE URL]).*
```

HTML, to paste at the very top of the MegaJam page's description, above `<h2>About</h2>`:

```
<p><em>This is the version submitted to the Epic AI MegaJam on 15 November 2026, kept as it was. The game has grown since; the current version, made for Game Off 2026, is here: <a href="[GAME OFF PAGE URL]">[GAME OFF PAGE URL]</a>.</em></p>
```

## What the saved rules say

Checked 29 Nov, in the repo only (nothing fetched):

- `docs/design.md`, "Jam constraints", summarises the MegaJam Official Rules as read on 12 Nov (§7(c), (e) to (i), §8, §15(c), (d), §17, no exclusivity clause, winners contacted around 29 Jan 2027). None of those lines covers editing the game page after the deadline or during judging.
- The full Official Rules text is not saved in the repo.
- The saved submission form (`docs/ship/temp/`, git-ignored, main checkout only, saved 14 Nov) has one line on changes after the deadline, and it is about Fortnite (UEFN) entries, not itch pages: "Make sure it stays active through the end of judging (January 29, 2027), and don't publish over it after the submission deadline." Otherwise it only asks for the box "I have read and agreed to the 2026 Epic AI MegaJam official rules."
- The repo's own plan (`docs/design.md`, "Two itch pages: one frozen for the MegaJam, one for Game Off"; `plan.md`) keeps the MegaJam page frozen by choice, not because a saved rule says so.

So the saved rules do not cover it. The closest line asks UEFN entrants not to change the submitted version until judging ends on 29 Jan 2027. If in doubt, the owner can check the Official Rules or ask the organisers before adding the line.
