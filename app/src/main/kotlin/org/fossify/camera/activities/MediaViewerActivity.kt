package org.fossify.camera.activities

import android.app.RecoverableSecurityException
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.provider.MediaStore
import android.view.View
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AlertDialog
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.core.view.updatePadding
import androidx.viewpager2.widget.ViewPager2
import org.fossify.camera.R
import org.fossify.camera.databinding.ActivityMediaViewerBinding
import org.fossify.camera.extensions.config
import org.fossify.camera.helpers.GalleryItem
import org.fossify.camera.helpers.GalleryRepository
import org.fossify.camera.ui.ViewerAdapter
import org.fossify.commons.extensions.*
import org.fossify.commons.helpers.ensureBackgroundThread

/** Full screen viewer: swipe between photos and videos, share and delete. */
class MediaViewerActivity : SimpleActivity() {
    companion object {
        const val EXTRA_URI = "extra_uri"
    }

    private val binding by viewBinding(ActivityMediaViewerBinding::inflate)
    private val items = ArrayList<GalleryItem>()
    private lateinit var adapter: ViewerAdapter
    private var barsVisible = true
    private var pendingDelete: GalleryItem? = null

    private val deleteLauncher =
        registerForActivityResult(ActivityResultContracts.StartIntentSenderForResult()) { result ->
            val item = pendingDelete
            pendingDelete = null
            if (item != null && result.resultCode == RESULT_OK) {
                finishDelete(item)
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(binding.root)
        WindowInsetsControllerCompat(window, window.decorView).isAppearanceLightStatusBars = false
        applyInsets()

        adapter = ViewerAdapter(items) { toggleBars() }
        binding.viewerPager.adapter = adapter
        binding.viewerPager.registerOnPageChangeCallback(object : ViewPager2.OnPageChangeCallback() {
            override fun onPageSelected(position: Int) = updateCounter()
        })

        binding.viewerBack.setOnClickListener { finish() }
        binding.viewerShare.setOnClickListener { shareCurrent() }
        binding.viewerDelete.setOnClickListener { confirmDelete() }
        loadItems(intent.getStringExtra(EXTRA_URI))
    }

    private fun applyInsets() {
        ViewCompat.setOnApplyWindowInsetsListener(binding.viewerRoot) { _, windowInsets ->
            val bars = windowInsets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            binding.viewerTopBar.updatePadding(top = bars.top, left = bars.left, right = bars.right)
            binding.viewerBottomBar.updatePadding(bottom = bars.bottom, left = bars.left, right = bars.right)
            windowInsets
        }
    }

    private fun loadItems(startUri: String?) {
        val showAll = config.galleryShowAll
        ensureBackgroundThread {
            val loaded = try {
                GalleryRepository.load(this, showAll)
            } catch (e: SecurityException) {
                emptyList()
            }

            runOnUiThread {
                if (isDestroyed) {
                    return@runOnUiThread
                }

                if (loaded.isEmpty()) {
                    finish()
                    return@runOnUiThread
                }

                items.addAll(loaded)
                adapter.notifyDataSetChanged()
                val start = items.indexOfFirst { it.uri.toString() == startUri }.coerceAtLeast(0)
                binding.viewerPager.setCurrentItem(start, false)
                updateCounter()
            }
        }
    }

    private fun currentItem(): GalleryItem? = items.getOrNull(binding.viewerPager.currentItem)

    private fun updateCounter() {
        binding.viewerCounter.text =
            getString(R.string.viewer_counter, binding.viewerPager.currentItem + 1, items.size)
    }

    private fun toggleBars() {
        barsVisible = !barsVisible
        val visibility = if (barsVisible) View.VISIBLE else View.GONE
        binding.viewerTopBar.visibility = visibility
        binding.viewerBottomBar.visibility = visibility
    }

    private fun shareCurrent() {
        val item = currentItem() ?: return
        val mime = contentResolver.getType(item.uri) ?: if (item.isVideo) "video/*" else "image/*"
        val send = Intent(Intent.ACTION_SEND).apply {
            type = mime
            putExtra(Intent.EXTRA_STREAM, item.uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        startActivity(Intent.createChooser(send, getString(R.string.share)))
    }

    private fun confirmDelete() {
        val item = currentItem() ?: return
        AlertDialog.Builder(this)
            .setMessage(R.string.delete_media_confirm)
            .setPositiveButton(R.string.delete) { _, _ -> delete(item) }
            .setNegativeButton(R.string.cancel_action, null)
            .show()
    }

    private fun delete(item: GalleryItem) {
        try {
            if (contentResolver.delete(item.uri, null, null) > 0) {
                removeItem(item)
            } else {
                toast(R.string.delete_failed)
            }
        } catch (e: SecurityException) {
            requestDeleteAccess(item, e)
        }
    }

    /** Media that this app doesn't own can only be deleted after the user agrees in a system dialog. */
    private fun requestDeleteAccess(item: GalleryItem, error: SecurityException) {
        val sender = when {
            Build.VERSION.SDK_INT >= Build.VERSION_CODES.R ->
                MediaStore.createDeleteRequest(contentResolver, listOf(item.uri)).intentSender

            error is RecoverableSecurityException -> error.userAction.actionIntent.intentSender
            else -> null
        }

        if (sender == null) {
            toast(R.string.delete_failed)
            return
        }

        pendingDelete = item
        deleteLauncher.launch(IntentSenderRequest.Builder(sender).build())
    }

    private fun finishDelete(item: GalleryItem) {
        // Android 11+ deletes the file as part of the system dialog, Android 10 only grants access.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            removeItem(item)
        } else {
            delete(item)
        }
    }

    private fun removeItem(item: GalleryItem) {
        val index = items.indexOf(item)
        if (index < 0) {
            return
        }

        items.removeAt(index)
        adapter.notifyItemRemoved(index)
        if (items.isEmpty()) {
            finish()
        } else {
            updateCounter()
        }
    }
}
