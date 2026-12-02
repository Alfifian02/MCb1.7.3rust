package org.fossify.camera.helpers

import android.graphics.Bitmap
import android.os.Handler
import android.os.Looper
import android.view.PixelCopy
import android.view.SurfaceView
import android.view.TextureView
import android.view.View
import android.view.ViewGroup
import androidx.camera.view.PreviewView
import org.fossify.commons.helpers.ensureBackgroundThread

/**
 * Looks at the live preview a couple of times per second and reports its luminance histogram.
 * Reading the preview avoids a third camera stream, which many phones can't combine with 4K video.
 *
 * The preview surface is copied straight into a tiny bitmap (the system scales while copying), so
 * there is no full screen bitmap to allocate and nothing heavy happens on the main thread.
 * [PreviewView.getBitmap] is only the fallback if the surface can't be found.
 */
class HistogramSampler(
    private val previewView: PreviewView,
    private val onHistogram: (FloatArray) -> Unit,
) {
    private companion object {
        private const val SAMPLE_INTERVAL_MS = 500L
        private const val SAMPLE_SIZE = 64
    }

    private val handler = Handler(Looper.getMainLooper())
    private val pixels = IntArray(SAMPLE_SIZE * SAMPLE_SIZE)
    private var scratch: Bitmap? = null
    private var running = false

    @Volatile
    private var inFlight = false

    private val tick = object : Runnable {
        override fun run() {
            if (running) {
                sample()
                handler.postDelayed(this, SAMPLE_INTERVAL_MS)
            }
        }
    }

    fun start() {
        if (!running) {
            running = true
            inFlight = false
            handler.post(tick)
        }
    }

    fun stop() {
        running = false
        handler.removeCallbacks(tick)
    }

    private fun sample() {
        if (inFlight) {
            return
        }

        when (val source = findSource(previewView)) {
            is SurfaceView -> sampleSurface(source)
            is TextureView -> sampleTexture(source)
            else -> sampleFullBitmap()
        }
    }

    private fun findSource(view: View): View? {
        if (view is SurfaceView || view is TextureView) {
            return view
        }

        if (view is ViewGroup) {
            for (index in 0 until view.childCount) {
                findSource(view.getChildAt(index))?.let { return it }
            }
        }

        return null
    }

    private fun sampleSurface(surfaceView: SurfaceView) {
        if (!surfaceView.holder.surface.isValid || surfaceView.width == 0 || surfaceView.height == 0) {
            return
        }

        val target = scratch ?: Bitmap.createBitmap(SAMPLE_SIZE, SAMPLE_SIZE, Bitmap.Config.ARGB_8888)
            .also { scratch = it }
        inFlight = true
        try {
            PixelCopy.request(surfaceView, target, { result ->
                if (result == PixelCopy.SUCCESS) {
                    report(target)
                } else {
                    inFlight = false
                }
            }, handler)
        } catch (e: IllegalArgumentException) {
            // The surface went away between the check and the request.
            inFlight = false
        }
    }

    private fun sampleTexture(textureView: TextureView) {
        if (!textureView.isAvailable) {
            return
        }

        val small = textureView.getBitmap(SAMPLE_SIZE, SAMPLE_SIZE) ?: return
        report(small)
        small.recycle()
    }

    /** Old behavior, used when the preview surface can't be located. */
    private fun sampleFullBitmap() {
        val bitmap = previewView.bitmap ?: return
        inFlight = true
        ensureBackgroundThread {
            val values = try {
                val small = Bitmap.createScaledBitmap(bitmap, SAMPLE_SIZE, SAMPLE_SIZE, true)
                val sampled = IntArray(SAMPLE_SIZE * SAMPLE_SIZE)
                small.getPixels(sampled, 0, SAMPLE_SIZE, 0, 0, SAMPLE_SIZE, SAMPLE_SIZE)
                if (small !== bitmap) {
                    small.recycle()
                }

                HistogramCalculator.normalize(HistogramCalculator.fromArgb(sampled))
            } catch (e: IllegalArgumentException) {
                null
            } finally {
                bitmap.recycle()
            }

            handler.post {
                inFlight = false
                if (running && values != null) {
                    onHistogram(values)
                }
            }
        }
    }

    /** Always called on the main thread. 4096 pixels are cheap enough to count right there. */
    private fun report(bitmap: Bitmap) {
        bitmap.getPixels(pixels, 0, SAMPLE_SIZE, 0, 0, SAMPLE_SIZE, SAMPLE_SIZE)
        val values = HistogramCalculator.normalize(HistogramCalculator.fromArgb(pixels))
        inFlight = false
        if (running) {
            onHistogram(values)
        }
    }
}
