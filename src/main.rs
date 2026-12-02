mod demo;
mod ffi;
mod names;
mod render;
use std::path::Path;

fn read_names(path: &str, column: Option<&str>) -> Result<(Vec<String>, Vec<bool>, usize), String> {
    let rows = names::read(Path::new(path), column)?;
    let mut names = Vec::with_capacity(rows.len());
    let mut valid = Vec::with_capacity(rows.len());
    let mut skipped = 0;
    for row in rows {
        if row.text.is_empty() && row.valid_text {
            skipped += 1;
            continue;
        }
        valid.push(row.valid_text);
        names.push(row.text);
    }
    Ok((names, valid, skipped))
}
fn json_string(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '\"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if c < ' ' => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('\"');
    out
}
fn run() -> Result<i32, String> {
    let mut args: Vec<String> = std::env::args_os()
        .skip(1)
        .map(|a| a.to_string_lossy().into_owned())
        .collect();
    if args.is_empty() {
        use std::io::Write;
        print!("File: ");
        std::io::stdout().flush().map_err(|e| e.to_string())?;
        let mut path = String::new();
        std::io::stdin()
            .read_line(&mut path)
            .map_err(|e| e.to_string())?;
        args.push(path.trim().to_string());
    }
    if args.iter().any(|s| s == "--help") {
        println!("taggrammar learns how the signal names in a list are built and finds the names that break the pattern. It can also match an old name list to a new one.\n\nUsage:\n  taggrammar <list.csv>                    check one list of names\n  taggrammar match <old.csv> <new.csv>     match old names to new names\n  taggrammar demo                          write sample lists and analyse them\n  taggrammar                               ask for the file step by step\n\nOptions:\n  --column NAME    the column that holds the names (default: the first column)\n  --export FILE    match only: write the old-to-new table as CSV\n  --out FILE       where to write the HTML report (default: next to the input)\n  --json           print the results as JSON and nothing else\n  --no-open        do not open the report in the browser\n  --help           this text\n  --version        version and authors\n\nExit codes: 0 nothing to check, 1 names to check, 2 the input could not be read.");
        return Ok(0);
    }
    if args.iter().any(|s| s == "--version") {
        println!(
            "taggrammar {} — Yunus Emre Vurgun & Fable 5.2",
            env!("CARGO_PKG_VERSION")
        );
        return Ok(0);
    }
    if args.is_empty() {
        return Err("expected a file or match command; use --help".into());
    }
    let mut positionals = Vec::new();
    let mut col = None;
    let mut export = None;
    let mut out = None;
    let mut json = false;
    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--column" | "--export" | "--out" => {
                let value = args
                    .get(i + 1)
                    .filter(|s| !s.starts_with("--"))
                    .ok_or_else(|| format!("expected a value after {}", args[i]))?;
                let slot = if args[i] == "--column" {
                    &mut col
                } else if args[i] == "--export" {
                    &mut export
                } else {
                    &mut out
                };
                if slot.replace(value.as_str()).is_some() {
                    return Err(format!("{} was specified more than once", args[i]));
                }
                i += 1;
            }
            "--json" => {
                if json {
                    return Err("--json was specified more than once".into());
                }
                json = true;
            }
            "--no-open" => {}
            option if option.starts_with('-') => return Err(format!("unknown option {option}")),
            _ => positionals.push(args[i].as_str()),
        }
        i += 1;
    }
    if positionals.is_empty() {
        return Err("expected a file or match command; use --help".into());
    }
    let expected = match positionals[0] {
        "match" => 3,
        "lint" => 2,
        _ => 1,
    };
    if positionals.len() != expected {
        return Err("unexpected or missing file argument; use --help".into());
    }
    if let Some(path) = out {
        let output = Path::new(path);
        for input in positionals
            .iter()
            .skip(usize::from(positionals[0] == "match"))
            .take(if positionals[0] == "match" { 2 } else { 1 })
        {
            if output == Path::new(input)
                || (output.exists()
                    && std::fs::canonicalize(output).ok() == std::fs::canonicalize(input).ok())
            {
                return Err("report output must not overwrite an input".into());
            }
        }
    }
    if export.is_some() && positionals[0] != "match" {
        return Err("--export is only available for match".into());
    }
    if positionals[0] == "match" {
        let (old, old_valid, old_skipped) = read_names(positionals[1], col)?;
        let (new, new_valid, new_skipped) = read_names(positionals[2], col)?;
        if old_skipped + new_skipped > 0 {
            eprintln!("Skipped empty tag cells: {old_skipped} old, {new_skipped} new.");
        }
        let old_indices: Vec<usize> = (0..old.len())
            .filter(|&i| old_valid[i] && !old[i].is_empty())
            .collect();
        let new_indices: Vec<usize> = (0..new.len())
            .filter(|&i| new_valid[i] && !new[i].is_empty())
            .collect();
        let old_clean: Vec<String> = old_indices.iter().map(|&i| old[i].clone()).collect();
        let new_clean: Vec<String> = new_indices.iter().map(|&i| new[i].clone()).collect();
        let result = if new_clean.is_empty() {
            vec![
                ffi::Match {
                    partner: -1,
                    confidence: 0.0,
                    needs_human: 1
                };
                old_clean.len()
            ]
        } else if old_clean.is_empty() {
            Vec::new()
        } else {
            ffi::matching(&old_clean, &new_clean)?
        };
        let mut used = vec![false; new_clean.len()];
        for r in &result {
            if r.partner >= 0 {
                used[r.partner as usize] = true;
            }
        }
        let mut csv = String::from("old,new,confidence,check by hand\n");
        for (name, r) in old_clean.iter().zip(&result) {
            let partner = if r.partner < 0 {
                ""
            } else {
                &new_clean[r.partner as usize]
            };
            if r.partner < 0 {
                csv.push_str(&format!(
                    "\"{}\",,,no partner\n",
                    name.replace('\"', "\"\"")
                ));
            } else {
                csv.push_str(&format!(
                    "\"{}\",\"{}\",{:.6},{}\n",
                    name.replace('\"', "\"\""),
                    partner.replace('\"', "\"\""),
                    r.confidence,
                    r.needs_human != 0
                ));
            }
        }
        for (name, valid) in old.iter().zip(&old_valid) {
            if !valid {
                csv.push_str(&format!(
                    "\"{}\",,,no partner\n",
                    name.replace('\"', "\"\"")
                ));
            }
        }
        for (name, valid) in new.iter().zip(&new_valid) {
            if !valid {
                csv.push_str(&format!(
                    ",\"{}\",,no partner\n",
                    name.replace('\"', "\"\"")
                ));
            }
        }
        for (name, is_used) in new_clean.iter().zip(&used) {
            if !is_used {
                csv.push_str(&format!(",\"{}\",,no partner\n", name.replace('"', "\"\"")));
            }
        }
        if let Some(path) = export {
            let mut file = std::fs::OpenOptions::new()
                .write(true)
                .create_new(true)
                .open(path)
                .map_err(|e| format!("could not create {path} without overwriting: {e}"))?;
            std::io::Write::write_all(&mut file, csv.as_bytes())
                .map_err(|e| format!("could not write {path}: {e}"))?;
        }
        if json {
            let pairs = old_clean
                .iter()
                .zip(&result)
                .filter(|(_, r)| r.partner >= 0)
                .map(|(name, r)| {
                    format!(
                        "{{\"old\":{},\"new\":{},\"confidence\":{},\"check_by_hand\":{}}}",
                        json_string(name),
                        json_string(&new_clean[r.partner as usize]),
                        r.confidence,
                        r.needs_human != 0
                    )
                })
                .collect::<Vec<_>>()
                .join(",");
            let old_missing = old_clean
                .iter()
                .zip(&result)
                .filter(|(_, r)| r.partner < 0)
                .map(|(n, _)| json_string(n))
                .chain(
                    old.iter()
                        .zip(&old_valid)
                        .filter(|(_, v)| !**v)
                        .map(|(n, _)| json_string(n)),
                )
                .collect::<Vec<_>>()
                .join(",");
            let new_missing = new_clean
                .iter()
                .zip(&used)
                .filter(|(_, used)| !**used)
                .map(|(n, _)| json_string(n))
                .chain(
                    new.iter()
                        .zip(&new_valid)
                        .filter(|(_, v)| !**v)
                        .map(|(n, _)| json_string(n)),
                )
                .collect::<Vec<_>>()
                .join(",");
            println!("{{\"pairs\":[{pairs}],\"old_without_partner\":[{old_missing}],\"new_without_partner\":[{new_missing}]}}");
        }
        let report = render::matching(
            (
                Path::new(positionals[1]),
                Path::new(positionals[2]),
                out.map(Path::new),
            ),
            &old_clean,
            &new_clean,
            &result,
            (&old, &old_valid),
            (&new, &new_valid),
            old_skipped + new_skipped,
        )?;
        if !json {
            println!(
                "{}",
                render::matching_verdict(&result, &old_valid, &new_valid)
            );
            println!("Report: {}", report.display());
        }
        return Ok(i32::from(
            result.iter().any(|r| r.partner < 0 || r.needs_human != 0)
                || used.iter().any(|used| !used)
                || old_valid.iter().chain(&new_valid).any(|valid| !valid),
        ));
    }
    let demo_path = if positionals[0] == "demo" {
        Some(demo::write_demo()?)
    } else {
        None
    };
    let path = if let Some(path) = demo_path.as_ref() {
        path
    } else if positionals[0] == "lint" {
        positionals[1]
    } else {
        positionals[0]
    };
    if !Path::new(path).exists() {
        return Err(format!("expected a readable file, found {path}"));
    }
    let (names, valid, skipped) = read_names(path, col)?;
    if skipped > 0 {
        eprintln!("Skipped {skipped} empty tag cells.");
    }
    let (results, mut corrections) = ffi::learn(&names)?;
    for (i, is_valid) in valid.iter().enumerate() {
        if !is_valid {
            corrections[i] = "not valid text".into();
        }
    }
    let mut indices: Vec<usize> = (0..names.len())
        .filter(|&i| results[i].kind != 0 || !valid[i])
        .collect();
    indices.sort_by(|&a, &b| {
        results[b]
            .confidence
            .total_cmp(&results[a].confidence)
            .then(a.cmp(&b))
    });
    let report = render::lint(
        (Path::new(path), out.map(Path::new)),
        &names,
        &valid,
        &results,
        &corrections,
        &indices,
        skipped,
    )?;
    if !json {
        println!("Report: {}", report.display());
    }
    if json {
        print!("{{\"findings\":[");
        for (n, &i) in indices.iter().enumerate() {
            if n > 0 {
                print!(",");
            }
            print!(
                "{{\"name\":{},\"correction\":{},\"confidence\":{}}}",
                json_string(&names[i]),
                json_string(&corrections[i]),
                results[i].confidence
            );
        }
        println!("]}}");
    } else {
        let families = render::learned_patterns(&names, &valid, &results)?.1.len();
        println!(
            "{}",
            render::lint_verdict(&names, &valid, &results, &indices, families)
        );
        println!(
            "{:<24}  {:<28}  Suggested correction",
            "Name", "What is wrong"
        );
        for &i in indices.iter().take(30) {
            let why = if !valid[i] {
                "Not valid text"
            } else {
                match results[i].kind {
                    1 => "Rare pattern",
                    2 => "Unusual word",
                    3 => "Similar characters",
                    4 => "Possible duplicate",
                    5 => "Space or invisible character",
                    _ => "Unusual name",
                }
            };
            let correction = if corrections[i].is_empty() {
                "check by hand"
            } else {
                &corrections[i]
            };
            println!("{:<24}  {:<28}  {}", names[i], why, correction);
        }
        if indices.len() > 30 {
            println!("and {} more in the report", indices.len() - 30);
        }
        if positionals[0] == "demo" {
            let (old, _, _) = read_names("taggrammar-demo-old.csv", None)?;
            let (new, _, _) = read_names("taggrammar-demo-new.csv", None)?;
            let matches = ffi::matching(&old, &new)?;
            let paired = matches.iter().filter(|r| r.partner >= 0).count();
            let check = matches
                .iter()
                .filter(|r| r.partner >= 0 && r.needs_human != 0)
                .count();
            println!("Matching: {paired} pairs proposed, {check} to check by hand, {} old and {} new without a partner.", old.len() - paired, new.len() - paired);
        }
    }
    Ok(i32::from(!indices.is_empty()))
}
fn main() {
    let code = match run() {
        Ok(code) => code,
        Err(e) => {
            eprintln!("taggrammar: {e}");
            2
        }
    };
    std::process::exit(code);
}
