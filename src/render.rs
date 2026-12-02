use crate::ffi::{self, Finding, Match};
use plantbench::report::{Block, Cell, Report, Section, Severity, Table};
use std::path::{Path, PathBuf};

fn destination(input: &Path) -> Result<PathBuf, String> {
    let stem = input
        .file_stem()
        .ok_or("input has no file name")?
        .to_string_lossy();
    Ok(input.with_file_name(format!("{stem}.taggrammar.html")))
}

fn pattern(name: &str) -> String {
    let mut pieces = Vec::new();
    let mut chars = name.chars().peekable();
    while let Some(ch) = chars.next() {
        if ch.is_ascii_alphanumeric() {
            let digit = ch.is_ascii_digit();
            let mut count = 1;
            while chars
                .peek()
                .is_some_and(|c| c.is_ascii_alphanumeric() && c.is_ascii_digit() == digit)
            {
                count += 1;
                chars.next();
            }
            pieces.push(format!(
                "{count} {}",
                match (digit, count == 1) {
                    (true, true) => "digit",
                    (true, false) => "digits",
                    (false, true) => "letter",
                    (false, false) => "letters",
                }
            ));
        } else {
            pieces.push(format!("'{ch}'"));
        }
    }
    pieces.join(", then ")
}

fn base(input: &Path, rows: usize, verdict: &str, warning: bool) -> Result<Report, String> {
    let name = input
        .file_name()
        .ok_or("input has no file name")?
        .to_string_lossy();
    let hash =
        plantbench::launch::sha256_hex(input).map_err(|e| format!("cannot hash input: {e}"))?;
    Ok(Report::new("taggrammar", env!("CARGO_PKG_VERSION"))
        .title(&format!("Tag names in {name}"))
        .meta("Input", &name)
        .meta("Rows", &rows.to_string())
        .meta("SHA-256", &hash[..12])
        .verdict(
            if warning {
                Severity::Warning
            } else {
                Severity::Normal
            },
            verdict,
        ))
}

fn save(report: Report, input: &Path, out: Option<&Path>) -> Result<PathBuf, String> {
    let path = match out {
        Some(path) => path.to_path_buf(),
        None => destination(input)?,
    };
    let html = report.render().replace("</style>", "@media(max-width:600px){.table-wrap{overflow:visible}.table-wrap table,.table-wrap tbody,.table-wrap tr,.table-wrap td{display:block;width:100%;min-width:0;box-sizing:border-box}.table-wrap thead{display:none}.table-wrap tr{padding:10px 0;border-bottom:1px solid #cbd5dc}.table-wrap td{border:0;overflow-wrap:anywhere;padding:3px 0}.table-wrap td:before{display:block;font-weight:bold;font-size:12px}.table-wrap:has(th:nth-child(4)) td:nth-child(1):before{content:'Name'}.table-wrap:has(th:nth-child(4)) td:nth-child(2):before{content:'What is wrong'}.table-wrap:has(th:nth-child(4)) td:nth-child(3):before{content:'Suggested correction'}.table-wrap:not(:has(th:nth-child(4))) td:nth-child(1):before{content:'Pattern'}.table-wrap:not(:has(th:nth-child(4))) td:nth-child(2):before{content:'Example'}.table-wrap:not(:has(th:nth-child(4))) td:nth-child(3):before{content:'Names'}.table-wrap td:nth-child(4):before{content:'Pattern to follow'}.table-cue{display:none}}</style>");
    std::fs::write(&path, html).map_err(|e| format!("could not write {}: {e}", path.display()))?;
    Ok(path)
}

pub fn learned_patterns(
    names: &[String],
    valid: &[bool],
    findings: &[Finding],
) -> Result<(Vec<String>, Vec<ffi::Family>), String> {
    let clean: Vec<String> = names
        .iter()
        .zip(valid)
        .zip(findings)
        .filter(|((_, valid), finding)| **valid && finding.kind == 0)
        .map(|((name, _), _)| name.clone())
        .collect();
    let mut families = if clean.is_empty() {
        Vec::new()
    } else {
        ffi::families(&clean)?
    };
    families.retain(|f| f.count >= 5 && f.count >= names.len().div_ceil(100));
    families.sort_by_key(|f| std::cmp::Reverse(f.count));
    Ok((clean, families))
}

pub fn lint_verdict(
    names: &[String],
    valid: &[bool],
    findings: &[Finding],
    indices: &[usize],
    family_count: usize,
) -> String {
    let mut counts = [0usize; 8];
    for &i in indices {
        counts[if !valid[i] {
            7
        } else {
            (findings[i].kind as usize).min(6)
        }] += 1;
    }
    let labels = [
        "",
        "with a rare pattern or missing separator",
        "with an unusual word",
        "with look-alike characters",
        "that may be duplicates",
        "with a stray space or invisible character",
        "with an unusual name",
        "with invalid text",
    ];
    let details = (1..counts.len())
        .filter(|&i| counts[i] > 0)
        .map(|i| format!("{} {}", counts[i], labels[i]))
        .collect::<Vec<_>>()
        .join(", ");
    let suffix = if details.is_empty() {
        String::new()
    } else {
        format!(": {details}")
    };
    format!(
        "{} names read, {family_count} naming patterns learned, {} names to check{suffix}.",
        names.len(),
        indices.len()
    )
}

pub fn lint(
    paths: (&Path, Option<&Path>),
    names: &[String],
    valid: &[bool],
    findings: &[Finding],
    corrections: &[String],
    indices: &[usize],
    skipped: usize,
) -> Result<PathBuf, String> {
    let (input, out) = paths;
    let (clean, families) = learned_patterns(names, valid, findings)?;
    let verdict = lint_verdict(names, valid, findings, indices, families.len());
    let pattern_rows = families
        .iter()
        .map(|f| {
            vec![
                Cell::Text(pattern(&clean[f.example_index])),
                Cell::Text(clean[f.example_index].clone()),
                Cell::Text(format!(
                    "{} {}",
                    f.count,
                    if f.count == 1 { "name" } else { "names" }
                )),
            ]
        })
        .collect();
    let mut report = base(input, names.len(), &verdict, !indices.is_empty())?;
    let rows = indices
        .iter()
        .map(|&i| {
            let why = if !valid[i] {
                "Not valid text"
            } else {
                match findings[i].kind {
                    1 => "Rare pattern",
                    2 => "Unusual word",
                    3 => "Similar characters",
                    4 => "Possible duplicate",
                    5 => "Space or invisible character",
                    _ => "Unusual name",
                }
            };
            vec![
                Cell::Text(names[i].clone()),
                Cell::Text(why.into()),
                Cell::Text(if corrections[i].is_empty() {
                    "Check by hand".into()
                } else {
                    corrections[i].clone()
                }),
                Cell::Text({
                    let proposed = if !corrections[i].is_empty() && valid[i] {
                        Some(pattern(&corrections[i]))
                    } else {
                        names
                            .get(findings[i].family_example_index)
                            .filter(|_| valid[i] && findings[i].kind == 1)
                            .map(|name| pattern(name))
                    };
                    proposed
                        .filter(|p| {
                            families
                                .iter()
                                .any(|f| pattern(&clean[f.example_index]) == *p)
                        })
                        .unwrap_or_else(|| "Check by hand".into())
                }),
            ]
        })
        .collect();
    report = report.section(Section { title: "Names to check".into(), blocks: vec![Block::Meaning("A suggestion is a starting point. Check the intended signal before changing a name.".into()), Block::Table(Table { headers: vec!["Name".into(), "What is wrong".into(), "Suggested correction".into(), "Pattern to follow".into()], rows })] });
    report = report.section(Section {
        title: "Naming patterns".into(),
        blocks: vec![Block::Table(Table {
            headers: vec!["Pattern".into(), "Example".into(), "Names".into()],
            rows: pattern_rows,
        })],
    });
    report = report.section(Section { title: "How this was worked out".into(), blocks: vec![Block::Text("The tool compares patterns, words and character sequences across the list. Rare or unusual names are candidates for review.".into()), Block::Text(format!("Skipped {skipped} empty tag cells."))] });
    save(
        report.glossary(
            "Confidence",
            "A ranking score, not a guarantee that a suggestion is correct.",
        ),
        input,
        out,
    )
}

pub fn matching_verdict(matches: &[Match], old_valid: &[bool], new_valid: &[bool]) -> String {
    let paired = matches.iter().filter(|r| r.partner >= 0).count();
    let check = matches
        .iter()
        .filter(|r| r.partner >= 0 && r.needs_human != 0)
        .count();
    format!("Matching: {paired} pairs proposed, {check} to check by hand, {} old and {} new without a partner.", old_valid.len() - paired, new_valid.len() - paired)
}

pub fn matching(
    paths: (&Path, &Path, Option<&Path>),
    old: &[String],
    new: &[String],
    matches: &[Match],
    old_input: (&[String], &[bool]),
    new_input: (&[String], &[bool]),
    _skipped: usize,
) -> Result<PathBuf, String> {
    let (input, new_path, out) = paths;
    let (original_old, old_valid) = old_input;
    let (original_new, new_valid) = new_input;
    let paired = matches.iter().filter(|r| r.partner >= 0).count();
    let check = matches
        .iter()
        .filter(|r| r.partner >= 0 && r.needs_human != 0)
        .count();
    let old_missing = original_old.len() - paired;
    let new_missing = original_new.len() - paired;
    let checking = if check == 0 {
        "no pair needs a check by hand".to_string()
    } else {
        format!("{check} pairs need a check by hand")
    };
    let verdict = format!("{paired} of {} old names have a partner in the new list. {old_missing} old names and {new_missing} new names have none; {checking}.", original_old.len());
    let old_name = input
        .file_name()
        .ok_or("input has no file name")?
        .to_string_lossy();
    let new_name = new_path
        .file_name()
        .ok_or("input has no file name")?
        .to_string_lossy();
    let old_hash =
        plantbench::launch::sha256_hex(input).map_err(|e| format!("cannot hash input: {e}"))?;
    let new_hash =
        plantbench::launch::sha256_hex(new_path).map_err(|e| format!("cannot hash input: {e}"))?;
    let mut report = Report::new("taggrammar", env!("CARGO_PKG_VERSION"))
        .title("Old names matched to new names")
        .meta("Old list", &old_name)
        .meta("New list", &new_name)
        .meta("Old names", &original_old.len().to_string())
        .meta("New names", &original_new.len().to_string())
        .meta("SHA-256", &format!("{old_hash} / {new_hash}"))
        .verdict(
            if check + old_missing + new_missing == 0 {
                Severity::Normal
            } else {
                Severity::Warning
            },
            &verdict,
        );
    let review: Vec<Vec<Cell>> = old
        .iter()
        .zip(matches)
        .filter(|(_, r)| r.partner >= 0 && r.needs_human != 0)
        .map(|(name, r)| {
            vec![
                Cell::Text(name.clone()),
                Cell::Text(new[r.partner as usize].clone()),
                Cell::Num(r.confidence, 2),
            ]
        })
        .collect();
    if !review.is_empty() {
        report = report.section(Section { title: "Pairs to check by hand".into(), blocks: vec![Block::Text("These pairs differ in more than the usual rewrite. Compare each with the plant records before using it.".into()), Block::Table(Table { headers: vec!["Old name".into(), "New name".into(), "Similarity".into()], rows: review })] });
    }
    let mut old_rows: Vec<Vec<Cell>> = old
        .iter()
        .zip(matches)
        .filter(|(_, r)| r.partner < 0)
        .map(|(name, _)| vec![Cell::Text(name.clone())])
        .collect();
    old_rows.extend(
        original_old
            .iter()
            .zip(old_valid)
            .filter(|(_, v)| !**v)
            .map(|(name, _)| {
                vec![Cell::Text(format!(
                    "{name} (not valid text, check by hand)"
                ))]
            }),
    );
    if !old_rows.is_empty() {
        report = report.section(Section { title: "Old names without a partner".into(), blocks: vec![Block::Text("No name in the new list is close enough: none carries the same numbers in a similar spelling. These signals may have been removed, renumbered or forgotten in the migration.".into()),Block::Table(Table { headers: vec!["Old name".into()], rows: old_rows })] });
    }
    let mut used = vec![false; new.len()];
    for r in matches {
        if r.partner >= 0 {
            used[r.partner as usize] = true;
        }
    }
    let mut new_rows: Vec<Vec<Cell>> = new
        .iter()
        .zip(&used)
        .filter(|(_, u)| !**u)
        .map(|(name, _)| vec![Cell::Text(name.clone())])
        .collect();
    new_rows.extend(
        original_new
            .iter()
            .zip(new_valid)
            .filter(|(_, v)| !**v)
            .map(|(name, _)| {
                vec![Cell::Text(format!(
                    "{name} (not valid text, check by hand)"
                ))]
            }),
    );
    if !new_rows.is_empty() {
        report = report.section(Section { title: "New names without a partner".into(), blocks: vec![Block::Text("No old name leads to these. They may be new signals, or old ones that were renumbered.".into()),Block::Table(Table { headers: vec!["New name".into()], rows: new_rows })] });
    }
    let exact = paired - check;
    let exact_rows: Vec<Vec<Cell>> = old
        .iter()
        .zip(matches)
        .filter(|(_, r)| r.partner >= 0 && r.needs_human == 0)
        .take(10)
        .map(|(name, r)| {
            vec![
                Cell::Text(name.clone()),
                Cell::Text(new[r.partner as usize].clone()),
            ]
        })
        .collect();
    if !exact_rows.is_empty() {
        report = report.section(Section { title: "Proposed pairs".into(), blocks: vec![Block::Text(format!("{exact} pairs match exactly after the learned rewrite. The first 10 are shown; --export map.csv writes all of them.")), Block::Table(Table { headers: vec!["Old name".into(), "New name".into()], rows: exact_rows })] });
    }
    let path = match out {
        Some(path) => path.to_path_buf(),
        None => destination(input)?,
    };
    let html = report.render().replace("</style>", ".table-wrap table{table-layout:fixed;min-width:0}.table-wrap td,.table-wrap th{overflow-wrap:anywhere}.table-cue{display:none}@media(max-width:600px){.table-wrap{overflow:visible}.table-wrap table,.table-wrap tbody,.table-wrap tr,.table-wrap td{display:block;width:100%;min-width:0;box-sizing:border-box}.table-wrap thead{display:none}.table-wrap tr{padding:10px 0;border-bottom:1px solid #cbd5dc}.table-wrap td{border:0;padding:3px 0;overflow-wrap:anywhere;text-align:left}.table-wrap:has(th:nth-child(2)) td:before{display:block;font-weight:bold;font-size:12px}.table-wrap:has(th:nth-child(2)) td:nth-child(1):before{content:'Old name'}.table-wrap:has(th:nth-child(2)) td:nth-child(2):before{content:'New name'}.table-wrap:has(th:nth-child(3)) td:nth-child(3):before{content:'Similarity'}}</style>");
    std::fs::write(&path, html).map_err(|e| format!("could not write {}: {e}", path.display()))?;
    Ok(path)
}
