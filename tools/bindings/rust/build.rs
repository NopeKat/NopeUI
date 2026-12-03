// Points the linker at the shared library the smoke binary loads.
//
// The path comes from NOPEUI_LIB_DIR so a checkout stays free of absolute
// paths; the build script only forwards it and asks for the import library.
fn main() {
    if let Ok(dir) = std::env::var("NOPEUI_LIB_DIR") {
        println!("cargo:rustc-link-search=native={dir}");
    }
    println!("cargo:rustc-link-lib=nopeui");
}
