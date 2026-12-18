package org.santech.fup

import android.graphics.drawable.Drawable

interface UpdaterInterface {
    fun updateApp(packageName: String?, icon: Drawable?)
}
