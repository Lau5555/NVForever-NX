//! nvforever switch: NVForever's own renderer on deko3d, without bevy_render or wgpu.
//!
//! Block 2: open deko3d and a swapchain on libnx's default window, then clear and present once a
//! frame. Only on Horizon; elsewhere [`Presenter::open`] says so.

/// deko3d's device, queue and swapchain (native/present.c).
pub struct Presenter {
    #[cfg(target_os = "horizon")]
    ptr: *mut core::ffi::c_void,
    pub width: u32,
    pub height: u32,
}

#[cfg(target_os = "horizon")]
extern "C" {
    fn nvs_open(width: *mut u32, height: *mut u32, step: *mut i32) -> *mut core::ffi::c_void;
    fn nvs_frame(ptr: *mut core::ffi::c_void, r: f32, g: f32, b: f32) -> i32;
    fn nvs_close(ptr: *mut core::ffi::c_void);
}

impl Presenter {
    /// Opens deko3d. On failure, says which step failed.
    #[cfg(target_os = "horizon")]
    pub fn open() -> Result<Presenter, String> {
        const STEPS: [&str; 5] = ["the device", "the queue", "the command buffer", "the swapchain images", "the swapchain"];
        let (mut width, mut height, mut step) = (0u32, 0u32, 0i32);
        // SAFETY: nvs_open only writes the three out-parameters and returns its own allocation.
        let ptr = unsafe { nvs_open(&mut width, &mut height, &mut step) };
        if ptr.is_null() {
            let failed = STEPS.get(step.max(0) as usize).copied().unwrap_or("an unknown step");
            return Err(format!("deko3d did not give {failed}"));
        }
        Ok(Presenter { ptr, width, height })
    }

    #[cfg(not(target_os = "horizon"))]
    pub fn open() -> Result<Presenter, String> {
        Err("deko3d exists only on the Switch".into())
    }

    /// Clears the next image to (r, g, b) and presents it. The image slot, or None.
    pub fn frame(&mut self, r: f32, g: f32, b: f32) -> Option<u32> {
        #[cfg(target_os = "horizon")]
        {
            // SAFETY: `ptr` came from nvs_open and is freed only in Drop.
            let slot = unsafe { nvs_frame(self.ptr, r, g, b) };
            (slot >= 0).then_some(slot as u32)
        }
        #[cfg(not(target_os = "horizon"))]
        {
            let _ = (r, g, b);
            None
        }
    }
}

// SAFETY: the device, queue and swapchain are only reached through `&mut self` (or Drop), so
// never from two threads at once; deko3d allows a device to be used from any one thread at a time.
#[cfg(target_os = "horizon")]
unsafe impl Send for Presenter {}
#[cfg(target_os = "horizon")]
unsafe impl Sync for Presenter {}

impl Drop for Presenter {
    fn drop(&mut self) {
        // SAFETY: `ptr` came from nvs_open; nvs_close waits for the queue and frees everything.
        #[cfg(target_os = "horizon")]
        unsafe {
            nvs_close(self.ptr)
        };
    }
}
