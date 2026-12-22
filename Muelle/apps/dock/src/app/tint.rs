//! An always visible menu bar takes the colour of the maximized window under
//! it. The screen is read once things settle, only on window events.
//! A clear bar takes the tone of its content from the wallpaper instead.

use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};

use anyhow::Result;
use muelle_shell::{sample, system::primary_monitor, tracker, wallpaper};
use windows::Win32::{
    Foundation::{LPARAM, WPARAM},
    System::Com::{COINIT_MULTITHREADED, CoInitializeEx, CoUninitialize},
    UI::WindowsAndMessaging::{PostMessageW, SetTimer},
};

use super::{App, WALLPAPER_TONE, lifecycle::main_window};
use crate::menubar::MenuBar;

pub(super) const TIMER: usize = super::TINT_TIMER;
/// Long enough for a window to finish maximizing and paint.
const DELAY_MS: u32 = 250;
/// A read is on its way. Postponing it on every event would starve it while
/// a window keeps reporting changes.
static PENDING: AtomicBool = AtomicBool::new(false);
/// How many readings of the wallpaper are asked for; the thread that raised it
/// from zero does them all.
static READINGS: AtomicU32 = AtomicU32::new(0);

/// Reads, on a thread of its own, whether the wallpaper is bright under the
/// menu bar, and has the bar redrawn if that changed.
pub(super) fn read_wallpaper() {
    if READINGS.fetch_add(1, Ordering::AcqRel) > 0 {
        return;
    }
    std::thread::spawn(|| {
        // SAFETY: COM is left on the thread that entered it.
        let entered = unsafe { CoInitializeEx(None, COINIT_MULTITHREADED) }.is_ok();
        loop {
            let asked = READINGS.load(Ordering::Acquire);
            if let Some(monitor) = primary_monitor() {
                let screen = monitor.screen;
                let color = wallpaper::top_color(
                    (screen.right - screen.left).max(0) as u32,
                    (screen.bottom - screen.top).max(0) as u32,
                    MenuBar::strip_height(monitor.scale).max(0) as u32,
                );
                if crate::appearance::set_wallpaper_light(sample::is_light(color)) {
                    // SAFETY: A message without pointers to our own window.
                    let _ = unsafe {
                        PostMessageW(Some(main_window()), WALLPAPER_TONE, WPARAM(0), LPARAM(0))
                    };
                }
            }
            if READINGS
                .compare_exchange(asked, 0, Ordering::AcqRel, Ordering::Acquire)
                .is_ok()
            {
                break;
            }
        }
        if entered {
            // SAFETY: Paired with the initialization above.
            unsafe { CoUninitialize() };
        }
    });
}

impl App {
    pub(super) fn is_listed(&self, hwnd: isize) -> bool {
        self.windows.iter().any(|window| window.hwnd == hwnd)
    }

    pub(super) fn schedule_bar_tint(&self) {
        if self.menubar.is_some() && !PENDING.swap(true, Ordering::Relaxed) {
            // SAFETY: A timer on our own window.
            unsafe {
                SetTimer(Some(self.input), TIMER, DELAY_MS, None);
            }
        }
    }

    pub(super) fn update_bar_tint(&mut self) -> Result<()> {
        PENDING.store(false, Ordering::Relaxed);
        let wanted = self.config.menu_bar_window_tint
            && !self.config.menu_bar_auto_hide
            && !self.config.menu_bar_smart_hide;
        let Some(bar) = &mut self.menubar else {
            return Ok(());
        };
        let Some(monitor) = primary_monitor() else {
            return Ok(());
        };
        let strip = monitor.screen.top + MenuBar::strip_height(monitor.scale);
        // A few pixels are a window's border or shadow, not a window there.
        let over_window = self.windows.iter().any(|window| {
            tracker::visible_rect(window.hwnd).is_some_and(|rect| {
                rect.top < strip - 8
                    && rect.bottom > monitor.screen.top + 8
                    && rect.left < monitor.screen.right
                    && rect.right > monitor.screen.left
            })
        });
        bar.set_over_window(&self.gfx, over_window)?;
        let listed = |hwnd: isize| self.windows.iter().any(|window| window.hwnd == hwnd);
        // Menus and the shell's own windows take the focus without covering
        // the window: keep reading the last one then.
        let front = tracker::foreground_window();
        let source = if listed(front) {
            front
        } else {
            bar.window_source()
        };
        let area = (wanted && listed(source))
            .then(|| tracker::screen_rect(source))
            .flatten()
            .filter(|(_, maximized)| *maximized)
            .and_then(|_| tracker::visible_rect(source))
            .filter(|rect| {
                let middle = rect.left + (rect.right - rect.left) / 2;
                middle >= monitor.screen.left && middle < monitor.screen.right
            });
        let Some(area) = area else {
            return bar.set_window_color(&self.gfx, 0, None);
        };
        let Some(row) = bar.tint_row(monitor.screen, monitor.scale) else {
            return Ok(());
        };
        let left = area.left.max(monitor.screen.left) + 8;
        let right = area.right.min(monitor.screen.right) - 8;
        match sample::row_color(left, row, right - left) {
            Some(color) => bar.set_window_color(&self.gfx, source, Some(color)),
            None => Ok(()),
        }
    }
}
