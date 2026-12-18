package org.santech.fup

/** Builds the bounded, in-memory notification text used by local desktop OTP detection. */
internal object NotificationOtpContext {
    private const val MAX_LENGTH = 8192

    fun build(
        title: String?,
        tickerText: String?,
        text: String?,
        bigText: String?,
        textLines: List<String>,
    ): String {
        val builder = StringBuilder(MAX_LENGTH)
        val parts = listOfNotNull(title, tickerText, text, bigText) + textLines
        for (part in parts) {
            if (part.isBlank() || builder.length >= MAX_LENGTH) continue
            if (builder.isNotEmpty()) builder.append('\n')
            val remaining = MAX_LENGTH - builder.length
            builder.append(part, 0, minOf(part.length, remaining))
        }
        return builder.toString()
    }
}
