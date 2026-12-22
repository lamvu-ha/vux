//! The theme Settings chose for the dock, the menu bar and their menus and
//! panels. `Auto`, frosted and liquid glass follow Windows' light or dark mode;
//! explicit light/dark and the clear palette keep their chosen tone.
//! The menu bar takes the dock's theme unless it was given its own (#54).
//!
//! It is process state, like the Windows theme it replaces: everything that
//! draws reads `current()` when it builds, and a change rebuilds through the
//! same keys a Windows theme change does.

use std::sync::atomic::{AtomicBool, AtomicU8, Ordering};

use muelle_config::Appearance;
pub use muelle_config::{Glass, Look, Material, resolve};
use muelle_shell::system::{transparency_enabled, uses_light_theme};

static CHOICE: AtomicU8 = AtomicU8::new(Appearance::Auto as u8);
/// The menu bar's own theme, or `SAME` for the dock's.
static MENU_BAR_CHOICE: AtomicU8 = AtomicU8::new(SAME);
/// Stored for "the menu bar takes the dock's theme": no theme has this value.
const SAME: u8 = u8::MAX;

pub fn set(choice: Appearance) {
    CHOICE.store(choice as u8, Ordering::Relaxed);
}

/// The menu bar's own theme; `None` gives it the dock's.
pub fn set_menu_bar(choice: Option<Appearance>) {
    MENU_BAR_CHOICE.store(encode_menu_bar(choice), Ordering::Relaxed);
}

fn encode_menu_bar(choice: Option<Appearance>) -> u8 {
    choice.map_or(SAME, |choice| choice as u8)
}

fn decode_menu_bar(stored: u8) -> Option<Appearance> {
    (stored != SAME).then(|| decode(stored))
}

const CHOICES: [Appearance; 6] = [
    Appearance::Light,
    Appearance::Dark,
    Appearance::Frosted,
    Appearance::Clear,
    Appearance::LiquidGlass,
    Appearance::Auto,
];

fn decode(stored: u8) -> Appearance {
    CHOICES
        .into_iter()
        .find(|choice| *choice as u8 == stored)
        .unwrap_or_default()
}

fn look_of(choice: Appearance) -> Look {
    let system_light = matches!(
        choice,
        Appearance::Auto | Appearance::Frosted | Appearance::LiquidGlass
    ) && uses_light_theme();
    resolve(choice, system_light, transparency_enabled())
}

/// The dock itself: glass, as the theme asks.
#[must_use]
pub fn dock() -> Look {
    look_of(decode(CHOICE.load(Ordering::Relaxed)))
}

/// The dock's menus, previews and panels: its tone, on a flat and opaque
/// surface.
#[must_use]
pub fn current() -> Look {
    flat(dock())
}

fn flat(look: Look) -> Look {
    Look {
        glass: Glass::Solid,
        ..look
    }
}

/// Whether the wallpaper is bright where the menu bar lies over it.
static WALLPAPER_LIGHT: AtomicBool = AtomicBool::new(false);

/// Returns whether that changed.
pub fn set_wallpaper_light(light: bool) -> bool {
    WALLPAPER_LIGHT.swap(light, Ordering::Relaxed) != light
}

fn menu_bar_choice() -> Appearance {
    decode_menu_bar(MENU_BAR_CHOICE.load(Ordering::Relaxed))
        .unwrap_or_else(|| decode(CHOICE.load(Ordering::Relaxed)))
}

/// The look of the menu bar's menus and panels: its own theme, or the dock's.
#[must_use]
pub fn menu_bar() -> Look {
    popups_of(menu_bar_choice())
}

/// A clear bar has nothing of its own to be read on: what drops from it is
/// frosted, in the tone of Windows, as macOS does.
fn popups_of(choice: Appearance) -> Look {
    look_of(if choice == Appearance::Clear {
        Appearance::Frosted
    } else {
        choice
    })
}

/// The strip of the menu bar. The clear one shows the wallpaper and takes the
/// tone of its content from it, not from Windows' light or dark mode.
#[must_use]
pub fn menu_bar_strip() -> Look {
    strip_of(menu_bar_choice(), WALLPAPER_LIGHT.load(Ordering::Relaxed))
}

fn strip_of(choice: Appearance, wallpaper_light: bool) -> Look {
    let look = look_of(choice);
    if choice == Appearance::Clear {
        Look {
            light: wallpaper_light,
            ..look
        }
    } else {
        look
    }
}

/// Whether the dock's menus and labels are drawn light, with dark content.
#[must_use]
pub fn light() -> bool {
    current().light
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_docks_panels_are_flat_in_its_own_tone() {
        for choice in CHOICES {
            let dock = look_of(choice);
            let panels = flat(dock);
            assert_eq!(panels.glass, Glass::Solid);
            assert_eq!(
                (panels.material, panels.light),
                (dock.material, dock.light)
            );
        }
    }

    #[test]
    fn only_a_clear_bar_follows_the_wallpaper() {
        for choice in CHOICES {
            for wallpaper_light in [true, false] {
                let strip = strip_of(choice, wallpaper_light);
                if choice == Appearance::Clear {
                    assert_eq!(strip.light, wallpaper_light);
                    assert_eq!(popups_of(choice), look_of(Appearance::Frosted));
                } else {
                    assert_eq!(strip, look_of(choice));
                    assert_eq!(popups_of(choice), look_of(choice));
                }
            }
        }
    }

    #[test]
    fn explicit_palettes_remain_independent_of_windows() {
        for system_light in [true, false] {
            assert_eq!(
                resolve(Appearance::Auto, system_light, true).light,
                system_light
            );
            assert!(resolve(Appearance::Light, system_light, true).light);
            for dark in [Appearance::Dark, Appearance::Clear] {
                assert!(!resolve(dark, system_light, true).light);
            }
        }
    }

    #[test]
    fn only_auto_falls_back_to_solid_while_explicit_themes_stay_translucent() {
        for choice in CHOICES {
            for system_light in [true, false] {
                let original = resolve(choice, system_light, true);
                let without_backdrop = resolve(choice, system_light, false);
                assert_eq!(original.glass, Glass::Blurred);
                assert_eq!(without_backdrop.material, original.material);
                assert_eq!(without_backdrop.light, original.light);
                assert!(!without_backdrop.glass.has_backdrop());
                if choice == Appearance::Auto {
                    assert_eq!(without_backdrop.glass, Glass::Solid);
                    assert!(!without_backdrop.glass.is_translucent());
                } else {
                    assert_eq!(without_backdrop.glass, Glass::Translucent);
                    assert!(without_backdrop.glass.is_translucent());
                }
                assert_eq!(resolve(choice, system_light, true), original);
            }
        }
    }

    #[test]
    fn frosted_follows_windows_palette_and_keeps_translucency_without_backdrop() {
        for light in [false, true] {
            for host_backdrop in [false, true] {
                let look = resolve(Appearance::Frosted, light, host_backdrop);
                assert_eq!(look.material, Material::Frosted);
                assert_eq!(look.light, light);
                assert_eq!(
                    look.glass,
                    if host_backdrop {
                        Glass::Blurred
                    } else {
                        Glass::Translucent
                    }
                );
            }
        }
    }

    #[test]
    fn liquid_glass_follows_windows_palette_and_keeps_translucency_without_backdrop() {
        for light in [false, true] {
            for host_backdrop in [false, true] {
                assert_eq!(
                    resolve(Appearance::LiquidGlass, light, host_backdrop),
                    Look {
                        material: Material::LiquidGlass,
                        light,
                        glass: if host_backdrop {
                            Glass::Blurred
                        } else {
                            Glass::Translucent
                        },
                    }
                );
            }
        }
    }

    #[test]
    fn every_choice_decodes_as_itself() {
        for choice in CHOICES {
            assert_eq!(decode(choice as u8), choice);
        }
    }

    #[test]
    fn the_menu_bar_keeps_its_own_choice_or_none_for_the_docks() {
        assert_eq!(decode_menu_bar(encode_menu_bar(None)), None);
        for choice in CHOICES {
            assert_ne!(choice as u8, SAME);
            assert_eq!(decode_menu_bar(encode_menu_bar(Some(choice))), Some(choice));
        }
    }
}
