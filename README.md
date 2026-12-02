# taggrammar

taggrammar reads a list of signal names, learns the rules the names follow, and points at the names that break them.

In technical terms: a naming convention check for SCADA, PLC and historian tag lists. It finds typos and near-duplicate tags and maps old tag names to new ones for a migration.

## The problem, explained simply

Every measurement in a plant has a name, called a tag, such as FIC-101.PV. A plant has thousands of them, and they follow house rules that were never written down, a bit like street addresses in a town. The lists are typed by many people over many years, so they collect slips: a letter O where a zero belongs, a missing dash, the same instrument entered twice in two spellings. A wrong name means a screen that shows nothing, or shows the wrong instrument. The work is at its worst when a control system is replaced, because someone must then match every old name to its new name by hand, line by line, in a spreadsheet. taggrammar learns the pattern from the list itself, shows the names that do not fit and the likely correction, and proposes the old-to-new matching with a note on how sure it is about each pair.

## What you get

![A report on the synthetic demo names](docs/report.png)

The verdict gives the number of names that need a check. Naming patterns show the learned families and examples. The findings list explains what looks unusual and suggests a correction where possible.

## Try it in one minute

Install on Windows or macOS/Linux.

Windows PowerShell:

```powershell
irm https://raw.githubusercontent.com/yunusemrejr/taggrammar/main/install.ps1 | iex
```

macOS/Linux:

```sh
curl -fsSL https://raw.githubusercontent.com/yunusemrejr/taggrammar/main/install.sh | sh
```

Release files are not code-signed; Windows SmartScreen may require “More info > Run anyway”. On macOS a browser download may need `xattr -d com.apple.quarantine <file>`. On Windows, a downloaded executable can be opened by double-clicking it.

Run `taggrammar demo` in an empty working folder. It writes synthetic lists without overwriting existing files. The name list has 1,200 rows and 25 planted slips; the matching lists contain 380 intended pairs, 20 old-only and 15 new-only names. The terminal prints the following; the 25-row findings table is shortened here to its first three and last three rows:

```
Report: taggrammar-demo.taggrammar.html
1200 names read, 5 naming patterns learned, 25 names to check: 5 with a rare pattern or missing separator, 15 with look-alike characters, 5 with a stray space or invisible character.
Name                      What is wrong                 Suggested correction
1O-P-101.RUN              Similar characters            10-P-101.RUN
3O-P-103.RUN              Similar characters            30-P-103.RUN
1O-FIC-101.PV             Similar characters            10-FIC-101.PV
...
10PIC-104.OUT             Rare pattern                  check by hand
10P-104.STATUS            Rare pattern                  check by hand
10PIC-104.MODE            Rare pattern                  check by hand
Matching: 380 pairs proposed, 0 to check by hand, 20 old and 15 new without a partner.
```

The run flags 25 names, the number of planted slips: 15 with similar characters (letter O for zero), 5 with a stray space or invisible character, and 5 with a missing dash. In matching, it proposes 380 pairs and leaves 20 old and 15 new names without a partner.

## Use it on your own data

Export a tag list from the source system as UTF-8 CSV or TSV with a header. Put one name per row; a description column can help a person review the results. For example:

```csv
tag,description
FIC-101.PV,Flow reading
FIC-102.PV,Flow reading
```

Run `taggrammar tags.csv`. The report is written beside the input as `tags.taggrammar.html`. Names are not changed in the source file. To compare lists from before and after a migration, run `taggrammar match old.csv new.csv --export map.csv`. Review the proposed pairs before using the exported mapping.

| Option | Purpose |
| --- | --- |
| `--column NAME` | Select the tag column by header. |
| `--json` | Print machine-readable results. |
| `--export map.csv` | In match mode, write the proposed mapping as CSV. |
| `--out report.html` | Choose the report file. |
| `--no-open` | Do not open a browser. |
| `--help` | Show the command options. |
| `--version` | Show the version. |

The reader preserves spaces, including stray spaces in a name. It selects the first header containing tag, name or point, otherwise the first column. Empty selected cells are skipped and counted. Invalid text is kept for review. Exit code 0 means nothing to check, 1 means names need checking, and 2 means the input could not be read or another error stopped the run.

## How to read the result

- **Verdict:** Start with the number of names to check; a finding is a question for a person, not a change to the source.
- **Naming patterns:** Compare the recurring forms, counts and examples with the convention used at your site. A missing number in a sequence is a clue, not proof that a tag is missing.
- **Findings:** Each item gives a name, a reason, a confidence and, where possible, a suggested correction. A rare pattern may instead say `check by hand`.
- **Matching:** Each proposed pair joins one old name to one new name. A unique exact match after the learned rewrite has confidence 1.0; a similar non-exact pair is marked `check by hand`. Names without a partner are listed separately.
- **Parameters:** Check the selected column and input files so you know which data was examined.

Review suggestions and all proposed pairs against drawings, control-system records and the people who know the plant before changing names or applying a mapping. The match export includes confidence and a check-by-hand column.

## How it works

The tool separates each name into runs of letters, numbers and separators. It counts recurring arrangements and words, then compares unusual names with the rest of the list. It also looks for confusable characters, duplicates and stray spaces. A character model gives an additional measure of unusualness. For matching, repeated changes between old and new names are used to propose one-to-one pairs. An exact match after rewriting is scored confidently when unique; other proposed pairs are flagged for review. See [how it works](docs/how-it-works.md) for the rules and constants.

## What it cannot do

- If a site has no consistent naming convention, the patterns learned from its list may not describe what the names ought to be.
- A small list gives weak evidence: a rare form may be ordinary at that site.
- A legitimate one-off name can be flagged simply because it is rare.
- A typo that happens to make another valid name can pass the checks.
- A renumbered instrument in a migration is not paired with its old number, even when it is the same instrument. Check renumbering against the engineering records.
- Similar names can refer to different signals. Even a confident pair needs a check before it is used.
- Invalid text cannot be matched and is retained for manual review. Large matching jobs can need quadratic time and memory.

## Can I trust it?

- The program runs locally, sends no data to a server and does not write to plant equipment. It does not change the source list.
- The same input gives the same findings. The Rust application and C and C++ kernels are in `src/`, `core/` and `ml/` for inspection.
- Release files carry SHA-256 checksums and build provenance. The binaries are not code-signed.
- Tests use a synthetic list with planted slips and matching examples; sanitizer checks exercise the C and C++ kernels.
- The method has not yet been tried on real plant data. A synthetic list cannot cover every site's convention. Please report wrong or missed results as issues, with a shareable example if possible.

## Other tools that are close

A spreadsheet can filter and compare columns, but the user must devise the naming rules and review pairs. General-purpose fuzzy matching libraries provide similarity scores; taggrammar adds tag-shaped patterns and a report for plant lists.

## Build from source

You need Rust 1.82 or newer and a C and a C++ compiler.

```sh
git clone https://github.com/yunusemrejr/taggrammar
cd taggrammar
cargo build --release
```

## The family

- [tripsleuth](https://github.com/yunusemrejr/tripsleuth): after a shutdown, shows which measurements went wrong first.
- [stepdrift](https://github.com/yunusemrejr/stepdrift): finds the step of a machine cycle that is getting slower.
- [swingtune](https://github.com/yunusemrejr/swingtune): recommends how much detail a data archive can leave out for each signal.
- [fit2st](https://github.com/yunusemrejr/fit2st): learns a formula from past data and writes it as controller code.
- [cyclejitter](https://github.com/yunusemrejr/cyclejitter): checks from a network recording whether devices talk on time.
- [stopsift](https://github.com/yunusemrejr/stopsift): counts running time, cycles and short stops from one signal.
- [trialscout](https://github.com/yunusemrejr/trialscout): suggests the next machine settings to try.
- [tagtwins](https://github.com/yunusemrejr/tagtwins): finds differently named signals that show the same sensor.
- [clockmend](https://github.com/yunusemrejr/clockmend): puts two recordings with disagreeing clocks on one clock.

All ten share one small library, [plantbench](https://github.com/yunusemrejr/plantbench): the file reader, the numerics and the report pages.

## Licence and credits

MIT licence. Made by Yunus Emre Vurgun & Fable 5.2.
