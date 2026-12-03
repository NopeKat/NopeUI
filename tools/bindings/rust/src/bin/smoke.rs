// Drives the real nopeui.dll through the generated Rust bindings.
//
// The generated wrappers are only proven once Rust compiles them and calls the
// exports the shared library actually ships.
#![allow(non_snake_case)]

use core::ffi::c_void;

use nopeui::{name, ButtonProps, NopeUIStr};

const OK: i32 = 0;

extern "C" {
    fn nopeui_init(desc: *const c_void) -> i32;
    fn nopeui_shutdown();
    fn nopeui_node_create(kind: NopeUIStr, node: *mut *mut c_void) -> i32;
    fn nopeui_node_release(node: *mut c_void);
    fn nopeui_node_get_str(node: *mut c_void, key: NopeUIStr, value: *mut NopeUIStr) -> i32;
    fn nopeui_node_get_number(node: *mut c_void, key: NopeUIStr, value: *mut f64) -> i32;
}

fn check(condition: bool, what: &str) {
    if !condition {
        eprintln!("check failed: {what}");
        std::process::exit(1);
    }
}

fn text(value: NopeUIStr) -> String {
    let units = unsafe { core::slice::from_raw_parts(value.data, value.size) };
    String::from_utf16(units).expect("the abi returns utf-16")
}

fn main() {
    unsafe {
        check(nopeui_init(core::ptr::null()) == OK, "init");

        let mut node: *mut c_void = core::ptr::null_mut();
        check(nopeui_node_create(name("button"), &mut node) == OK, "create a button");
        check(!node.is_null(), "node handle");

        let props = ButtonProps { node };
        check(props.set_text("Save") == OK, "set Text");
        check(props.set_width(120.0) == OK, "set Width");
        check(props.set_is_enabled(true) == OK, "set IsEnabled");

        let mut read = NopeUIStr { data: core::ptr::null(), size: 0 };
        check(nopeui_node_get_str(node, name("Text"), &mut read) == OK, "get Text");
        check(text(read) == "Save", "Text round trip");

        let mut width = 0.0;
        check(nopeui_node_get_number(node, name("Width"), &mut width) == OK, "get Width");
        check((width - 120.0).abs() < 0.5, "Width round trip");

        nopeui_node_release(node);
        nopeui_shutdown();
    }
    println!("rust smoke ok");
}
