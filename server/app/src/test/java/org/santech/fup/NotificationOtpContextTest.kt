package org.santech.fup

import org.junit.Assert.assertEquals
import org.junit.Test

class NotificationOtpContextTest {
    @Test
    fun combinesNotificationTextForLocalDetection() {
        val context = NotificationOtpContext.build(
            title = "Bank",
            tickerText = "Verification code",
            text = "Use 482915",
            bigText = "Your code expires soon",
            textLines = listOf("Do not share this code"),
        )

        assertEquals(
            "Bank\nVerification code\nUse 482915\nYour code expires soon\nDo not share this code",
            context,
        )
    }

    @Test
    fun capsContextAtEightKiB() {
        val context = NotificationOtpContext.build(
            title = "Bank",
            tickerText = "",
            text = "",
            bigText = "",
            textLines = listOf("x".repeat(9000)),
        )

        assertEquals(8192, context.length)
    }
}
