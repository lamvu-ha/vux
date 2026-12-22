//! The colour of the wallpaper where the menu bar lies over it. Read from the
//! picture itself: on screen the bar is already drawn on top.

use windows::{
    Win32::{
        Foundation::{GENERIC_READ, MAX_PATH},
        Graphics::{
            Gdi::{COLOR_BACKGROUND, GetSysColor},
            Imaging::{
                CLSID_WICImagingFactory, GUID_WICPixelFormat32bppBGR, IWICImagingFactory,
                WICBitmapDitherTypeNone, WICBitmapInterpolationModeFant,
                WICBitmapPaletteTypeCustom, WICDecodeMetadataCacheOnDemand, WICRect,
            },
        },
        System::Com::{CLSCTX_INPROC_SERVER, CoCreateInstance},
        UI::WindowsAndMessaging::{
            SPI_GETDESKWALLPAPER, SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS, SystemParametersInfoW,
        },
    },
    core::HSTRING,
};

/// The picture Windows shows as wallpaper; `None` with a plain colour.
fn path() -> Option<String> {
    let mut name = [0u16; MAX_PATH as usize];
    // SAFETY: The buffer is as long as the length passed with it.
    unsafe {
        SystemParametersInfoW(
            SPI_GETDESKWALLPAPER,
            name.len() as u32,
            Some(name.as_mut_ptr().cast()),
            SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0),
        )
    }
    .ok()?;
    let len = name.iter().position(|unit| *unit == 0)?;
    (len > 0).then(|| String::from_utf16_lossy(&name[..len]))
}

/// The average colour of the wallpaper under the top `strip` pixels of a
/// `width` x `height` display. Caller initializes COM; it reads the disk.
#[must_use]
pub fn top_color(width: u32, height: u32, strip: u32) -> [u8; 3] {
    path()
        .and_then(|path| picture_top(&path, width, height, strip))
        .unwrap_or_else(|| {
            // SAFETY: A plain query.
            let [r, g, b, _] = unsafe { GetSysColor(COLOR_BACKGROUND) }.to_le_bytes();
            [r, g, b]
        })
}

/// The part of a `picture` that fills `display` from its middle, as Windows
/// places it, under the display's top `strip` pixels: left, top, width, height.
fn under_strip(picture: (u32, u32), display: (u32, u32), strip: u32) -> Option<[i32; 4]> {
    if picture.0 == 0 || picture.1 == 0 || display.0 == 0 || display.1 == 0 {
        return None;
    }
    let (pw, ph) = (f64::from(picture.0), f64::from(picture.1));
    let (dw, dh) = (f64::from(display.0), f64::from(display.1));
    let scale = (dw / pw).max(dh / ph);
    let (width, height) = ((dw / scale).min(pw), (dh / scale).min(ph));
    let (left, top) = ((pw - width) / 2.0, (ph - height) / 2.0);
    let tall = (f64::from(strip) / scale).clamp(1.0, height.max(1.0));
    Some([left as i32, top as i32, width.max(1.0) as i32, tall as i32])
}

fn picture_top(path: &str, width: u32, height: u32, strip: u32) -> Option<[u8; 3]> {
    const COLUMNS: u32 = 64;
    const ROWS: u32 = 4;
    // SAFETY: All WIC objects live until the pixels are copied, into a buffer
    // of exactly the stride and height asked for.
    let pixels = unsafe {
        let factory: IWICImagingFactory =
            CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER).ok()?;
        let frame = factory
            .CreateDecoderFromFilename(
                &HSTRING::from(path),
                None,
                GENERIC_READ,
                WICDecodeMetadataCacheOnDemand,
            )
            .ok()?
            .GetFrame(0)
            .ok()?;
        let (mut w, mut h) = (0, 0);
        frame.GetSize(&mut w, &mut h).ok()?;
        let [x, y, w, h] = under_strip((w, h), (width, height), strip)?;
        let part = factory.CreateBitmapClipper().ok()?;
        part.Initialize(
            &frame,
            &WICRect {
                X: x,
                Y: y,
                Width: w,
                Height: h,
            },
        )
        .ok()?;
        let small = factory.CreateBitmapScaler().ok()?;
        small
            .Initialize(&part, COLUMNS, ROWS, WICBitmapInterpolationModeFant)
            .ok()?;
        let plain = factory.CreateFormatConverter().ok()?;
        plain
            .Initialize(
                &small,
                &GUID_WICPixelFormat32bppBGR,
                WICBitmapDitherTypeNone,
                None,
                0.0,
                WICBitmapPaletteTypeCustom,
            )
            .ok()?;
        let mut pixels = vec![0u8; (COLUMNS * ROWS * 4) as usize];
        plain
            .CopyPixels(std::ptr::null(), COLUMNS * 4, &mut pixels)
            .ok()?;
        pixels
    };
    let sum = pixels.chunks_exact(4).fold([0u32; 3], |sum, pixel| {
        [
            sum[0] + u32::from(pixel[2]),
            sum[1] + u32::from(pixel[1]),
            sum[2] + u32::from(pixel[0]),
        ]
    });
    Some(sum.map(|channel| (channel / (COLUMNS * ROWS)) as u8))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_strip_follows_how_windows_crops_the_picture() {
        // The same shape as the display: its own top rows, scaled.
        assert_eq!(
            under_strip((5120, 3200), (2560, 1600), 56),
            Some([0, 0, 5120, 112])
        );
        // A taller picture loses its top and bottom, a wider one its sides.
        assert_eq!(
            under_strip((2560, 2600), (2560, 1600), 56),
            Some([0, 500, 2560, 56])
        );
        assert_eq!(
            under_strip((4560, 1600), (2560, 1600), 56),
            Some([1000, 0, 2560, 56])
        );
        assert_eq!(under_strip((0, 10), (2560, 1600), 56), None);
        // A tiny one still gives a row.
        assert_eq!(under_strip((8, 5), (2560, 1600), 56), Some([0, 0, 8, 1]));
    }

    #[test]
    fn a_missing_picture_gives_nothing() {
        assert_eq!(picture_top("Z:\\none.png", 2560, 1600, 56), None);
    }
}
