use std::env;
use std::path::PathBuf;
use std::process::Command;

fn compiler_candidates() -> Vec<String> {
    [
        env::var("CXX_x86_64_pc_windows_gnu").unwrap_or_default(),
        env::var("CXX").unwrap_or_default(),
        "x86_64-w64-mingw32-g++-posix".to_string(),
        "x86_64-w64-mingw32-g++".to_string(),
        "g++".to_string(),
    ]
    .into_iter()
    .filter(|item| !item.is_empty())
    .collect()
}

fn find_static_lib(file_name: &str) -> Option<PathBuf> {
    if let Ok(dir) = env::var("ACL_STDCXX_LIB_DIR") {
        if dir == "none" {
            if file_name == "libstdc++.a" {
                return None;
            }
        } else if dir.is_empty() {
            return None;
        } else {
            let path = PathBuf::from(dir).join(file_name);
            return if path.exists() { Some(path) } else { None };
        }
    }
    for compiler in compiler_candidates() {
        let Ok(output) = Command::new(&compiler).arg(format!("-print-file-name={file_name}")).output() else {
            continue;
        };
        let Ok(text) = String::from_utf8(output.stdout) else {
            continue;
        };
        let path = PathBuf::from(text.trim());
        if path.is_absolute() && path.exists() && text.contains("mingw") {
            return Some(path);
        }
    }
    None
}

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("manifest dir"));
    let target_os = env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    let target_env = env::var("CARGO_CFG_TARGET_ENV").unwrap_or_default();

    let lib_dir = env::var("ACL_CORE_LIB_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|_| {
            let platform = match target_os.as_str() {
                "windows" => "windows",
                "macos" => "macos",
                _ => "linux",
            };
            manifest_dir.join("../../core/build").join(platform)
        });

    println!("cargo:rerun-if-env-changed=ACL_CORE_LIB_DIR");
    println!("cargo:rerun-if-env-changed=ACL_STDCXX_LIB_DIR");
    if let Ok(extra) = env::var("ACL_EXTRA_LIB_DIR") {
        if !extra.is_empty() {
            println!("cargo:rustc-link-search=native={extra}");
        }
    }
    println!("cargo:rerun-if-changed={}", lib_dir.join("libacl_core.a").display());
    println!("cargo:rustc-link-search=native={}", lib_dir.display());
    println!("cargo:rustc-link-lib=static=acl_core");

    if target_os == "windows" && target_env == "gnu" {
        if let Some(stdcxx) = find_static_lib("libstdc++.a") {
            let mut linked_dirs = Vec::new();
            for (file, lib_name) in [
                (Some(stdcxx), "stdc++"),
                (find_static_lib("libwinpthread.a"), "winpthread"),
                (find_static_lib("libgcc_eh.a"), "gcc_eh"),
            ] {
                let Some(file) = file else {
                    continue;
                };
                if let Some(parent) = file.parent() {
                    if !linked_dirs.iter().any(|dir: &PathBuf| dir == parent) {
                        println!("cargo:rustc-link-search=native={}", parent.display());
                        linked_dirs.push(parent.to_path_buf());
                    }
                }
                println!("cargo:rustc-link-lib=static={lib_name}");
            }
        } else if let Some(libcxx) = find_static_lib("libc++.a") {
            let mut linked_dirs = Vec::new();
            for (file, lib_name) in [
                (Some(libcxx), "c++"),
                (find_static_lib("libc++abi.a"), "c++abi"),
                (find_static_lib("libunwind.a"), "unwind"),
                (find_static_lib("libwinpthread.a"), "winpthread"),
            ] {
                let Some(file) = file else {
                    continue;
                };
                if let Some(parent) = file.parent() {
                    if !linked_dirs.iter().any(|dir: &PathBuf| dir == parent) {
                        println!("cargo:rustc-link-search=native={}", parent.display());
                        linked_dirs.push(parent.to_path_buf());
                    }
                }
                println!("cargo:rustc-link-lib=static={lib_name}");
            }
        } else {
            println!("cargo:rustc-link-lib=dylib=stdc++");
        }
        println!("cargo:rustc-link-lib=dylib=ws2_32");
    } else if target_os == "macos" {
        println!("cargo:rustc-link-lib=dylib=c++");
    } else if target_env == "gnu" || target_os == "linux" {
        println!("cargo:rustc-link-lib=dylib=stdc++");
    }

    tauri_build::build();
}