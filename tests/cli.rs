use std::path::PathBuf;
use std::process::{Command, Output};
use std::sync::atomic::{AtomicUsize, Ordering};

static NEXT: AtomicUsize = AtomicUsize::new(0);

fn scratch() -> PathBuf {
    let path = std::env::temp_dir().join(format!(
        "taggrammar-test-{}-{}",
        std::process::id(),
        NEXT.fetch_add(1, Ordering::Relaxed)
    ));
    std::fs::create_dir(&path).unwrap();
    path
}

fn run(dir: &std::path::Path, args: &[&str]) -> Output {
    Command::new(env!("CARGO_BIN_EXE_taggrammar"))
        .current_dir(dir)
        .args(args)
        .output()
        .unwrap()
}

#[test]
fn demo_finds_all_planted_slips_and_json_is_stable() {
    let dir = scratch();
    let demo = run(&dir, &["demo"]);
    assert_eq!(
        demo.status.code(),
        Some(1),
        "{}",
        String::from_utf8_lossy(&demo.stderr)
    );
    assert!(String::from_utf8_lossy(&demo.stdout).contains(
        "Matching: 380 pairs proposed, 0 to check by hand, 20 old and 15 new without a partner."
    ));
    let a = run(&dir, &["taggrammar-demo.csv", "--json"]);
    let b = run(&dir, &["taggrammar-demo.csv", "--json"]);
    assert_eq!(a.status.code(), Some(1));
    assert_eq!(a.stdout, b.stdout);
    let json = String::from_utf8(a.stdout).unwrap();
    for i in 0..25 {
        let number = 101 + i / 5;
        let unit = [10, 20, 30][(i / 5) % 3];
        let kind = ["FIC", "PIC", "LIC", "TIC"][(i / 15) % 4];
        let clean = match i % 5 {
            0 => format!("{unit}-{kind}-{number}.{}", ["PV", "SP"][(i / 5) % 2]),
            1 => format!("{unit}-{kind}-{number}.OUT"),
            2 => format!("{unit}-{kind}-{number}.MODE"),
            3 => format!("{unit}-P-{number}.{}", ["RUN", "FLT"][(i / 5) % 2]),
            _ => format!("{unit}-P-{number}.STATUS"),
        };
        let mut name = clean.clone();
        if i < 15 {
            name.replace_range(1..2, "O");
        } else if i < 20 {
            name.remove(2);
        } else {
            name.push(' ');
        }
        let marker = format!("\"name\":\"{name}\",\"correction\":\"");
        let correction = json
            .split_once(&marker)
            .unwrap_or_else(|| panic!("missing {name:?}"))
            .1
            .split_once('\"')
            .unwrap()
            .0;
        assert!(
            correction.is_empty() || correction == clean,
            "wrong correction for {name:?}: {correction:?}"
        );
    }
    assert!(
        json.matches("\"name\":").count() <= 27,
        "too many false alarms: {json}"
    );
    assert_eq!(run(&dir, &["demo"]).status.code(), Some(2));
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn matching_demo_and_export() {
    let dir = scratch();
    let _ = run(&dir, &["demo"]);
    let output = run(
        &dir,
        &[
            "match",
            "taggrammar-demo-old.csv",
            "taggrammar-demo-new.csv",
            "--export",
            "map.csv",
        ],
    );
    assert_ne!(
        output.status.code(),
        Some(2),
        "{}",
        String::from_utf8_lossy(&output.stderr)
    );
    let map = std::fs::read_to_string(dir.join("map.csv")).unwrap();
    assert!(map.starts_with("old,new,confidence,check by hand\n"));
    assert_eq!(map.lines().count(), 416);
    assert_eq!(
        map.lines()
            .filter(|line| line.ends_with(",no partner"))
            .count(),
        35
    );
    let mut unflagged = 0;
    for (i, line) in map.lines().skip(1).enumerate() {
        if i < 380 {
            let unit = ["FIC", "PIC", "LIC"][i % 3];
            let expected = format!("\"{unit}-{i:03}.PV\",\"{unit}_{i:04}_PV\",");
            if line.ends_with(",false") {
                assert!(line.starts_with(&expected), "wrong unflagged pair: {line}");
                unflagged += 1;
            }
        } else if i < 400 {
            assert!(
                line.ends_with(",,,no partner"),
                "wrong unmatched row: {line}"
            );
        }
    }
    assert!(
        unflagged >= 342,
        "only {unflagged}/380 true pairs unflagged"
    );
    for i in 0..15 {
        let new_only = format!("FIC_{:04}_PV", 500 + i);
        for line in map.lines().skip(1).filter(|line| line.contains(&new_only)) {
            assert!(
                line.ends_with(",,no partner"),
                "new-only name paired without flag: {line}"
            );
        }
    }
    let terminal = String::from_utf8_lossy(&output.stdout);
    assert!(terminal.contains(
        "Matching: 380 pairs proposed, 0 to check by hand, 20 old and 15 new without a partner."
    ));
    let report = std::fs::read_to_string(dir.join("taggrammar-demo-old.taggrammar.html")).unwrap();
    assert!(report.contains("Old names without a partner"));
    assert!(report.contains("New names without a partner"));
    assert!(!report.contains("0.000"));
    for i in 400..420 {
        let old_only = format!("FIC-{i:03}.PV");
        let line = map.lines().find(|line| line.contains(&old_only)).unwrap();
        assert!(line.ends_with(",,,no partner"));
    }
    assert_eq!(
        run(
            &dir,
            &[
                "match",
                "taggrammar-demo-old.csv",
                "taggrammar-demo-new.csv",
                "--export",
                "map.csv"
            ]
        )
        .status
        .code(),
        Some(2)
    );
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn matching_json_and_exit_codes() {
    let dir = scratch();
    std::fs::write(dir.join("old.csv"), "tag\nFIC-400.PV\nFIC-001.PV\n").unwrap();
    std::fs::write(dir.join("new.csv"), "tag\nFIC-500.PV\nFIC-001.PV\n").unwrap();
    let args = ["match", "old.csv", "new.csv", "--json"];
    let first = run(&dir, &args);
    let second = run(&dir, &args);
    assert_eq!(first.status.code(), Some(1));
    assert_eq!(first.stdout, second.stdout);
    let text = String::from_utf8(first.stdout).unwrap();
    assert!(
        text.contains("\"old_without_partner\":[\"FIC-400.PV\"]"),
        "{text}"
    );
    assert!(
        text.contains("\"new_without_partner\":[\"FIC-500.PV\"]"),
        "{text}"
    );
    assert!(text.contains("\"check_by_hand\":false"), "{text}");
    assert_eq!(
        run(&dir, &["match", "old.csv", "old.csv"]).status.code(),
        Some(0)
    );
    assert_eq!(
        run(&dir, &["match", "old.csv", "missing.csv"])
            .status
            .code(),
        Some(2)
    );
    let clean = format!(
        "tag\n{}",
        (0..100)
            .map(|i| format!("FIC-{i:03}.PV\n"))
            .collect::<String>()
    );
    std::fs::write(dir.join("clean.csv"), clean).unwrap();
    assert_eq!(
        run(&dir, &["clean.csv", "--out", "custom.html"])
            .status
            .code(),
        Some(0)
    );
    assert!(dir.join("custom.html").exists());
    assert_eq!(
        run(&dir, &["clean.csv", "--out", "clean.csv"])
            .status
            .code(),
        Some(2)
    );
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn empty_tag_cells_are_skipped_and_counted() {
    let dir = scratch();
    std::fs::write(
        dir.join("names.csv"),
        "tag,description\nFIC-001.PV,valid\n,empty\n",
    )
    .unwrap();
    let output = run(&dir, &["names.csv"]);
    assert_ne!(output.status.code(), Some(2));
    assert!(String::from_utf8_lossy(&output.stderr).contains("Skipped 1 empty tag cells"));
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn invalid_text_is_kept_for_manual_matching() {
    let dir = scratch();
    std::fs::write(dir.join("old.csv"), b"tag\nFIC-001.PV\nBAD-\xff\n").unwrap();
    std::fs::write(dir.join("new.csv"), b"tag\nFIC-001.PV\nOTHER-\xff\n").unwrap();
    let output = run(&dir, &["match", "old.csv", "new.csv"]);
    assert_eq!(output.status.code(), Some(1));
    let text = String::from_utf8(output.stdout).unwrap();
    assert!(text.contains("1 old and 1 new without a partner"));
    let report = std::fs::read_to_string(dir.join("old.taggrammar.html")).unwrap();
    assert_eq!(report.matches("not valid text, check by hand").count(), 2);
    assert!(report.contains("1 old names and 1 new names have none"));
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn bad_inputs_exit_two() {
    let dir = scratch();
    assert_eq!(run(&dir, &["missing.csv"]).status.code(), Some(2));
    std::fs::write(dir.join("list.csv"), "tag\nFIC-100.PV\n").unwrap();
    assert_eq!(
        run(&dir, &["list.csv", "--column", "missing"])
            .status
            .code(),
        Some(2)
    );
    assert_eq!(run(&dir, &["list.csv", "--column"]).status.code(), Some(2));
    assert_eq!(run(&dir, &["list.csv", "--unknown"]).status.code(), Some(2));
    assert_eq!(
        run(&dir, &["list.csv", "--export", "map.csv"])
            .status
            .code(),
        Some(2)
    );
    std::fs::remove_dir_all(dir).unwrap();
}
