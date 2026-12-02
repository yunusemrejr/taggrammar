# How taggrammar works

Credit: Yunus Emre Vurgun & Fable 5.2. Licence: MIT.

Part 1 explains the idea in plain words. Part 2 describes the rules used by the program. Part 3 covers limits.

## Part 1. The idea in plain words

A tag is the name of a measurement or control point. In a list containing many names like `10-FIC-101.PV`, the letters, numbers and punctuation often follow a local convention. A name with an unexpected shape or an unusual character may deserve a closer look.

taggrammar counts the patterns it finds in the list itself. It looks for possible typing slips, repeated names and hidden characters, and suggests a correction when the evidence supports one. A finding is a question for a person, not a change to the source.

When a control system is replaced, `match` compares an old list with a new one. It learns repeated changes in spelling, proposes pairs and flags inexact pairs for review. A name alone cannot prove that two entries represent the same instrument.

## Part 2. The rules

### 1. Read and split the names

A name is broken where letters meet numbers or punctuation. For example, `10-FIC-101.PV` has number, dash, letter, dash, number, dot and letter pieces. The corresponding shape records the length of each run and the separators: `D2-L3-D3.L2`.

The reader accepts delimited text with a header. It preserves spaces in the selected field, since they may themselves be a finding. It picks the first header containing `tag`, `name` or `point`, or the first column if none matches; `--column` chooses a header explicitly. Empty selected cells are skipped and counted. Invalid UTF-8 is shown for review and excluded from matching.

The kernel validates UTF-8. ASCII digits make digit runs; ASCII letters and non-ASCII scalar values make letter runs. Punctuation and whitespace are separators. Token offsets are byte offsets; run lengths in shapes count Unicode scalar values. ASCII case folding is used where stated below, without altering non-ASCII characters.

### 2. Count patterns and words

A repeated form such as `D2-L3-D3.L2` provides evidence of a local naming family. The program also counts the letter pieces at each position within each family, so that a familiar `FIC` can be compared with a one-off spelling.

A shape is rare when its count is less than three **and** less than 0.5% of the list. A candidate common shape must occur at least three times. A rare shape is reported when its displayed shape is one edit from a common shape; the most frequent qualifying family supplies an example. This does not by itself supply a corrected name.

For a letter piece within the same shape and position, a spelling seen once is compared with pieces occurring at least three times. One edit from a frequent piece can produce a correction; a one-off capitalization of an otherwise frequent piece can also be corrected to a frequent exact spelling. Distance is optimal-string-alignment distance: insertion, deletion, substitution or adjacent transposition costs one, with no repeated editing of the same substring.

The family summary counts each shape and shows an example. For numeric gaps it groups names whose text before and after one number is identical, sorts the numbers and reports gaps between successive values. A gap is informational; it does not establish that an instrument exists.

### 3. Learn character sequences

A common sequence such as the characters in `FIC` is less surprising than a sequence seen only once. The character model is an additional way to order names for inspection; it does not know what an instrument measures.

The model counts byte trigrams in all names, with two `^` bytes at the start of each name. For each byte it estimates the probability of that byte after the preceding two as `(trigram count + 0.1) / (context count + 25.6)`. The denominator uses 0.1 for each of 256 possible bytes. Surprise is the average negative base-two logarithm of these probabilities per byte. The training list includes the name being scored.

Names not otherwise classified are ordered by surprise. An unusual-only finding additionally requires a shape occurring fewer than three times and a normalized character trigram appearing in only one input name. For that uniqueness check, trigrams are Unicode scalar sequences after skeleton normalization; the probability model itself uses bytes.

### 4. Check characters, spaces and duplicates

A name such as `1O-FIC-101.PV` may contain a letter O where the other names use zero. A stray trailing space or an invisible character can make two names look identical on screen while remaining different strings.

The checks run in order. First, leading and trailing ASCII spaces, tabs, carriage returns and line feeds are trimmed and specified Unicode control, format and space characters are removed; a changed name is flagged with the cleaned spelling. Next, names equal after removing separators and folding ASCII letter case form a duplicate group. The representative comes from the most frequent shape, with input order breaking ties; other members point to it.

For a shape appearing in less than half the list, the program tries one character substitution from O/0, I/i/l/1, S/5, B/8 or Z/2. The candidate must have a shape seen at least three times and more than twice as often as the original shape. The first qualifying substitution is suggested. A duplicate is based on spelling, not on whether the entries actually refer to one sensor.

### 5. Suggest a correction and rank the findings

A replacement is offered for a detected spelling, space, duplicate or look-alike case. A rare form may have only a family example, so the reader must decide the correction by hand. Nothing is renamed automatically.

For each classified finding, let `n` be the support count for the corrected shape when a correction has a known shape, otherwise the original shape. Let `d` be the distance to the nearest other name in the selected example family, and `s` the surprise. Confidence is the mean of `n/(n+3)`, `1/(1+d)` and `s/(1+s)`. If there is no other family member, the distance is treated as extremely large. Unusual-only findings use their own shape's support and nearest other member. Confidence ranks leads; it is a heuristic, not a measured probability that the proposed spelling is right.

### 6. Learn a migration rewrite

When names change from `FIC-101.PV` to `FIC_101_PV`, the program looks for changes repeated across the two lists. It applies the learned replacements to old names before proposing partners.

For the voting key, digit runs lose leading zeros, and letter runs are ASCII case-folded except that the first letter run is omitted; separators are omitted. Old and new names with the same key, the same number and kinds of pieces, and edit distance no greater than half the longer name's scalar length vote for a replacement at each position. A digit piece votes for a new width rather than a new numeric value. For each position and source piece or width, the most frequent target wins. The resulting rules are applied to each old name; digits are padded with leading zeros to the selected width when necessary.

### 7. Propose one-to-one matches

A loop number identifies an instrument, so `FIC-400` must not be paired with `FIC_0500`. Leading zeros alone do not change the number. Similarity in spelling is useful for review but does not establish that the underlying signal is the same.

After rewriting, a candidate must have the same sequence of digit runs as the new name, ignoring leading zeros. Similarity is `1 − distance / longer length`, where length counts Unicode scalar values and distance is optimal-string-alignment distance. Candidates need similarity at least 0.6. They are sorted by decreasing similarity, then old and new input order, and assigned greedily while neither name has already been assigned.

A character-for-character exact rewritten match that is unique on both sides has confidence 1.0 and is not marked for checking. Other assigned pairs carry their similarity as confidence and are marked `check by hand`; unassigned names are without a partner. This is a greedy assignment, not a guarantee of the best overall mapping.

## Part 3. Limits

- A small, mixed or inconsistent list can teach the wrong convention. A legitimate unique name may look rare, while a typo forming another valid name may pass.
- Look-alike suggestions can replace a meaningful letter or number. Check the original instrument records.
- Two names with the same number may refer to different signals; similarity and confidence do not prove identity.
- A renumbered instrument is not paired to its former number. Check migration records for deliberate renumbering.
- The first letter run is omitted from the rewrite voting key, so unrelated lists can produce misleading replacement rules.
- Invalid UTF-8 is excluded from matching. Matching can take quadratic time and memory for large lists.
- Synthetic tests cannot cover all site conventions. Review findings and mappings before changing a live system.
