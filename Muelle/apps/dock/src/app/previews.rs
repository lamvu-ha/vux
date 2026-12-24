//! Window preview dwell, presentation and stable ordering tests.

use anyhow::Result;
use muelle_config::WindowPreviews;
use muelle_core::{layout::Rect, magnify::magnify};
use windows::Win32::{
    Foundation::{HWND, POINT},
    UI::WindowsAndMessaging::{GetCursorPos, KillTimer, SetTimer},
};

use crate::{
    multi_window_view::{self, MultiWindowView},
    scene::Theme,
};

use super::{
    App, Entry, HIDE_DELAY_MS, HIDE_TIMER, PREVIEW_DWELL_MS, PREVIEW_SWITCH_MS, PREVIEW_TIMER, Role,
    Stage, window_of,
};

impl App {
    pub(super) fn preview_target(&self) -> Option<(&str, usize)> {
        if !self.hovering
            || self.menu_open
            || self.weather.popup.is_some()
            || self.press.is_some()
            || self.drag.is_some()
            || self.drag_over
            || self.fullscreen
            || self.switching
            || self.group_view.is_some()
            || self.folder_stack.is_some()
        {
            return None;
        }
        let index = self.hovered?;
        let entry = self.entries.get(index)?;
        let id = entry.id.as_deref()?;
        self.has_windows(entry).then_some((id, index))
    }

    fn has_windows(&self, entry: &Entry) -> bool {
        let Some(id) = entry.id.as_deref() else {
            return false;
        };
        match entry.role {
            Role::App if entry.running => self.windows.iter().any(|window| window.app_id == id),
            Role::Window => {
                window_of(id).is_some_and(|hwnd| self.windows.iter().any(|w| w.hwnd == hwnd))
            }
            _ => false,
        }
    }

    /// Whether the settings let hovering open the previews of `id` (issue #156).
    fn hover_shows(&self, id: &str) -> bool {
        match self.config.window_previews {
            WindowPreviews::Always => true,
            // A minimized window's own tile has just the one.
            WindowPreviews::Multiple => self
                .windows
                .iter()
                .filter(|w| w.app_id == id)
                .nth(1)
                .is_some(),
            WindowPreviews::Never => false,
        }
    }

    /// The icon under the pointer on another display's Dock and its place, if
    /// it has windows to show.
    fn mirror_preview_target(&self, hwnd: HWND) -> Option<(String, Rect)> {
        if self.menu_open || self.switching || self.drag.is_some() || self.drag_over {
            return None;
        }
        let mirror = self.dock_mirrors.iter().find(|m| m.input == hwnd)?;
        if !mirror.hovering || mirror.fullscreen {
            return None;
        }
        let stage = mirror.stage.as_ref()?;
        let index = mirror.hovered?;
        let entry = stage.key.entries.get(index)?;
        let state = magnify(
            &stage.layout,
            mirror.cursor,
            mirror.amount.value,
            &stage.magnifier,
        );
        let rect = *state.rects.get(index)?;
        self.has_windows(entry)
            .then(|| entry.id.clone().map(|id| (id, rect)))
            .flatten()
    }

    /// `aim_preview` for the Dock on another display.
    pub(super) fn aim_mirror_preview(&mut self, hwnd: HWND) {
        if let Some(quiet) = &self.preview_quiet {
            let under = self
                .dock_mirrors
                .iter()
                .find(|m| m.input == hwnd)
                .and_then(|m| m.stage.as_ref()?.key.entries.get(m.hovered?)?.id.as_ref());
            if under == Some(quiet) {
                self.cancel_preview_dwell();
                return;
            }
            self.preview_quiet = None;
        }
        let target = self
            .mirror_preview_target(hwnd)
            .map(|(id, _)| id)
            .filter(|id| self.hover_shows(id));
        if self
            .preview
            .as_ref()
            .is_some_and(|view| target.as_ref().is_none_or(|id| *id == view.app_id))
        {
            self.cancel_preview_dwell();
            return;
        }
        if target.is_some() && target == self.preview_candidate {
            return;
        }
        self.cancel_preview_dwell();
        if target.is_some() {
            let dwell = if self.preview.is_some() {
                PREVIEW_SWITCH_MS
            } else {
                PREVIEW_DWELL_MS
            };
            // SAFETY: The timer belongs to our UI window.
            unsafe { SetTimer(Some(self.input), PREVIEW_TIMER, dwell, None) };
            self.preview_candidate = target;
            self.preview_mirror = Some(hwnd.0 as isize);
        }
    }

    /// `show_windows_on_click` for the Dock on another display.
    pub(super) fn show_mirror_windows_on_click(&mut self, id: &str, hwnd: HWND) -> bool {
        if !self.config.click_shows_windows || self.preview_windows(id).len() < 2 {
            return false;
        }
        if self.preview.as_ref().is_some_and(|view| view.app_id == id) {
            return true;
        }
        let Some((_, rect)) = self
            .mirror_preview_target(hwnd)
            .filter(|(target, _)| target == id)
        else {
            return false;
        };
        self.cancel_preview_dwell();
        if let Err(error) = self.show_mirror_preview(id.to_owned(), rect, hwnd) {
            muelle_shell::log::line(&format!("selector de ventanas al hacer clic: {error:#}"));
        }
        self.preview.is_some()
    }

    fn show_mirror_preview(&mut self, id: String, rect: Rect, hwnd: HWND) -> Result<()> {
        let Some(stage) = self
            .dock_mirrors
            .iter()
            .find(|m| m.input == hwnd)
            .and_then(|m| m.stage.as_ref())
        else {
            return Ok(());
        };
        let (at, scale) = (Self::preview_anchor(stage, rect), stage.scale);
        self.present_preview(id, &at, scale)?;
        let open = self.preview.is_some();
        if let Some(mirror) = self.dock_mirrors.iter_mut().find(|m| m.input == hwnd) {
            mirror.previewing = open;
            mirror.render()?;
        }
        Ok(())
    }

    fn preview_anchor(stage: &Stage, rect: Rect) -> multi_window_view::Anchor {
        multi_window_view::Anchor {
            icon: stage.screen_rect(rect),
            screen: stage.key.screen,
            edge: stage.frame.edge,
        }
    }

    /// What opens its previews after the pointer rests on it: the preview
    /// target, as far as the settings let hovering open one (issue #156).
    fn hover_target(&self) -> Option<(&str, usize)> {
        let (id, index) = self.preview_target()?;
        self.hover_shows(id).then_some((id, index))
    }

    /// A click on an icon has chosen: as on the Windows taskbar, its previews
    /// stay away until the pointer leaves the icon and comes back. The pointer
    /// still rests there, and they would open again over the window that the
    /// click brings up, close as it comes to the front, and open once more.
    pub(super) fn quiet_preview(&mut self, id: &str) {
        self.cancel_preview_dwell();
        self.preview_quiet = Some(id.to_owned());
    }

    pub(super) fn aim_preview(&mut self) {
        // While a button is down nothing is a target; the icon under the
        // pointer is what tells whether it moved on.
        if self.preview_quiet.is_some() {
            let under = self
                .hovered
                .and_then(|index| self.entries.get(index))
                .and_then(|entry| entry.id.as_deref());
            if under == self.preview_quiet.as_deref() {
                self.cancel_preview_dwell();
                return;
            }
            self.preview_quiet = None;
        }
        let target = self.hover_target().map(|(id, _)| id);
        if self
            .preview
            .as_ref()
            .is_some_and(|picker| target.is_none_or(|id| id == picker.app_id))
        {
            self.cancel_preview_dwell();
            return;
        }
        if target == self.preview_candidate.as_deref() {
            return;
        }
        let candidate = target.map(str::to_owned);
        // Crossing a neighbor on the way to a card must not destroy the
        // current picker, so a replacement still dwells, though only briefly.
        self.cancel_preview_dwell();
        if candidate.is_some() {
            let dwell = if self.preview.is_some() {
                PREVIEW_SWITCH_MS
            } else {
                PREVIEW_DWELL_MS
            };
            // SAFETY: The timer belongs to our UI window.
            unsafe { SetTimer(Some(self.input), PREVIEW_TIMER, dwell, None) };
            self.preview_candidate = candidate;
        }
    }

    pub(super) fn cancel_preview_dwell(&mut self) {
        self.preview_mirror = None;
        if self.preview_candidate.take().is_some() {
            // SAFETY: The one-shot dwell belongs to our UI window.
            unsafe {
                let _ = KillTimer(Some(self.input), PREVIEW_TIMER);
            }
        }
    }

    pub(super) fn close_preview(&mut self) {
        if self.preview_candidate.take().is_none() && self.preview.is_none() {
            return;
        }
        // SAFETY: The timer belongs to our UI window.
        unsafe {
            let _ = KillTimer(Some(self.input), PREVIEW_TIMER);
        }
        if self.preview.take().is_some() && self.config.hides_automatically() && !self.hovering {
            unsafe { SetTimer(Some(self.input), HIDE_TIMER, HIDE_DELAY_MS, None) };
        }
    }

    pub(super) fn preview_tick(&mut self) -> Result<()> {
        let mut point = POINT::default();
        // SAFETY: Read-only pointer and window queries on the UI thread.
        if unsafe { GetCursorPos(&mut point) }.is_err() {
            self.close_preview();
            return Ok(());
        }
        // SAFETY: End the one-shot dwell before creating the preview.
        unsafe {
            let _ = KillTimer(Some(self.input), PREVIEW_TIMER);
        }
        let mirror = self.preview_mirror.take();
        let Some(candidate) = self.preview_candidate.take() else {
            return Ok(());
        };
        if let Some(window) = mirror {
            let hwnd = HWND(window as *mut _);
            // SAFETY: Read-only hit test.
            let under = unsafe { windows::Win32::UI::WindowsAndMessaging::WindowFromPoint(point) };
            return match self.mirror_preview_target(hwnd) {
                Some((id, rect)) if id == candidate && under == hwnd => {
                    self.show_mirror_preview(id, rect, hwnd)
                }
                _ => Ok(()),
            };
        }
        let Some((id, index)) = self.hover_target() else {
            return Ok(());
        };
        if id != candidate
            || unsafe { windows::Win32::UI::WindowsAndMessaging::WindowFromPoint(point) }
                != self.input
        {
            return Ok(());
        }
        self.show_preview(candidate, index)
    }

    /// As on the Windows taskbar, a click on an app with several windows
    /// shows them to pick from, instead of bringing them all to the front.
    /// Whether the picker is now open for `id`: false where it cannot open
    /// here (another icon under the pointer, a menu open, an unfolded group,
    /// a dock on another display), and the click then does what it did.
    pub(super) fn show_windows_on_click(&mut self, id: &str) -> bool {
        if self.preview.as_ref().is_some_and(|view| view.app_id == id) {
            return true;
        }
        let Some(index) = self
            .preview_target()
            .and_then(|(target, index)| (target == id).then_some(index))
        else {
            return false;
        };
        self.cancel_preview_dwell();
        if let Err(error) = self.show_preview(id.to_owned(), index) {
            muelle_shell::log::line(&format!("selector de ventanas al hacer clic: {error:#}"));
        }
        self.preview.is_some()
    }

    /// Whether a press on the hovered icon leaves its open picker up: the
    /// click that follows only keeps it, so it must not close and open again.
    /// Not when clicks bring the latest window forward instead: the press
    /// then closes a hover picker before the window comes to the front.
    pub(super) fn press_keeps_preview(&self) -> bool {
        let Some(view) = &self.preview else {
            return false;
        };
        if !self.config.click_shows_windows {
            return false;
        }
        self.hovered
            .and_then(|index| self.entries.get(index))
            .is_some_and(|entry| {
                entry.role == Role::App
                    && entry.id.as_deref() == Some(view.app_id.as_str())
                    && self.windows_of(&view.app_id).len() > 1
            })
    }

    fn show_preview(&mut self, candidate: String, index: usize) -> Result<()> {
        let Some(stage) = &self.stage else {
            return Ok(());
        };
        let state = magnify(
            &stage.layout,
            self.cursor,
            self.amount.value,
            &stage.magnifier,
        );
        let (at, scale) = (
            Self::preview_anchor(stage, state.rects[index]),
            stage.scale,
        );
        self.present_preview(candidate, &at, scale)
    }

    fn present_preview(
        &mut self,
        candidate: String,
        at: &multi_window_view::Anchor,
        scale: f32,
    ) -> Result<()> {
        let windows = self.preview_windows(&candidate);
        if windows.is_empty() {
            return Ok(());
        }
        let mut view = MultiWindowView::show(
            &self.gfx,
            candidate,
            windows,
            at,
            scale,
            Theme::new(crate::appearance::current()),
        )?;
        // Replacing an open view swaps the cards instead of opening again.
        if self.preview.is_some() {
            view.settle()?;
        }
        self.preview = Some(view);
        // The view owns its dismissal timer; `App::tick` paces its opening.
        self.render()?;
        Ok(())
    }

    fn preview_windows(&self, id: &str) -> Vec<isize> {
        if let Some(hwnd) = window_of(id) {
            self.windows
                .iter()
                .find(|w| w.hwnd == hwnd && self.window_on_display(hwnd, self.app_display()))
                .map(|w| w.hwnd)
                .into_iter()
                .collect()
        } else {
            let mut windows = self.preview_order.windows_of(&self.windows, id);
            let screen = self.app_display();
            windows.retain(|&hwnd| self.window_on_display(hwnd, screen));
            windows
        }
    }

    pub(super) fn sync_preview(&mut self) -> Result<()> {
        let Some(view) = &self.preview else {
            return Ok(());
        };
        let windows = self.preview_windows(&view.app_id);
        if windows.is_empty() {
            self.close_preview();
        } else if !view.matches(&windows)
            && let Some(view) = &mut self.preview
        {
            view.sync_windows(&self.gfx, windows)?;
        }
        Ok(())
    }
}

#[cfg(test)]
mod preview_order_tests {
    use super::super::PreviewOrder;
    use muelle_shell::tracker::TrackedWindow;

    fn window(hwnd: isize, app: &str, minimized: bool) -> TrackedWindow {
        TrackedWindow {
            hwnd,
            app_id: app.into(),
            minimized,
        }
    }

    #[test]
    fn activation_and_minimizing_do_not_move_preview_cards() {
        let mut order = PreviewOrder::default();
        order.update(&[
            window(3, "browser", false),
            window(2, "browser", false),
            window(1, "browser", false),
        ]);
        let current = [
            window(1, "browser", false),
            window(3, "browser", true),
            window(2, "browser", false),
        ];
        order.update(&current);
        assert_eq!(order.windows_of(&current, "browser"), vec![1, 2, 3]);
        assert_eq!(
            current[0].hwnd, 1,
            "activation order must remain independent"
        );
    }

    #[test]
    fn newly_opened_windows_append_and_closed_windows_leave_no_stale_positions() {
        let mut order = PreviewOrder::default();
        order.update(&[window(2, "browser", false), window(1, "browser", false)]);
        let current = [window(3, "browser", false), window(1, "browser", false)];
        order.update(&current);
        assert_eq!(order.windows_of(&current, "browser"), vec![1, 3]);
        let current = [
            window(2, "browser", false),
            window(3, "browser", false),
            window(1, "browser", false),
        ];
        order.update(&current);
        assert_eq!(order.windows_of(&current, "browser"), vec![1, 3, 2]);
    }

    #[test]
    fn app_groups_keep_their_order_when_other_apps_change() {
        let mut order = PreviewOrder::default();
        order.update(&[
            window(3, "editor", false),
            window(2, "browser", false),
            window(1, "browser", false),
        ]);
        let current = [
            window(4, "editor", false),
            window(2, "browser", false),
            window(1, "browser", false),
        ];
        order.update(&current);
        assert_eq!(order.windows_of(&current, "browser"), vec![1, 2]);
        assert_eq!(order.windows_of(&current, "editor"), vec![4]);
        order.update(&[]);
        assert!(order.0.is_empty());
    }

    #[test]
    #[ignore = "Offscreen owned HWNDs only; no user input, focus or settings changes"]
    fn hovering_opens_previews_as_the_setting_says() -> anyhow::Result<()> {
        use crate::app::{
            Entry, Role,
            visibility::tests::{Fixture, queue},
        };
        use muelle_config::WindowPreviews::{Always, Multiple, Never};
        use muelle_core::layout::ItemKind;
        let _queue = queue()?;
        let mut fixture = Fixture::new()?;
        let app = &mut fixture.app;
        app.windows = vec![
            window(1, "editor", false),
            window(2, "browser", false),
            window(3, "browser", false),
        ];
        app.entries = ["editor", "browser"]
            .map(|id| Entry {
                kind: ItemKind::Icon,
                id: Some(id.into()),
                role: Role::App,
                running: true,
                members: Vec::new(),
            })
            .to_vec();
        app.hovering = true;
        let mut opens = |previews, index| {
            app.config.window_previews = previews;
            app.hovered = Some(index);
            app.hover_target().is_some()
        };
        assert!(opens(Always, 0) && opens(Always, 1));
        assert!(!opens(Multiple, 0), "one window: nothing to choose");
        assert!(opens(Multiple, 1));
        assert!(!opens(Never, 0) && !opens(Never, 1));
        // A click on an app with several windows still offers them.
        assert!(app.preview_target().is_some_and(|(id, _)| id == "browser"));
        Ok(())
    }

    #[test]
    #[ignore = "Offscreen owned HWNDs and DWM only; no user input, focus or settings changes"]
    fn crossing_a_neighbor_icon_does_not_destroy_the_open_window_picker() -> anyhow::Result<()> {
        use crate::{
            app::{
                Entry, Role,
                visibility::tests::{Fixture, queue},
            },
            multi_window_view::{Anchor, MultiWindowView},
            scene::Theme,
        };
        use muelle_core::{frame::DockEdge, layout::ItemKind};
        use windows::Win32::Foundation::RECT;
        let _queue = queue()?;
        let mut fixture = Fixture::new()?;
        let app = &mut fixture.app;
        app.windows = vec![
            window(app.visual.0 as isize, "putty", false),
            window(app.input.0 as isize, "editor", false),
        ];
        app.entries = ["putty", "editor"]
            .map(|id| Entry {
                kind: ItemKind::Icon,
                id: Some(id.into()),
                role: Role::App,
                running: true,
                members: Vec::new(),
            })
            .to_vec();
        app.preview = Some(MultiWindowView::show(
            &app.gfx,
            "putty".into(),
            vec![app.visual.0 as isize],
            &Anchor {
                icon: RECT {
                    left: -32000,
                    top: -31000,
                    right: -31940,
                    bottom: -30940,
                },
                screen: RECT {
                    left: -33000,
                    top: -33000,
                    right: -30000,
                    bottom: -30000,
                },
                edge: DockEdge::Bottom,
            },
            1.0,
            Theme::new(crate::appearance::current()),
        )?);
        // Each app here has one window; the default opens previews for several.
        app.config.window_previews = muelle_config::WindowPreviews::Always;
        app.hovering = true;
        app.hovered = Some(1);
        app.aim_preview();
        assert_eq!(
            app.preview.as_ref().map(|view| view.app_id.as_str()),
            Some("putty"),
            "a neighboring icon must dwell before replacing the picker"
        );
        assert_eq!(app.preview_candidate.as_deref(), Some("editor"));
        app.hovered = Some(0);
        app.aim_preview();
        assert!(
            app.preview_candidate.is_none(),
            "returning to the source cancels replacement"
        );
        app.hovered = Some(1);
        app.aim_preview();
        app.on_mouse_leave()?;
        assert!(
            app.preview.is_some(),
            "leaving the dock hands the picker to its own dismissal logic"
        );
        assert!(
            app.preview_candidate.is_none(),
            "leaving cancels the neighboring icon's dwell"
        );
        // A click closes the previews; the pointer still on the icon must not
        // open them again, but does after a visit elsewhere.
        let picker = app.preview.take();
        app.hovering = true;
        app.hovered = Some(1);
        app.quiet_preview("editor");
        app.aim_preview();
        assert!(app.preview_candidate.is_none(), "just clicked");
        app.hovered = Some(0);
        app.aim_preview();
        assert_eq!(app.preview_candidate.as_deref(), Some("putty"));
        app.hovered = Some(1);
        app.aim_preview();
        assert_eq!(app.preview_candidate.as_deref(), Some("editor"));
        app.quiet_preview("editor");
        app.on_mouse_leave()?;
        app.hovering = true;
        app.aim_preview();
        assert_eq!(app.preview_candidate.as_deref(), Some("editor"));
        app.cancel_preview_dwell();
        app.hovering = false;
        app.preview = picker;
        // Reuse the same open picker as sessions appear/disappear. The old
        // implementation closed it even though the app's icon did not move.
        app.preview_order.update(&app.windows);
        app.sync_preview()?;
        assert!(app.preview.is_some());
        app.windows[1].app_id = "putty".into();
        app.sync_preview()?;
        assert!(
            app.preview
                .as_ref()
                .is_some_and(|view| view.matches(&[app.visual.0 as isize, app.input.0 as isize]))
        );
        app.windows.remove(0);
        app.preview_order.update(&app.windows);
        app.sync_preview()?;
        assert!(
            app.preview
                .as_ref()
                .is_some_and(|view| view.matches(&[app.input.0 as isize]))
        );
        // A minimized-window tile addresses an HWND, not an app identifier.
        app.preview
            .as_mut()
            .ok_or_else(|| anyhow::anyhow!("picker unexpectedly closed"))?
            .app_id = crate::app::window_id(app.input.0 as isize);
        app.sync_preview()?;
        assert!(app.preview.is_some());
        app.windows.clear();
        app.sync_preview()?;
        assert!(
            app.preview.is_none(),
            "the last closed session dismisses the picker"
        );
        app.close_preview();
        Ok(())
    }
}
