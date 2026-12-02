package org.fossify.camera.ui

import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.MediaController
import androidx.recyclerview.widget.RecyclerView
import com.bumptech.glide.Glide
import org.fossify.camera.databinding.ItemViewerPageBinding
import org.fossify.camera.helpers.GalleryItem

/** One full screen page per photo or video. Videos play in place after a tap on play. */
class ViewerAdapter(
    private val items: List<GalleryItem>,
    private val onTap: () -> Unit,
) : RecyclerView.Adapter<ViewerAdapter.Page>() {

    init {
        setHasStableIds(true)
    }

    class Page(val binding: ItemViewerPageBinding) : RecyclerView.ViewHolder(binding.root) {
        fun reset() {
            binding.pageVideo.stopPlayback()
            binding.pageVideo.visibility = View.GONE
            binding.pageImage.visibility = View.VISIBLE
        }
    }

    override fun getItemCount() = items.size

    override fun getItemId(position: Int) = items[position].id

    override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): Page {
        val binding = ItemViewerPageBinding.inflate(LayoutInflater.from(parent.context), parent, false)
        return Page(binding)
    }

    override fun onBindViewHolder(holder: Page, position: Int) {
        val item = items[position]
        holder.reset()
        holder.binding.apply {
            Glide.with(pageImage).load(item.uri).fitCenter().into(pageImage)
            pageImage.setOnClickListener { onTap() }
            pagePlay.visibility = if (item.isVideo) View.VISIBLE else View.GONE
            pagePlay.setOnClickListener {
                pagePlay.visibility = View.GONE
                pageImage.visibility = View.GONE
                pageVideo.visibility = View.VISIBLE
                pageVideo.setMediaController(MediaController(root.context).also { it.setAnchorView(pageVideo) })
                pageVideo.setVideoURI(item.uri)
                pageVideo.setOnPreparedListener { it.start() }
                pageVideo.setOnCompletionListener {
                    pageVideo.visibility = View.GONE
                    pageImage.visibility = View.VISIBLE
                    pagePlay.visibility = View.VISIBLE
                }
            }
        }
    }

    override fun onViewDetachedFromWindow(holder: Page) {
        // Swiping to another page must stop the video.
        holder.reset()
        super.onViewDetachedFromWindow(holder)
    }

    override fun onViewRecycled(holder: Page) {
        Glide.with(holder.binding.pageImage).clear(holder.binding.pageImage)
        super.onViewRecycled(holder)
    }
}
