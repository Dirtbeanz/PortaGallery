package com.photoalbum.photo_gallery.ui.grid

import com.photoalbum.photo_gallery.data.model.PhotoItem
import java.io.File

/**
 * Bounded background thumbnail loader.
 *
 * [setVisible] replaces the pending queue with the photos that are visible
 * now, so fast scrolling drops off-screen work instead of building a long
 * queue. At most [maxWorkers] jobs run at once. Each path is generated at
 * most once; a failed path is not retried until the loader is recreated.
 * Pending photos are sorted by path so files in the same folder are read
 * together.
 */
class ThumbnailLoader(
    maxWorkers: Int = DEFAULT_WORKERS,
    private val generate: (PhotoItem) -> File?,
) : AutoCloseable {
    @Volatile
    var onReady: ((PhotoItem, File) -> Unit)? = null

    @Volatile
    var onFailed: ((PhotoItem) -> Unit)? = null

    private val lock = Object()
    private val pending = ArrayDeque<PhotoItem>()
    private val inFlight = HashMap<String, PhotoItem>()
    private val done = HashSet<String>()
    private val failed = HashSet<String>()
    private var closed = false

    private val threads: List<Thread> = List(maxWorkers.coerceAtLeast(1)) { index ->
        Thread({ workerLoop() }, "thumb-worker-$index").apply {
            isDaemon = true
            start()
        }
    }

    /** Sets the photos that are on screen now. Other pending work is dropped. */
    fun setVisible(photos: List<PhotoItem>) {
        synchronized(lock) {
            if (closed) return
            pending.clear()
            val candidates = photos
                .asSequence()
                .filter { it.path !in done && it.path !in failed && it.path !in inFlight }
                .distinctBy { it.path }
                .sortedBy { it.path }
                .toList()
            for (photo in candidates) pending.addLast(photo)
            lock.notifyAll()
        }
    }

    /** Waits until the queue and all running jobs are empty. For tests. */
    fun awaitIdle(timeoutMs: Long = 10_000): Boolean {
        val deadline = System.currentTimeMillis() + timeoutMs
        synchronized(lock) {
            while (pending.isNotEmpty() || inFlight.isNotEmpty()) {
                val left = deadline - System.currentTimeMillis()
                if (left <= 0) return false
                lock.wait(left)
            }
            return true
        }
    }

    override fun close() {
        synchronized(lock) {
            if (closed) return
            closed = true
            pending.clear()
            lock.notifyAll()
        }
        for (thread in threads) {
            try {
                thread.join(1000)
            } catch (_: InterruptedException) {
                Thread.currentThread().interrupt()
            }
        }
    }

    private fun workerLoop() {
        while (true) {
            val photo: PhotoItem
            synchronized(lock) {
                while (!closed && pending.isEmpty()) {
                    try {
                        lock.wait()
                    } catch (_: InterruptedException) {
                        return
                    }
                }
                if (closed) return
                photo = pending.removeFirst()
                inFlight[photo.path] = photo
            }

            val result = try {
                generate(photo)
            } catch (_: Exception) {
                null
            }
            val file = result?.takeIf { it.isFile }

            synchronized(lock) {
                inFlight.remove(photo.path)
                if (file != null) done.add(photo.path) else failed.add(photo.path)
                lock.notifyAll()
            }
            if (file != null) {
                try {
                    onReady?.invoke(photo, file)
                } catch (_: Exception) {
                }
            } else {
                try {
                    onFailed?.invoke(photo)
                } catch (_: Exception) {
                }
            }
        }
    }

    companion object {
        const val DEFAULT_WORKERS = 3
    }
}
