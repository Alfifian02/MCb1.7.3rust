package org.fossify.camera.ui

import android.view.LayoutInflater
import android.view.ViewGroup
import androidx.recyclerview.widget.DiffUtil
import androidx.recyclerview.widget.ListAdapter
import androidx.recyclerview.widget.RecyclerView
import com.bumptech.glide.Glide
import org.fossify.camera.databinding.ItemGalleryMediaBinding
import org.fossify.camera.helpers.GalleryItem
import org.fossify.camera.helpers.GalleryRepository

class GalleryAdapter(
    private val onClick: (GalleryItem) -> Unit,
) : ListAdapter<GalleryItem, GalleryAdapter.Holder>(DiffCallback) {

    init {
        setHasStableIds(true)
    }

    class Holder(val binding: ItemGalleryMediaBinding) : RecyclerView.ViewHolder(binding.root)

    private object DiffCallback : DiffUtil.ItemCallback<GalleryItem>() {
        override fun areItemsTheSame(oldItem: GalleryItem, newItem: GalleryItem) =
            oldItem.uri == newItem.uri

        override fun areContentsTheSame(oldItem: GalleryItem, newItem: GalleryItem) =
            oldItem == newItem
    }

    override fun getItemId(position: Int) = getItem(position).id

    override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): Holder {
        val binding = ItemGalleryMediaBinding.inflate(LayoutInflater.from(parent.context), parent, false)
        return Holder(binding)
    }

    override fun onBindViewHolder(holder: Holder, position: Int) {
        val item = getItem(position)
        holder.binding.apply {
            Glide.with(galleryThumb).load(item.uri).centerCrop().into(galleryThumb)
            if (item.isVideo) {
                galleryBadge.text = GalleryRepository.formatDuration(item.durationMs)
                galleryBadge.visibility = android.view.View.VISIBLE
            } else {
                galleryBadge.visibility = android.view.View.GONE
            }

            root.setOnClickListener { onClick(item) }
        }
    }

    override fun onViewRecycled(holder: Holder) {
        // Stops a slow load from landing in a recycled cell.
        Glide.with(holder.binding.galleryThumb).clear(holder.binding.galleryThumb)
        super.onViewRecycled(holder)
    }
}
