//! The cards under the menu bar's icons, drawn by the desktop companion
//! (`wave.exe`, window class `MacUIDesk`). Without it every icon keeps opening
//! what it always did.

use windows::{
    Win32::{
        Foundation::{LPARAM, POINT, WPARAM},
        UI::WindowsAndMessaging::{
            AllowSetForegroundWindow, FindWindowExW, GetSystemMetrics, GetWindowThreadProcessId,
            HWND_MESSAGE, PostMessageW, SM_CXVIRTUALSCREEN, SM_CYVIRTUALSCREEN,
            SM_XVIRTUALSCREEN, SM_YVIRTUALSCREEN, WM_APP,
        },
    },
    core::w,
};

/// Asks for a card: `WPARAM` is its kind, `LPARAM` the point it hangs from.
const SHOW: u32 = WM_APP + 3;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Card {
    Battery = 1,
    Sound,
    Wifi,
    Bluetooth,
    ControlCenter,
    Calendar,
    Keyboard,
    HiddenIcons,
}

/// The menus of the app in front, as macOS's: `WPARAM` is `MENU` plus one of
/// the ids below, 0 being the menu under the app's own name.
const MENU: usize = 16;
/// The pointer moved there with a menu open; nothing was pressed.
const FOLLOW: usize = 256;
/// The companion tells the bar which card is open (0 for none) with this.
pub const STATE: u32 = WM_APP + 60;

pub type Titles = &'static [(u8, &'static str)];

const FINDER: Titles = &[
    (1, "Tệp"),
    (2, "Sửa"),
    (3, "Xem"),
    (6, "Đi"),
    (8, "Cửa sổ"),
    (9, "Trợ giúp"),
];
const BROWSER: Titles = &[
    (1, "Tệp"),
    (2, "Sửa"),
    (3, "Xem"),
    (4, "Lịch sử"),
    (5, "Dấu trang"),
    (8, "Cửa sổ"),
    (9, "Trợ giúp"),
];
const EDITOR: Titles = &[
    (1, "Tệp"),
    (2, "Sửa"),
    (7, "Chọn"),
    (3, "Xem"),
    (6, "Đi"),
    (10, "Chạy"),
    (11, "Terminal"),
    (8, "Cửa sổ"),
    (9, "Trợ giúp"),
];
const OTHER: Titles = &[
    (1, "Tệp"),
    (2, "Sửa"),
    (3, "Xem"),
    (8, "Cửa sổ"),
    (9, "Trợ giúp"),
];

/// How macOS calls the app whose program is `path`, if it differs from the
/// name Windows gives it, and the titles of its menus.
pub fn app(path: &str) -> (Option<&'static str>, Titles) {
    let file = path.rsplit(['\\', '/']).next().unwrap_or(path);
    let stem = file.strip_suffix(".exe").unwrap_or(file);
    match stem {
        "explorer" => (Some("Finder"), FINDER),
        "chrome" => (Some("Chrome"), BROWSER),
        "msedge" => (Some("Microsoft Edge"), BROWSER),
        "firefox" => (Some("Firefox"), BROWSER),
        "brave" => (Some("Brave Browser"), BROWSER),
        "opera" | "vivaldi" => (None, BROWSER),
        "code" => (Some("Code"), EDITOR),
        "cursor" => (Some("Cursor"), EDITOR),
        _ => (None, OTHER),
    }
}

/// What an icon or a title of the bar opens, as the companion numbers it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Opens {
    Card(Card),
    Menu(u8),
}

impl Opens {
    pub fn code(self) -> usize {
        match self {
            Self::Card(card) => card as usize,
            Self::Menu(id) => MENU + usize::from(id),
        }
    }
}

fn pack(anchor: POINT) -> isize {
    ((anchor.y as isize & 0xffff) << 16) | (anchor.x as isize & 0xffff)
}

/// Whether the companion took the request. It draws on the display of `anchor`.
/// Asked again for what is open, it closes it, as a second press does.
pub fn show(what: Opens, anchor: POINT) -> bool {
    post(what.code(), anchor)
}

/// Moves the open menu on to `what`, which stays if it is already open.
pub fn follow(what: Opens, anchor: POINT) -> bool {
    post(what.code() | FOLLOW, anchor)
}

fn post(code: usize, anchor: POINT) -> bool {
    // SAFETY: Read-only lookups, then a posted message to a window of ours.
    unsafe {
        let (left, top) = (
            GetSystemMetrics(SM_XVIRTUALSCREEN),
            GetSystemMetrics(SM_YVIRTUALSCREEN),
        );
        if !(left..left + GetSystemMetrics(SM_CXVIRTUALSCREEN)).contains(&anchor.x)
            || !(top..top + GetSystemMetrics(SM_CYVIRTUALSCREEN)).contains(&anchor.y)
        {
            return false;
        }
        let Ok(window) = FindWindowExW(Some(HWND_MESSAGE), None, w!("MacUIDesk"), None) else {
            return false;
        };
        let mut process = 0;
        GetWindowThreadProcessId(window, Some(&mut process));
        // The card closes when it loses the focus, so it needs to get it.
        let _ = AllowSetForegroundWindow(process);
        PostMessageW(
            Some(window),
            SHOW,
            WPARAM(code),
            LPARAM(pack(anchor)),
        )
        .is_ok()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn packs_the_anchor_as_a_mouse_message_does() {
        assert_eq!(pack(POINT { x: 2455, y: 56 }), (56 << 16) | 2455);
        // A display to the left of the main one.
        assert_eq!(pack(POINT { x: -100, y: 56 }), (56 << 16) | 0xff9c);
        assert_eq!(Opens::Card(Card::HiddenIcons).code(), 8);
        assert_eq!(Opens::Menu(0).code(), 16);
    }

    #[test]
    fn names_the_apps_as_macos_does() {
        assert_eq!(app(r"c:\windows\explorer.exe"), (Some("Finder"), FINDER));
        assert_eq!(app(r"c:\x\application\chrome.exe").0, Some("Chrome"));
        assert_eq!(app(r"c:\x\zalo.exe"), (None, OTHER));
        assert_eq!(app(r"shell:AppsFolder\Some.App!App"), (None, OTHER));
    }
}
