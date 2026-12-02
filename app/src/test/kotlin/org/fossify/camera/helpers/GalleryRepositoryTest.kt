package org.fossify.camera.helpers

import org.junit.Assert.assertEquals
import org.junit.Test

class GalleryRepositoryTest {
    @Test
    fun formatsShortDurations() {
        assertEquals("0:00", GalleryRepository.formatDuration(0L))
        assertEquals("0:09", GalleryRepository.formatDuration(9_400L))
    }

    @Test
    fun formatsMinutes() {
        assertEquals("1:05", GalleryRepository.formatDuration(65_000L))
        assertEquals("12:00", GalleryRepository.formatDuration(720_000L))
    }
}
