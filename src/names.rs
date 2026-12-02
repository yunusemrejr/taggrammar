use std::path::Path;

#[derive(Debug, PartialEq, Eq)]
pub struct Name {
    pub text: String,
    pub valid_text: bool,
}

fn fields(line: &[u8], delimiter: Option<u8>) -> Result<Vec<Vec<u8>>, String> {
    let Some(delimiter) = delimiter else {
        return Ok(vec![line.to_vec()]);
    };
    let mut result = Vec::new();
    let mut field = Vec::new();
    let mut quoted = false;
    let mut closed = false;
    let mut i = 0;
    while i < line.len() {
        let c = line[i];
        if quoted {
            if c == b'"' {
                if line.get(i + 1) == Some(&b'"') {
                    field.push(b'"');
                    i += 1;
                } else {
                    quoted = false;
                    closed = true;
                }
            } else {
                field.push(c);
            }
        } else if c == delimiter {
            result.push(std::mem::take(&mut field));
            closed = false;
        } else if c == b'"' && field.is_empty() && !closed {
            quoted = true;
        } else if closed || c == b'"' {
            return Err("unexpected character after or inside a quoted field".into());
        } else {
            field.push(c);
        }
        i += 1;
    }
    if quoted {
        return Err("unterminated quoted field".into());
    }
    result.push(field);
    Ok(result)
}

pub fn read(path: &Path, column: Option<&str>) -> Result<Vec<Name>, String> {
    let bytes =
        std::fs::read(path).map_err(|e| format!("{}: could not read file: {e}", path.display()))?;
    parse(&bytes, column).map_err(|e| format!("{}: {e}", path.display()))
}

fn parse(bytes: &[u8], column: Option<&str>) -> Result<Vec<Name>, String> {
    let bytes = bytes.strip_prefix(&[0xef, 0xbb, 0xbf]).unwrap_or(bytes);
    let lines: Vec<&[u8]> = bytes
        .split(|&b| b == b'\n')
        .map(|l| l.strip_suffix(b"\r").unwrap_or(l))
        .filter(|l| !l.is_empty())
        .collect();
    if lines.len() < 2 {
        return Err("expected a header and at least one tag row".into());
    }
    let delimiter = [b'\t', b';', b','].into_iter().find(|&d| {
        let counts: Option<Vec<usize>> = lines
            .iter()
            .map(|line| fields(line, Some(d)).ok().map(|f| f.len()))
            .collect();
        counts.is_some_and(|v| v[0] > 1 && v.iter().all(|&n| n == v[0]))
    });
    let headers = fields(lines[0], delimiter)?;
    let index = if let Some(wanted) = column {
        headers
            .iter()
            .position(|h| std::str::from_utf8(h).is_ok_and(|s| s.eq_ignore_ascii_case(wanted)))
            .ok_or_else(|| format!("expected column {wanted}, but it was not found"))?
    } else {
        headers
            .iter()
            .position(|h| {
                let s = String::from_utf8_lossy(h).to_ascii_lowercase();
                ["tag", "name", "point"].iter().any(|word| s.contains(word))
            })
            .unwrap_or(0)
    };
    lines[1..]
        .iter()
        .map(|line| {
            let cells = fields(line, delimiter)?;
            let cell = cells.get(index).ok_or("missing tag column in row")?;
            Ok(Name {
                text: String::from_utf8_lossy(cell).into_owned(),
                valid_text: std::str::from_utf8(line).is_ok(),
            })
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn preserves_spaces_bom_and_crlf() {
        assert_eq!(
            parse(b"\xef\xbb\xbftag\r\n A \r\n\r\nB\n", None).unwrap(),
            vec![
                Name {
                    text: " A ".into(),
                    valid_text: true
                },
                Name {
                    text: "B".into(),
                    valid_text: true
                }
            ]
        );
    }
    #[test]
    fn reads_quotes_and_selected_column() {
        let rows = parse(b"description;point\nhello;\"a;\"\"b\"\n", Some("point")).unwrap();
        assert_eq!(rows[0].text, "a;\"b");
        assert!(parse(b"a,b\nx,y\n", Some("missing")).is_err());
    }
    #[test]
    fn inconsistent_delimiter_is_plain_text() {
        let rows = parse(b"name\nA,B\nC\n", None).unwrap();
        assert_eq!(rows[0].text, "A,B");
    }
    #[test]
    fn keeps_invalid_text() {
        let rows = parse(b"tag\nA\xffB\n", None).unwrap();
        assert!(!rows[0].valid_text);
        assert_eq!(rows[0].text, "A\u{fffd}B");
    }
    #[test]
    fn selects_first_matching_header() {
        let rows = parse(b"other,Tag Name,point\na, x ,z\n", None).unwrap();
        assert_eq!(rows[0].text, " x ");
    }
}
