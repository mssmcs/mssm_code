// Translates a shader from WGSL to SPIR-V, which is what Vulkan reads: translate <from.wgsl> <to.spv>
//
// This is almost what the program naga does. But to be safe with shaders from anywhere, that one adds a
// counter to each loop, which ends it after 2^64 turns. Ours have no endless loops, and a scene with 64
// lights took 1.5 times as long with it, drawn without a graphics card.

use naga::{back::spv, front::wgsl, valid};
use std::{env, fs, process::exit};

fn main() {
    let paths: Vec<String> = env::args().skip(1).collect();
    let [from, to] = paths.as_slice() else {
        fail("translate <from.wgsl> <to.spv>");
    };
    let code = fs::read_to_string(from).unwrap_or_else(|error| fail(&format!("{from}: {error}")));
    let module = wgsl::parse_str(&code).unwrap_or_else(|error| fail(&error.emit_to_string(&code)));
    let info = valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::default())
        .validate(&module)
        .unwrap_or_else(|error| fail(&error.emit_to_string(&code)));

    let mut options = spv::Options {
        force_loop_bounding: false,
        ..Default::default()
    };
    options.flags.remove(spv::WriterFlags::DEBUG); // the names of everything
    let words = spv::write_vec(&module, &info, &options, None).unwrap_or_else(|error| fail(&error.to_string()));
    let bytes: Vec<u8> = words.iter().flat_map(|word| word.to_le_bytes()).collect();
    fs::write(to, bytes).unwrap_or_else(|error| fail(&format!("{to}: {error}")));
}

fn fail(message: &str) -> ! {
    eprintln!("{message}");
    exit(1);
}
