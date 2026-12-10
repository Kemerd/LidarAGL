# Citations: every model, constant and algorithm in this repository, and where it comes from

This file is a gate, not a bibliography. The citation check (`nihil gate ci --only citations`; CI group `audit`, suite
`citations`) fails when code carries a `[REF-nnn]` tag that has no row here, or when a row that code uses is not
verified.

## Rules

1. **Cite where you implement.** The comment above an equation, a constant or an algorithm names its source as
   `[REF-nnn]` (and the section, equation or table: `[REF-008] eq. 5.6`). A datasheet value cites the datasheet row
   in `docs/datasheets/` or its BENCH id instead.
2. **Never cite from memory.** Before a row is used, an agent opens the DOI or URL, checks that title, authors, year
   and venue match, and writes `yes` plus the date and how it checked (`yes 2026-11-03 doi.org resolves, title
   matches`). A reference that cannot be found is not used; the model waits or gets another source. A source that
   could not be opened today says so with its date (`unverified 2026-11-03 publisher's page is down`): the gate lists
   that row as a warning on every run, and fails on it once the date is 90 days old.
3. **Read before you code.** The row says which section was implemented. If the paper's equation differs from what
   the code does (a simplification, another sign convention), the `Used for` column says so.
4. **Licences.** Papers are cited, not copied into the repository. Code taken from a paper's repository keeps its
   licence header and the licence is named in the row. PDFs go to the archive (`.archive/research/`), never into git.
5. **Datasheets count.** A part's datasheet is a reference like any other: id, revision, the table used.
6. Rows are never renumbered or deleted; a superseded row says `superseded by REF-nnn`.

## References

| Id | Reference | DOI / URL | Used for (file: what) | Verified |
|---|---|---|---|---|

## How to add a row (the agent's procedure)

1. Find the source (`nihil_guide` id `references/research-citations`: where to search, what to prefer).
2. Open it. Check title, authors, year, venue, and that the section you implement says what you think it says.
3. Add the row with the next free id, the exact section in `Used for`, and `yes <date> <how>` in `Verified`.
4. Tag the code. Run `nihil gate ci --only citations` (it lists tags without rows and used rows not verified).
