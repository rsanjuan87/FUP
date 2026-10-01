package org.santech.fup

import android.content.Context
import okhttp3.ConnectionSpec
import okhttp3.OkHttpClient
import retrofit2.Call
import retrofit2.Callback
import retrofit2.Response
import retrofit2.Retrofit
import retrofit2.converter.gson.GsonConverterFactory
import retrofit2.converter.scalars.ScalarsConverterFactory
import retrofit2.http.Body
import retrofit2.http.Header
import retrofit2.http.Headers
import retrofit2.http.POST


interface ApiService {
    @POST("notifStatus")
    @Headers("Content-Type: application/json")
    fun postNotifStatus(
        @Header("deviceId") deviceId: String,
        @Body body: String
    ): Call<String>

    @POST("notification")
    @Headers("Content-Type: application/json")
    fun postNotification(
        @Header("deviceId") deviceId: String,
        @Body body: String
    ): Call<String>

    @POST("launchers")
    @Headers("Content-Type: application/json")
    fun postLaunchers(
        @Header("deviceId") deviceId: String,
        @Header("notifStatus") notifEnabled: Boolean,
        @Body body: String
    ): Call<String>

    @POST("launcher-icon")
    @Headers("Content-Type: image/png")
    fun postImageLauncher(
        @Header("deviceId") deviceId: String,
        @Header("pkgId") pkgId: String,
        @Header("originalSize") size: Int,
        @Body body: String
    ): Call<String>
}

object RetrofitClient {
    private const val BASE_URL = "http://localhost:44333/"

    private val okHttpClient = OkHttpClient.Builder()
        .connectionSpecs(listOf(ConnectionSpec.CLEARTEXT))
        .build()

    private val retrofit: Retrofit = Retrofit.Builder()
        .baseUrl(BASE_URL)
        .client(okHttpClient)
        .addConverterFactory(ScalarsConverterFactory.create())
        .addConverterFactory(GsonConverterFactory.create())
        .build()


    val apiService: ApiService = retrofit.create(ApiService::class.java)
}


class FeedBack {

    companion object {
        private const val PREFS = "fup_prefs"
        private const val PREF_DEVICE_ID = "deviceId"

        @Volatile
        private var memDeviceId: String? = null
        private var prefs: android.content.SharedPreferences? = null

        var deviceId: String?
            get() = memDeviceId ?: prefs?.getString(PREF_DEVICE_ID, null)?.also { memDeviceId = it }
            set(value) {
                if (value.isNullOrEmpty()) return
                memDeviceId = value
                prefs?.edit()?.putString(PREF_DEVICE_ID, value)?.apply()
            }

        fun init(context: Context) {
            if (prefs == null) {
                prefs = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            }
        }

        var i = FeedBack()
    }

    private val retro = RetrofitClient

    private fun callCall(call: Call<String>, onDone: (() -> Unit)? = null, onError: (() -> Unit)? = null) {
        call.enqueue(object : Callback<String> {
            override fun onResponse(call: Call<String>, response: Response<String>) {
                if (response.isSuccessful || response.code() % 100 == 2) {
                    val a = response.body()
                    print("Success: $a")
                    onDone?.invoke()
                } else {
                    // Maneja el error
                    onError?.invoke()
                }
            }

            override fun onFailure(call: Call<String>, t: Throwable) {
                var statusCode = 0
                try {
                    statusCode = t.message!!.split(" ")[1].toInt()
                }catch (e: Exception) {
                    //e.printStackTrace()
                }
                if (statusCode / 100 == 2) {
                    print("Success: $statusCode")
                    onDone?.invoke()
                } else {
                    // Maneja el error
                    onError?.invoke()
                }
            }
        })
    }

    fun postNotifStatus(str: String, onDone: (() -> Unit)? = null, onError: (() -> Unit)? = null) {
        val call: Call<String> = retro.apiService.postNotifStatus(deviceId?:"", str)
        callCall(call, onDone, onError)
    }

    fun postNotification(str: String, onDone: (() -> Unit)? = null, onError: (() -> Unit)? = null) {
        val call: Call<String> = retro.apiService.postNotification(deviceId?:"", str)
        callCall(call, onDone, onError)
    }

    fun postLaunchers(
        str: String,
        notifStatus: Boolean,
        onDone: (() -> Unit)? = null, onError: (() -> Unit)? = null
    ) {
        val call: Call<String> = retro.apiService.postLaunchers(
            deviceId?:"",
            notifStatus,
            str
        )
        callCall(call, onDone, onError)
    }

    fun postImageLauncher(
        image: String,
        name: String,
        originalSize: Int,
        onDone: (() -> Unit)? = null,
        onError: (() -> Unit)? = null
    ) {
        val call: Call<String> = retro.apiService.postImageLauncher(deviceId?:"", name, originalSize, image)
        callCall(call, onDone, onError)
    }


}
