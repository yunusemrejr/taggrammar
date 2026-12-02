use std::ffi::{c_char, c_int};

#[repr(C)]
struct Text {
    data: *const c_char,
    length: usize,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Finding {
    pub kind: i32,
    pub confidence: f64,
    pub surprise: f64,
    pub correction_offset: usize,
    pub correction_length: usize,
    pub family_example_index: usize,
    pub surprise_rank: usize,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Match {
    pub partner: isize,
    pub confidence: f64,
    pub needs_human: i32,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Family {
    pub example_index: usize,
    pub count: usize,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
struct Gap {
    example_index: usize,
    digit_offset: usize,
    digit_length: usize,
    first: u64,
    last: u64,
}
extern "C" {
    fn tg_summarize(
        names: *const Text,
        count: usize,
        families: *mut Family,
        family_capacity: usize,
        family_count: *mut usize,
        gaps: *mut Gap,
        gap_capacity: usize,
        gap_count: *mut usize,
    ) -> c_int;
    fn tg_learn_score(
        names: *const Text,
        count: usize,
        results: *mut Finding,
        capacity: usize,
        corrections: *mut c_char,
        correction_capacity: usize,
        required: *mut usize,
    ) -> c_int;
    fn tg_match(
        old: *const Text,
        old_count: usize,
        new: *const Text,
        new_count: usize,
        results: *mut Match,
        capacity: usize,
    ) -> c_int;
}
fn texts(names: &[String]) -> Vec<Text> {
    names
        .iter()
        .map(|s| Text {
            data: s.as_ptr().cast(),
            length: s.len(),
        })
        .collect()
}
pub fn learn(names: &[String]) -> Result<(Vec<Finding>, Vec<String>), String> {
    if names.is_empty() {
        return Err("expected at least one tag name, found no rows".into());
    }
    let input = texts(names);
    let mut findings = vec![Finding::default(); names.len()];
    let mut required = 0;
    let status = unsafe {
        tg_learn_score(
            input.as_ptr(),
            input.len(),
            findings.as_mut_ptr(),
            findings.len(),
            std::ptr::null_mut(),
            0,
            &mut required,
        )
    };
    if status != 0 && status != 2 {
        return Err(format!(
            "learning kernel rejected the input (status {status})"
        ));
    }
    let mut bytes = vec![0u8; required];
    let status = unsafe {
        tg_learn_score(
            input.as_ptr(),
            input.len(),
            findings.as_mut_ptr(),
            findings.len(),
            bytes.as_mut_ptr().cast(),
            bytes.len(),
            &mut required,
        )
    };
    if status != 0 {
        return Err(format!("learning kernel failed (status {status})"));
    }
    let corrections = findings
        .iter()
        .map(|f| {
            let end = f
                .correction_offset
                .checked_add(f.correction_length)
                .ok_or("invalid correction bounds")?;
            let slice = bytes
                .get(f.correction_offset..end)
                .ok_or("invalid correction bounds")?;
            String::from_utf8(slice.to_vec()).map_err(|_| "invalid correction encoding")
        })
        .collect::<Result<Vec<_>, _>>()
        .map_err(str::to_owned)?;
    Ok((findings, corrections))
}
pub fn families(names: &[String]) -> Result<Vec<Family>, String> {
    let input = texts(names);
    let mut family_count = 0;
    let mut gap_count = 0;
    let status = unsafe {
        tg_summarize(
            input.as_ptr(),
            input.len(),
            std::ptr::null_mut(),
            0,
            &mut family_count,
            std::ptr::null_mut(),
            0,
            &mut gap_count,
        )
    };
    if status != 0 && status != 2 {
        return Err(format!("family summary failed (status {status})"));
    }
    let mut families = vec![Family::default(); family_count];
    let mut gaps = vec![Gap::default(); gap_count];
    let status = unsafe {
        tg_summarize(
            input.as_ptr(),
            input.len(),
            families.as_mut_ptr(),
            families.len(),
            &mut family_count,
            gaps.as_mut_ptr(),
            gaps.len(),
            &mut gap_count,
        )
    };
    if status != 0
        || family_count != families.len()
        || families.iter().any(|f| f.example_index >= names.len())
    {
        return Err(format!("family summary failed (status {status})"));
    }
    Ok(families)
}

pub fn matching(old: &[String], new: &[String]) -> Result<Vec<Match>, String> {
    if old.is_empty() || new.is_empty() {
        return Err("expected at least one name in each list".into());
    }
    let a = texts(old);
    let b = texts(new);
    let mut results = vec![Match::default(); a.len()];
    let status = unsafe {
        tg_match(
            a.as_ptr(),
            a.len(),
            b.as_ptr(),
            b.len(),
            results.as_mut_ptr(),
            results.len(),
        )
    };
    if status != 0 {
        return Err(format!("matching kernel failed (status {status})"));
    }
    if results
        .iter()
        .any(|r| r.partner < -1 || (r.partner >= 0 && r.partner as usize >= new.len()))
    {
        return Err("matching kernel returned an invalid index".into());
    }
    Ok(results)
}
