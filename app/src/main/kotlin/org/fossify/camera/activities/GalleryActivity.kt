package org.fossify.camera.activities

import android.content.Intent
import android.os.Bundle
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.updatePadding
import androidx.recyclerview.widget.GridLayoutManager
import org.fossify.camera.R
import org.fossify.camera.databinding.ActivityGalleryBinding
import org.fossify.camera.extensions.config
import org.fossify.camera.helpers.GalleryItem
import org.fossify.camera.helpers.GalleryRepository
import org.fossify.camera.ui.GalleryAdapter
import org.fossify.commons.extensions.*
import org.fossify.commons.helpers.ensureBackgroundThread

/** A simple built-in gallery, so the result of a shot can be checked without leaving the app. */
class GalleryActivity : SimpleActivity() {
    private companion object {
        private const val MIN_SPAN_COUNT = 3
        private const val TARGET_CELL_DP = 120
    }

    private val binding by viewBinding(ActivityGalleryBinding::inflate)
    private val adapter = GalleryAdapter { item -> openViewer(item) }
    private var loadGeneration = 0

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(binding.root)
        applyColors()
        applyInsets()

        val metrics = resources.displayMetrics
        val span = (metrics.widthPixels / (metrics.density * TARGET_CELL_DP)).toInt()
            .coerceAtLeast(MIN_SPAN_COUNT)
        binding.galleryList.apply {
            layoutManager = GridLayoutManager(this@GalleryActivity, span)
            adapter = this@GalleryActivity.adapter
            setHasFixedSize(true)
        }

        binding.galleryBack.setOnClickListener { finish() }
        binding.galleryFilter.setOnClickListener {
            config.galleryShowAll = !config.galleryShowAll
            updateFilterLabel()
            reload()
        }
        updateFilterLabel()
    }

    override fun onResume() {
        super.onResume()
        applyColors()
        reload()
    }

    private fun applyColors() {
        val textColor = getProperTextColor()
        binding.apply {
            galleryRoot.setBackgroundColor(getProperBackgroundColor())
            galleryTitle.setTextColor(textColor)
            galleryEmpty.setTextColor(textColor)
            galleryBack.setColorFilter(textColor)
            galleryFilter.setTextColor(getProperPrimaryColor())
        }
    }

    private fun applyInsets() {
        ViewCompat.setOnApplyWindowInsetsListener(binding.galleryRoot) { _, windowInsets ->
            val bars = windowInsets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            binding.galleryHeader.updatePadding(top = bars.top, left = bars.left, right = bars.right)
            binding.galleryList.updatePadding(left = bars.left, right = bars.right, bottom = bars.bottom)
            windowInsets
        }
    }

    private fun updateFilterLabel() {
        binding.galleryFilter.setText(
            if (config.galleryShowAll) R.string.gallery_filter_all else R.string.gallery_filter_mine
        )
    }

    private fun reload() {
        val generation = ++loadGeneration
        val showAll = config.galleryShowAll
        ensureBackgroundThread {
            val items = try {
                GalleryRepository.load(this, showAll)
            } catch (e: SecurityException) {
                // Media permission was revoked or only partially granted.
                emptyList()
            }

            runOnUiThread {
                if (isDestroyed || generation != loadGeneration) {
                    return@runOnUiThread
                }

                show(items)
            }
        }
    }

    private fun show(items: List<GalleryItem>) {
        adapter.submitList(items)
        binding.galleryEmpty.beVisibleIf(items.isEmpty())
    }

    private fun openViewer(item: GalleryItem) {
        Intent(this, MediaViewerActivity::class.java).apply {
            putExtra(MediaViewerActivity.EXTRA_URI, item.uri.toString())
            startActivity(this)
        }
    }
}
