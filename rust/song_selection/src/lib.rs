#![deny(unsafe_op_in_unsafe_fn)]

/// ABI smoke-test version. The Rust selection model is introduced in a later phase.
#[unsafe(no_mangle)]
pub extern "C" fn bms_song_selection_abi_version() -> u32 {
    1
}

/// Small by-value call used to verify the C++/Rust static-library boundary.
#[unsafe(no_mangle)]
pub extern "C" fn bms_song_selection_probe(value: u32) -> u32 {
    value.wrapping_mul(31).wrapping_add(7)
}

#[cfg(test)]
mod tests {
    use super::{bms_song_selection_abi_version, bms_song_selection_probe};

    #[test]
    fn exports_have_stable_probe_results() {
        assert_eq!(bms_song_selection_abi_version(), 1);
        assert_eq!(bms_song_selection_probe(0), 7);
        assert_eq!(bms_song_selection_probe(12), 379);
        assert_eq!(bms_song_selection_probe(u32::MAX), u32::MAX - 23);
    }
}
