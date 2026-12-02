package org.fossify.camera.helpers

import android.content.Context
import android.os.Environment
import androidx.camera.core.CameraSelector
import org.fossify.camera.models.BurstSize
import org.fossify.camera.models.CaptureMode
import org.fossify.camera.models.DriveMode
import org.fossify.camera.models.GridType
import org.fossify.camera.models.SceneMode
import org.fossify.camera.models.TimelapseInterval
import org.fossify.camera.models.TimerMode
import org.fossify.camera.models.VideoFrameRate
import org.fossify.camera.models.VolumeButtonAction
import org.fossify.commons.helpers.BaseConfig
import java.io.File

class Config(context: Context) : BaseConfig(context) {
    companion object {
        fun newInstance(context: Context) = Config(context)
    }

    var savePhotosFolder: String
        get(): String {
            var path = prefs.getString(
                SAVE_PHOTOS,
                Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DCIM).toString()
            )
            if (!File(path).exists() || !File(path).isDirectory) {
                path = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DCIM)
                    .toString()
                savePhotosFolder = path
            }
            return path!!
        }
        set(path) = prefs.edit().putString(SAVE_PHOTOS, path).apply()

    var isSoundEnabled: Boolean
        get() = prefs.getBoolean(SOUND, true)
        set(enabled) = prefs.edit().putBoolean(SOUND, enabled).apply()

    var volumeButtonsAsShutter: Boolean
        get() = prefs.getBoolean(VOLUME_BUTTONS_AS_SHUTTER, false)
        set(volumeButtonsAsShutter) = prefs.edit()
            .putBoolean(VOLUME_BUTTONS_AS_SHUTTER, volumeButtonsAsShutter).apply()

    var flipPhotos: Boolean
        get() = prefs.getBoolean(FLIP_PHOTOS, true)
        set(flipPhotos) = prefs.edit().putBoolean(FLIP_PHOTOS, flipPhotos).apply()

    var lastUsedCameraLens: Int
        get() = prefs.getInt(LAST_USED_CAMERA_LENS, CameraSelector.LENS_FACING_BACK)
        set(lens) = prefs.edit().putInt(LAST_USED_CAMERA_LENS, lens).apply()

    var initPhotoMode: Boolean
        get() = prefs.getBoolean(INIT_PHOTO_MODE, true)
        set(initPhotoMode) = prefs.edit().putBoolean(INIT_PHOTO_MODE, initPhotoMode).apply()

    var flashlightState: Int
        get() = prefs.getInt(FLASHLIGHT_STATE, FLASH_OFF)
        set(state) = prefs.edit().putInt(FLASHLIGHT_STATE, state).apply()

    var backPhotoResIndex: Int
        get() = prefs.getInt(BACK_PHOTO_RESOLUTION_INDEX, 0)
        set(backPhotoResIndex) = prefs.edit().putInt(BACK_PHOTO_RESOLUTION_INDEX, backPhotoResIndex)
            .apply()

    var backVideoResIndex: Int
        get() = prefs.getInt(BACK_VIDEO_RESOLUTION_INDEX, 0)
        set(backVideoResIndex) = prefs.edit().putInt(BACK_VIDEO_RESOLUTION_INDEX, backVideoResIndex)
            .apply()

    var frontPhotoResIndex: Int
        get() = prefs.getInt(FRONT_PHOTO_RESOLUTION_INDEX, 0)
        set(frontPhotoResIndex) = prefs.edit()
            .putInt(FRONT_PHOTO_RESOLUTION_INDEX, frontPhotoResIndex).apply()

    var frontVideoResIndex: Int
        get() = prefs.getInt(FRONT_VIDEO_RESOLUTION_INDEX, 0)
        set(frontVideoResIndex) = prefs.edit()
            .putInt(FRONT_VIDEO_RESOLUTION_INDEX, frontVideoResIndex).apply()

    var savePhotoMetadata: Boolean
        get() = prefs.getBoolean(SAVE_PHOTO_METADATA, true)
        set(savePhotoMetadata) = prefs.edit().putBoolean(SAVE_PHOTO_METADATA, savePhotoMetadata)
            .apply()

    var savePhotoVideoLocation: Boolean
        get() = prefs.getBoolean(SAVE_PHOTO_VIDEO_LOCATION, false)
        set(savePhotoVideoLocation) = prefs.edit()
            .putBoolean(SAVE_PHOTO_VIDEO_LOCATION, savePhotoVideoLocation).apply()

    var photoQuality: Int
        get() = prefs.getInt(PHOTO_QUALITY, 80)
        set(photoQuality) = prefs.edit().putInt(PHOTO_QUALITY, photoQuality).apply()

    var captureMode: CaptureMode
        get() = CaptureMode.entries.getOrNull(
            prefs.getInt(CAPTURE_MODE, CaptureMode.MINIMIZE_LATENCY.ordinal)
        ) ?: CaptureMode.MINIMIZE_LATENCY
        set(captureMode) = prefs.edit().putInt(CAPTURE_MODE, captureMode.ordinal).apply()

    var maxBrightness: Boolean
        get() = prefs.getBoolean(MAX_BRIGHTNESS, false)
        set(maxBrightness) = prefs.edit().putBoolean(MAX_BRIGHTNESS, maxBrightness).apply()

    var timerMode: TimerMode
        get() = TimerMode.entries.getOrNull(prefs.getInt(TIMER_MODE, TimerMode.OFF.ordinal))
            ?: TimerMode.OFF
        set(timerMode) = prefs.edit().putInt(TIMER_MODE, timerMode.ordinal).apply()

    var gridType: GridType
        get() = GridType.entries.getOrNull(prefs.getInt(GRID_TYPE, GridType.OFF.ordinal))
            ?: GridType.OFF
        set(gridType) = prefs.edit().putInt(GRID_TYPE, gridType.ordinal).apply()

    var showLevel: Boolean
        get() = prefs.getBoolean(SHOW_LEVEL, false)
        set(showLevel) = prefs.edit().putBoolean(SHOW_LEVEL, showLevel).apply()

    /**
     * What the hardware volume buttons do. Falls back to the legacy
     * "use volume buttons as shutter" switch until the user picks an explicit action.
     */
    var volumeButtonsAction: VolumeButtonAction
        get() {
            if (!prefs.contains(VOLUME_BUTTONS_ACTION)) {
                return if (volumeButtonsAsShutter) {
                    VolumeButtonAction.SHUTTER
                } else {
                    VolumeButtonAction.NONE
                }
            }

            return VolumeButtonAction.entries.getOrNull(
                prefs.getInt(VOLUME_BUTTONS_ACTION, VolumeButtonAction.NONE.ordinal)
            ) ?: VolumeButtonAction.NONE
        }
        set(action) = prefs.edit().putInt(VOLUME_BUTTONS_ACTION, action.ordinal).apply()

    var hapticFeedback: Boolean
        get() = prefs.getBoolean(HAPTIC_FEEDBACK, true)
        set(hapticFeedback) = prefs.edit().putBoolean(HAPTIC_FEEDBACK, hapticFeedback).apply()

    var recordAudio: Boolean
        get() = prefs.getBoolean(RECORD_AUDIO_ENABLED, true)
        set(recordAudio) = prefs.edit().putBoolean(RECORD_AUDIO_ENABLED, recordAudio).apply()

    var alwaysOpenBackCamera: Boolean
        get() = prefs.getBoolean(ALWAYS_OPEN_BACK_CAMERA, false)
        set(alwaysOpenBackCamera) = prefs.edit()
            .putBoolean(ALWAYS_OPEN_BACK_CAMERA, alwaysOpenBackCamera).apply()

    var turnFlashOffAtStartup: Boolean
        get() = prefs.getBoolean(TURN_FLASH_OFF_AT_STARTUP, false)
        set(turnFlashOffAtStartup) = prefs.edit()
            .putBoolean(TURN_FLASH_OFF_AT_STARTUP, turnFlashOffAtStartup).apply()

    var sceneMode: SceneMode
        get() = SceneMode.entries.getOrNull(prefs.getInt(SCENE_MODE, SceneMode.OFF.ordinal))
            ?: SceneMode.OFF
        set(sceneMode) = prefs.edit().putInt(SCENE_MODE, sceneMode.ordinal).apply()

    var videoFrameRate: VideoFrameRate
        get() = VideoFrameRate.entries.getOrNull(
            prefs.getInt(VIDEO_FRAME_RATE, VideoFrameRate.AUTO.ordinal)
        ) ?: VideoFrameRate.AUTO
        set(rate) = prefs.edit().putInt(VIDEO_FRAME_RATE, rate.ordinal).apply()

    var videoStabilization: Boolean
        get() = prefs.getBoolean(VIDEO_STABILIZATION, false)
        set(enabled) = prefs.edit().putBoolean(VIDEO_STABILIZATION, enabled).apply()

    var driveMode: DriveMode
        get() = DriveMode.entries.getOrNull(prefs.getInt(DRIVE_MODE, DriveMode.SINGLE.ordinal))
            ?: DriveMode.SINGLE
        set(mode) = prefs.edit().putInt(DRIVE_MODE, mode.ordinal).apply()

    var burstSize: BurstSize
        get() = BurstSize.entries.getOrNull(prefs.getInt(BURST_SIZE, BurstSize.TEN.ordinal))
            ?: BurstSize.TEN
        set(size) = prefs.edit().putInt(BURST_SIZE, size.ordinal).apply()

    var timelapseInterval: TimelapseInterval
        get() = TimelapseInterval.entries.getOrNull(
            prefs.getInt(TIMELAPSE_INTERVAL, TimelapseInterval.SECOND_2.ordinal)
        ) ?: TimelapseInterval.SECOND_2
        set(interval) = prefs.edit().putInt(TIMELAPSE_INTERVAL, interval.ordinal).apply()

    var rawEnabled: Boolean
        get() = prefs.getBoolean(RAW_ENABLED, false)
        set(enabled) = prefs.edit().putBoolean(RAW_ENABLED, enabled).apply()

    var showHistogram: Boolean
        get() = prefs.getBoolean(SHOW_HISTOGRAM, false)
        set(show) = prefs.edit().putBoolean(SHOW_HISTOGRAM, show).apply()

    /** False: only media captured by this app. True: everything in DCIM. */
    var galleryShowAll: Boolean
        get() = prefs.getBoolean(GALLERY_SHOW_ALL, false)
        set(showAll) = prefs.edit().putBoolean(GALLERY_SHOW_ALL, showAll).apply()
}
