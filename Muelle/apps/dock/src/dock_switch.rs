//! The Dock turned off by the user, with Windows' own taskbar in its place.
//! The menu bar and everything else go on.
//!
//! Kept as a file of its own beside `config.json`, not in it: Settings and
//! other versions rewrite that file with only the fields they know. The
//! desktop companion (`wave.exe`) reads and writes it too, and then posts
//! `muelle_shell::dock_link::DOCK_SWITCHED`.

use std::{
    fs, io,
    path::PathBuf,
    sync::atomic::{AtomicBool, Ordering},
};

static OFF: AtomicBool = AtomicBool::new(false);

fn file() -> PathBuf {
    muelle_config::default_path().with_file_name("dock-tat")
}

/// Whether the taskbar stands in for the Dock.
pub fn off() -> bool {
    OFF.load(Ordering::Relaxed)
}

/// Reads the choice again; `true` if it changed.
pub fn reload() -> bool {
    let off = file().exists();
    OFF.swap(off, Ordering::Relaxed) != off
}

/// Writes the opposite choice; `reload` then takes it.
pub fn toggle() -> io::Result<()> {
    if off() {
        match fs::remove_file(file()) {
            Err(error) if error.kind() != io::ErrorKind::NotFound => Err(error),
            _ => Ok(()),
        }
    } else {
        fs::write(file(), "")
    }
}

/// The menu item that switches between them.
pub fn label() -> &'static str {
    if off() {
        "Dùng lại Dock macOS"
    } else {
        "Dùng thanh taskbar của Windows"
    }
}
