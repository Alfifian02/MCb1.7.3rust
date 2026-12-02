package org.fossify.camera.views

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Matrix
import android.graphics.RectF
import android.graphics.drawable.Drawable
import android.util.AttributeSet
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import androidx.appcompat.widget.AppCompatImageView
import kotlin.math.min

/**
 * An image that fits the view at first and can then be zoomed with a pinch or a double tap and
 * moved with a drag. At the edge of a zoomed image a drag is handed back to the parent (the
 * pager), so swiping to the next photo still works.
 *
 * A normal tap calls the click listener.
 */
class ZoomImageView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0,
) : AppCompatImageView(context, attrs, defStyleAttr) {

    private companion object {
        private const val MAX_ZOOM = 5f
        private const val DOUBLE_TAP_ZOOM = 2.5f
        private const val ZOOMED_THRESHOLD = 1.02f
        private const val EDGE_TOLERANCE_PX = 1f
        private const val HALF = 0.5f
    }

    private val imageTransform = Matrix()
    private val values = FloatArray(MATRIX_VALUES)
    private val bounds = RectF()
    private var fitScale = 1f

    private val scaleDetector = ScaleGestureDetector(
        context,
        object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
            override fun onScale(detector: ScaleGestureDetector): Boolean {
                zoomBy(detector.scaleFactor, detector.focusX, detector.focusY)
                return true
            }
        }
    )

    private val gestureDetector = GestureDetector(
        context,
        object : GestureDetector.SimpleOnGestureListener() {
            override fun onDown(e: MotionEvent) = true

            override fun onScroll(
                e1: MotionEvent?,
                e2: MotionEvent,
                distanceX: Float,
                distanceY: Float,
            ): Boolean {
                if (!isZoomed() || scaleDetector.isInProgress) {
                    return false
                }

                if (shouldHandOverToParent(distanceX)) {
                    parent?.requestDisallowInterceptTouchEvent(false)
                    return false
                }

                imageTransform.postTranslate(-distanceX, -distanceY)
                applyTransform()
                return true
            }

            override fun onDoubleTap(e: MotionEvent): Boolean {
                if (isZoomed()) {
                    resetToFit()
                } else {
                    zoomBy(DOUBLE_TAP_ZOOM, e.x, e.y)
                }
                return true
            }

            override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
                performClick()
                return true
            }
        }
    )

    init {
        scaleType = ScaleType.MATRIX
    }

    override fun setImageDrawable(drawable: Drawable?) {
        super.setImageDrawable(drawable)
        resetToFit()
    }

    override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
        super.onSizeChanged(width, height, oldWidth, oldHeight)
        resetToFit()
    }

    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            // A zoomed image keeps the touch for itself until it reaches its edge.
            parent?.requestDisallowInterceptTouchEvent(isZoomed())
        } else if (event.actionMasked == MotionEvent.ACTION_POINTER_DOWN) {
            parent?.requestDisallowInterceptTouchEvent(true)
        }

        scaleDetector.onTouchEvent(event)
        gestureDetector.onTouchEvent(event)
        return true
    }

    override fun canScrollHorizontally(direction: Int): Boolean {
        if (!isZoomed()) {
            return false
        }

        updateBounds()
        return if (direction < 0) {
            bounds.left < -EDGE_TOLERANCE_PX
        } else {
            bounds.right > width + EDGE_TOLERANCE_PX
        }
    }

    private fun isZoomed() = currentZoom() > ZOOMED_THRESHOLD

    private fun currentZoom(): Float {
        imageTransform.getValues(values)
        return if (fitScale > 0f) values[Matrix.MSCALE_X] / fitScale else 1f
    }

    /** [distanceX] is positive when the finger moves to the left. */
    private fun shouldHandOverToParent(distanceX: Float): Boolean {
        updateBounds()
        val atLeftEdge = bounds.left >= -EDGE_TOLERANCE_PX
        val atRightEdge = bounds.right <= width + EDGE_TOLERANCE_PX
        return (distanceX < 0 && atLeftEdge) || (distanceX > 0 && atRightEdge)
    }

    private fun zoomBy(factor: Float, focusX: Float, focusY: Float) {
        val current = currentZoom()
        val target = (current * factor).coerceIn(1f, MAX_ZOOM)
        val applied = target / current
        imageTransform.postScale(applied, applied, focusX, focusY)
        applyTransform()
    }

    private fun resetToFit() {
        val drawable = drawable
        if (drawable == null || width == 0 || height == 0) {
            return
        }

        val drawableWidth = drawable.intrinsicWidth.toFloat()
        val drawableHeight = drawable.intrinsicHeight.toFloat()
        if (drawableWidth <= 0f || drawableHeight <= 0f) {
            return
        }

        fitScale = min(width / drawableWidth, height / drawableHeight)
        imageTransform.reset()
        imageTransform.postScale(fitScale, fitScale)
        imageTransform.postTranslate(
            (width - drawableWidth * fitScale) * HALF,
            (height - drawableHeight * fitScale) * HALF
        )
        imageMatrix = imageTransform
    }

    private fun updateBounds() {
        val drawable = drawable ?: return
        bounds.set(0f, 0f, drawable.intrinsicWidth.toFloat(), drawable.intrinsicHeight.toFloat())
        imageTransform.mapRect(bounds)
    }

    /** Keeps the image from being dragged away from the view, and centers it when it is smaller. */
    private fun applyTransform() {
        updateBounds()
        val viewWidth = width.toFloat()
        val viewHeight = height.toFloat()
        val shiftX = when {
            bounds.width() <= viewWidth -> (viewWidth - bounds.width()) * HALF - bounds.left
            bounds.left > 0f -> -bounds.left
            bounds.right < viewWidth -> viewWidth - bounds.right
            else -> 0f
        }
        val shiftY = when {
            bounds.height() <= viewHeight -> (viewHeight - bounds.height()) * HALF - bounds.top
            bounds.top > 0f -> -bounds.top
            bounds.bottom < viewHeight -> viewHeight - bounds.bottom
            else -> 0f
        }

        imageTransform.postTranslate(shiftX, shiftY)
        imageMatrix = imageTransform
    }
}

private const val MATRIX_VALUES = 9
