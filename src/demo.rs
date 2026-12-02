use std::path::Path;

pub fn write_demo() -> Result<String, String> {
    let mut csv = String::from("tag,description\n");
    for i in 0..1200 {
        let number = 101 + i / 5;
        let unit = [10, 20, 30][(i / 5) % 3];
        let kind = ["FIC", "PIC", "LIC", "TIC"][(i / 15) % 4];
        let mut name = match i % 5 {
            0 => format!("{unit}-{kind}-{number}.{}", ["PV", "SP"][(i / 5) % 2]),
            1 => format!("{unit}-{kind}-{number}.OUT"),
            2 => format!("{unit}-{kind}-{number}.MODE"),
            3 => format!("{unit}-P-{number}.{}", ["RUN", "FLT"][(i / 5) % 2]),
            _ => format!("{unit}-P-{number}.STATUS"),
        };
        if i < 15 {
            name.replace_range(1..2, "O");
        } else if i < 20 {
            name.remove(2);
        } else if i < 25 {
            name.push(' ');
        }
        csv.push_str(&format!("{name},Synthetic tag {i}\n"));
    }
    let mut old = String::from("tag,description\n");
    let mut new = String::from("tag,description\n");
    for i in 0..380 {
        let unit = ["FIC", "PIC", "LIC"][i % 3];
        old.push_str(&format!("{unit}-{i:03}.PV,Synthetic tag {i}\n"));
        new.push_str(&format!("{unit}_{i:04}_PV,Synthetic tag {i}\n"));
    }
    for i in 0..20 {
        old.push_str(&format!("FIC-{:03}.PV,Old only\n", 400 + i));
    }
    for i in 0..15 {
        new.push_str(&format!("FIC_{:04}_PV,New only\n", 500 + i));
    }
    let files = [
        ("taggrammar-demo.csv", csv),
        ("taggrammar-demo-old.csv", old),
        ("taggrammar-demo-new.csv", new),
    ];
    for (path, _) in &files {
        if Path::new(path).exists() {
            return Err(format!(
                "refusing to overwrite {path}; move it or use another folder"
            ));
        }
    }
    for (path, content) in files {
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(path)
            .map_err(|e| format!("could not create {path} without overwriting: {e}"))?;
        std::io::Write::write_all(&mut file, content.as_bytes())
            .map_err(|e| format!("could not write {path}: {e}"))?;
    }
    Ok("taggrammar-demo.csv".into())
}
