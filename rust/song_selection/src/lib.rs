#![deny(unsafe_op_in_unsafe_fn)]

use std::collections::HashSet;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr;
use std::slice;

const ABI_VERSION: u32 = 1;
const OK: u32 = 0;
const INVALID_ARGUMENT: u32 = 1;
const INVALID_UTF8: u32 = 2;
const DUPLICATE_CHART_ID: u32 = 3;
const INDEX_OUT_OF_RANGE: u32 = 4;
const BUFFER_TOO_SMALL: u32 = 5;
const LENGTH_OVERFLOW: u32 = 6;
const PANIC: u32 = 255;

const MODE_OTHER: u32 = 6;
const TEXT_PATH: u32 = 1;
const TEXT_TITLE: u32 = 2;
const TEXT_SUBTITLE: u32 = 3;
const TEXT_ARTIST: u32 = 4;
const TEXT_PLAY_LEVEL: u32 = 5;
const TEXT_DIRECTORY: u32 = 6;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct BmsSongSelectionUtf8Slice {
    pub data: *const u8,
    pub length_bytes: u32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct BmsSongChartSummaryInput {
    pub chart_id: u64,
    pub path: BmsSongSelectionUtf8Slice,
    pub title: BmsSongSelectionUtf8Slice,
    pub subtitle: BmsSongSelectionUtf8Slice,
    pub artist: BmsSongSelectionUtf8Slice,
    pub play_level: BmsSongSelectionUtf8Slice,
    pub directory: BmsSongSelectionUtf8Slice,
    pub mode: u32,
    pub playable: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct BmsSongChartSummaryInfo {
    pub chart_id: u64,
    pub mode: u32,
    pub playable: u32,
}

struct ChartSummary {
    chart_id: u64,
    path: String,
    title: String,
    subtitle: String,
    artist: String,
    play_level: String,
    directory: String,
    mode: u32,
    playable: u32,
}

/// Opaque to C++; all owned strings are copied into this Rust allocation.
pub struct BmsSongSelectionSnapshot {
    generation: u64,
    charts: Vec<ChartSummary>,
}

fn guarded(operation: impl FnOnce() -> u32) -> u32 {
    catch_unwind(AssertUnwindSafe(operation)).unwrap_or(PANIC)
}

fn copy_utf8(input: BmsSongSelectionUtf8Slice) -> Result<String, u32> {
    if input.length_bytes == 0 {
        return Ok(String::new());
    }
    if input.data.is_null() {
        return Err(INVALID_ARGUMENT);
    }

    // The C ABI contract requires this non-null pointer to reference
    // length_bytes readable bytes for the duration of this call.
    let bytes = unsafe { slice::from_raw_parts(input.data, input.length_bytes as usize) };
    let value = std::str::from_utf8(bytes).map_err(|_| INVALID_UTF8)?;
    Ok(value.to_owned())
}

unsafe fn create_snapshot(
    generation: u64,
    charts: *const BmsSongChartSummaryInput,
    chart_count: u32,
    out_snapshot: *mut *mut BmsSongSelectionSnapshot,
) -> u32 {
    if generation == 0 || out_snapshot.is_null() {
        return INVALID_ARGUMENT;
    }

    let entries = if chart_count == 0 {
        &[]
    } else {
        if charts.is_null() {
            return INVALID_ARGUMENT;
        }
        // The caller must provide chart_count readable, properly aligned entries.
        unsafe { slice::from_raw_parts(charts, chart_count as usize) }
    };

    let mut seen_ids = HashSet::with_capacity(entries.len());
    let mut copied_charts = Vec::with_capacity(entries.len());
    for entry in entries {
        if entry.chart_id == 0 || entry.mode > MODE_OTHER || entry.playable > 1 {
            return INVALID_ARGUMENT;
        }
        if !seen_ids.insert(entry.chart_id) {
            return DUPLICATE_CHART_ID;
        }

        let path = match copy_utf8(entry.path) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let title = match copy_utf8(entry.title) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let subtitle = match copy_utf8(entry.subtitle) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let artist = match copy_utf8(entry.artist) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let play_level = match copy_utf8(entry.play_level) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let directory = match copy_utf8(entry.directory) {
            Ok(value) => value,
            Err(status) => return status,
        };

        copied_charts.push(ChartSummary {
            chart_id: entry.chart_id,
            path,
            title,
            subtitle,
            artist,
            play_level,
            directory,
            mode: entry.mode,
            playable: entry.playable,
        });
    }

    let snapshot = Box::new(BmsSongSelectionSnapshot {
        generation,
        charts: copied_charts,
    });
    unsafe { out_snapshot.write(Box::into_raw(snapshot)) };
    OK
}

fn chart_at(snapshot: &BmsSongSelectionSnapshot, chart_index: u32) -> Result<&ChartSummary, u32> {
    snapshot
        .charts
        .get(chart_index as usize)
        .ok_or(INDEX_OUT_OF_RANGE)
}

fn text_field(chart: &ChartSummary, field: u32) -> Result<&str, u32> {
    match field {
        TEXT_PATH => Ok(&chart.path),
        TEXT_TITLE => Ok(&chart.title),
        TEXT_SUBTITLE => Ok(&chart.subtitle),
        TEXT_ARTIST => Ok(&chart.artist),
        TEXT_PLAY_LEVEL => Ok(&chart.play_level),
        TEXT_DIRECTORY => Ok(&chart.directory),
        _ => Err(INVALID_ARGUMENT),
    }
}

/// Public C ABI contract version. Incompatible contract changes must increment it.
#[unsafe(no_mangle)]
pub extern "C" fn bms_song_selection_abi_version() -> u32 {
    ABI_VERSION
}

/// Phase-one build probe; the snapshot API is the public phase-two contract.
#[unsafe(no_mangle)]
pub extern "C" fn bms_song_selection_probe(value: u32) -> u32 {
    value.wrapping_mul(31).wrapping_add(7)
}

/// # Safety
/// Output storage and, when non-empty, all input arrays/slices must be valid
/// according to the documented C ABI pointer and lifetime contract.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn bms_song_selection_snapshot_create(
    generation: u64,
    charts: *const BmsSongChartSummaryInput,
    chart_count: u32,
    out_snapshot: *mut *mut BmsSongSelectionSnapshot,
) -> u32 {
    if out_snapshot.is_null() {
        return INVALID_ARGUMENT;
    }
    unsafe { out_snapshot.write(ptr::null_mut()) };
    guarded(|| unsafe { create_snapshot(generation, charts, chart_count, out_snapshot) })
}

/// # Safety
/// A non-null snapshot must be a live handle returned by `snapshot_create`
/// and must not be used or destroyed concurrently.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn bms_song_selection_snapshot_destroy(
    snapshot: *mut BmsSongSelectionSnapshot,
) {
    if snapshot.is_null() {
        return;
    }
    let _ = catch_unwind(AssertUnwindSafe(|| {
        // The caller must pass a live handle created by this library exactly once.
        drop(unsafe { Box::from_raw(snapshot) });
    }));
}

/// # Safety
/// The handle must be live; both output pointers must reference writable storage.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn bms_song_selection_snapshot_get_metadata(
    snapshot: *const BmsSongSelectionSnapshot,
    out_generation: *mut u64,
    out_chart_count: *mut u32,
) -> u32 {
    if snapshot.is_null() || out_generation.is_null() || out_chart_count.is_null() {
        return INVALID_ARGUMENT;
    }
    guarded(|| {
        let snapshot = unsafe { &*snapshot };
        let count = match u32::try_from(snapshot.charts.len()) {
            Ok(value) => value,
            Err(_) => return LENGTH_OVERFLOW,
        };
        unsafe {
            out_generation.write(snapshot.generation);
            out_chart_count.write(count);
        }
        OK
    })
}

/// # Safety
/// The handle must be live and `out_info` must reference writable storage.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn bms_song_selection_snapshot_get_chart(
    snapshot: *const BmsSongSelectionSnapshot,
    chart_index: u32,
    out_info: *mut BmsSongChartSummaryInfo,
) -> u32 {
    if snapshot.is_null() || out_info.is_null() {
        return INVALID_ARGUMENT;
    }
    guarded(|| {
        let snapshot = unsafe { &*snapshot };
        let chart = match chart_at(snapshot, chart_index) {
            Ok(value) => value,
            Err(status) => return status,
        };
        unsafe {
            out_info.write(BmsSongChartSummaryInfo {
                chart_id: chart.chart_id,
                mode: chart.mode,
                playable: chart.playable,
            })
        };
        OK
    })
}

/// # Safety
/// The handle must be live, output_required must be writable, and a non-null
/// output buffer must reference output_capacity_bytes writable bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn bms_song_selection_snapshot_copy_text(
    snapshot: *const BmsSongSelectionSnapshot,
    chart_index: u32,
    field: u32,
    output: *mut u8,
    output_capacity_bytes: u32,
    out_required_bytes: *mut u32,
) -> u32 {
    if out_required_bytes.is_null() || (output_capacity_bytes > 0 && output.is_null()) {
        return INVALID_ARGUMENT;
    }
    unsafe { out_required_bytes.write(0) };
    if snapshot.is_null() {
        return INVALID_ARGUMENT;
    }

    guarded(|| {
        let snapshot = unsafe { &*snapshot };
        let chart = match chart_at(snapshot, chart_index) {
            Ok(value) => value,
            Err(status) => return status,
        };
        let value = match text_field(chart, field) {
            Ok(value) => value.as_bytes(),
            Err(status) => return status,
        };
        let required = match u32::try_from(value.len()) {
            Ok(value) => value,
            Err(_) => return LENGTH_OVERFLOW,
        };
        unsafe { out_required_bytes.write(required) };
        if output_capacity_bytes < required {
            return BUFFER_TOO_SMALL;
        }
        if required > 0 {
            // The caller guarantees that the output buffer is writable for its capacity.
            unsafe { ptr::copy_nonoverlapping(value.as_ptr(), output, required as usize) };
        }
        OK
    })
}

#[cfg(test)]
mod tests {
    use super::{bms_song_selection_abi_version, bms_song_selection_probe};
    use std::mem::{align_of, size_of};

    #[test]
    fn exports_have_stable_probe_results() {
        assert_eq!(bms_song_selection_abi_version(), 1);
        assert_eq!(bms_song_selection_probe(0), 7);
        assert_eq!(bms_song_selection_probe(12), 379);
        assert_eq!(bms_song_selection_probe(u32::MAX), u32::MAX - 23);
        assert_eq!(size_of::<super::BmsSongSelectionUtf8Slice>(), 16);
        assert_eq!(size_of::<super::BmsSongChartSummaryInput>(), 112);
        assert_eq!(size_of::<super::BmsSongChartSummaryInfo>(), 16);
        assert_eq!(align_of::<super::BmsSongSelectionUtf8Slice>(), 8);
        assert_eq!(align_of::<super::BmsSongChartSummaryInput>(), 8);
        assert_eq!(align_of::<super::BmsSongChartSummaryInfo>(), 8);
    }
}
