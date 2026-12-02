use std::path::PathBuf;

fn main() {
    let mut core = cc::Build::new();
    core.file("core/taggrammar_core.c")
        .flag_if_supported("-std=c99");
    let mut ml = cc::Build::new();
    ml.cpp(true).file("ml/taggrammar_ml.cpp").std("c++17");
    if let Some(include) = std::env::var_os("DEP_PLANTBENCH_INCLUDE") {
        let path = PathBuf::from(include);
        core.include(&path);
        ml.include(&path);
    }
    // A static linker resolves symbols left to right: the library that uses
    // comes before the one that provides.
    ml.compile("taggrammar_ml");
    core.compile("taggrammar_core");
    for path in [
        "core/taggrammar_core.c",
        "core/taggrammar_core.h",
        "ml/taggrammar_ml.cpp",
        "ml/taggrammar_ml.h",
    ] {
        println!("cargo:rerun-if-changed={path}");
    }
}
