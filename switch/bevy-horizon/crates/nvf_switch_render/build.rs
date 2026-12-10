use std::{env, path::PathBuf, process::Command};

/// Compiles native/present.c on Horizon and links the same patched deko3d that wgpu_deko3d
/// links (scripts/build_uam.sh), so there is one copy of it in the NRO.
fn main() {
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("horizon") {
        return;
    }
    println!("cargo:rerun-if-changed=native/present.c");
    println!("cargo:rerun-if-env-changed=BEVY_HORIZON_UAM_LIB");
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let object = out.join("nvs_present.o");
    let status = Command::new("aarch64-none-elf-gcc")
        .args(["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE", "-D__SWITCH__", "-O2",
               "-Wall", "-Wextra", "-Werror", "-I/opt/devkitpro/libnx/include", "-c", "native/present.c", "-o"])
        .arg(&object)
        .status()
        .expect("run aarch64-none-elf-gcc (devkitA64)");
    assert!(status.success(), "compiling native/present.c failed");
    let archive = out.join("libnvs_present.a");
    let _ = std::fs::remove_file(&archive);
    let status = Command::new("aarch64-none-elf-ar").arg("crs").arg(&archive).arg(&object).status().expect("run aarch64-none-elf-ar");
    assert!(status.success(), "archiving present.c failed");
    println!("cargo:rustc-link-search=native={}", out.display());
    println!("cargo:rustc-link-lib=static=nvs_present");
    // deko3d after this archive, so its symbols resolve whatever order rustc puts the crates in.
    let lib = match env::var_os("BEVY_HORIZON_UAM_LIB") {
        Some(dir) => PathBuf::from(dir),
        None => PathBuf::from(env::var_os("CARGO_MANIFEST_DIR").unwrap()).join("../../deko3d/lib"),
    };
    assert!(lib.join("libdeko3d_bh.a").is_file(), "missing {}: run scripts/build_uam.sh", lib.join("libdeko3d_bh.a").display());
    println!("cargo:rustc-link-search=native={}", lib.display());
    println!("cargo:rustc-link-lib=static=deko3d_bh");
    println!("cargo:rustc-link-lib=stdc++");
}
