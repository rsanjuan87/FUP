package org.santech.fup

import java.util.concurrent.Executors
import java.util.concurrent.ScheduledExecutorService
import kotlin.math.min

/** One daemon thread for hello retries and WebSocket reconnects. */
object Backoff {
    val scheduler: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { r ->
        Thread(r, "fup-scheduler").apply { isDaemon = true }
    }

    /** Delay for the given attempt; the last step repeats. */
    fun step(delaysSeconds: LongArray, attempt: Int): Long = delaysSeconds[min(attempt, delaysSeconds.lastIndex)]
}
