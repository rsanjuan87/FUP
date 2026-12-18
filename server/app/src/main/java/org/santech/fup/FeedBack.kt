package org.santech.fup

import android.content.Context
import android.util.Base64
import android.util.Log
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import okhttp3.ConnectionSpec
import okhttp3.Interceptor
import okhttp3.OkHttpClient
import org.json.JSONObject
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
    @POST("hello")
    @Headers("Content-Type: application/json")
    fun postHello(
        @Header("deviceId") deviceId: String,
        @Body body: String
    ): Call<String>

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

    @POST("wallpaper")
    @Headers("Content-Type: image/jpeg")
    fun postWallpaper(
        @Header("deviceId") deviceId: String,
        @Header("originalSize") size: Int,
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

/** Adds the contract headers to every request and feeds each response into [Pairing]. */
private class ContractInterceptor : Interceptor {
    override fun intercept(chain: Interceptor.Chain): okhttp3.Response {
        val original = chain.request()
        val request = original.newBuilder()
            .header("X-FUP-Contract", Defs.CONTRACT_VERSION.toString())
        // Paired over Wi-Fi: the same requests go to the desktop's address on the network
        // (or, with adb also present, over the localhost tunnel while it answers).
        if (Transport.isWifi) {
            request.url(original.url.newBuilder().host(Transport.host()).port(Transport.port()).build())
        }
        Pairing.token()?.let { request.header("X-FUP-Token", it) }
        val response = try {
            chain.proceed(request.build())
        } catch (e: java.io.IOException) {
            if (!Transport.usingLocal()) throw e
            // The tunnel accepted the connection but nobody answered: try the network address.
            Transport.localFailed()
            val retry = original.newBuilder().header("X-FUP-Contract", Defs.CONTRACT_VERSION.toString())
            retry.url(original.url.newBuilder().host(Transport.host()).port(Transport.port()).build())
            Pairing.token()?.let { retry.header("X-FUP-Token", it) }
            chain.proceed(retry.build())
        }
        val peerVersion = response.header("X-FUP-Contract")?.toIntOrNull() ?: 0
        val path = chain.request().url.encodedPath
        val helloPaired = if (path == "/hello" && response.isSuccessful) parsePaired(response.peekBody(4096).string()) else null
        Pairing.observe(path, response.code, peerVersion >= Defs.CONTRACT_VERSION, helloPaired)
        return response
    }
}

/** `paired` of a /hello body: null when absent (older desktop) or unreadable. */
internal fun parsePaired(body: String?): Boolean? = try {
    JSONObject(body.orEmpty()).takeIf { it.has("paired") }?.optBoolean("paired")
} catch (e: Exception) {
    null
}

/** Answer to POST /hello: HTTP status, the WebSocket port and whether the desktop knows this phone (null = unknown). */
data class HelloReply(
    val code: Int,
    val wsPort: Int,
    val paired: Boolean? = null,
    val update: UpdateOffer? = null
)

object RetrofitClient {
    private const val BASE_URL = "http://localhost:44333/"

    private val okHttpClient = OkHttpClient.Builder()
        .connectionSpecs(listOf(ConnectionSpec.CLEARTEXT))
        .addInterceptor(ContractInterceptor())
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
            Transport.init(context)
            Pairing.init(context)
            if (prefs == null) {
                prefs = context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            }
        }

        var i = FeedBack()

        /** Single worker: keeps launchers -> icons -> notifications in order and off the main thread. */
        val io: ExecutorService = Executors.newSingleThreadExecutor()

        /**
         * Notifications have their own worker: a full icon/launcher upload (after an update or a
         * reconnect) must never delay an OTP. Each notification still uploads its own icon first.
         */
        val notifyIo: ExecutorService = Executors.newSingleThreadExecutor()

        /** Icons the desktop already has for the current device (key: deviceId/name). */
        private val uploadedIcons: MutableSet<String> = ConcurrentHashMap.newKeySet()

        /** Forces a fresh upload of every icon (called when the desktop asks for the launchers again). */
        fun forgetUploadedIcons() = uploadedIcons.clear()

        private fun iconKey(name: String) = "${deviceId.orEmpty()}/$name"

        fun isIconUploaded(name: String) = uploadedIcons.contains(iconKey(name))
    }

    private val retro = RetrofitClient

    /** Synchronous call. Must run on [io] or another background thread. */
    private fun executeCall(call: Call<String>): Boolean = try {
        call.execute().isSuccessful
    } catch (e: Exception) {
        Log.w("feedback", "request failed: ${e.message}")
        false
    }

    /** Null when the desktop could not be reached at all. A 404 is a normal answer (v1 desktop). */
    fun postHelloBlocking(body: String): HelloReply? = try {
        val response = retro.apiService.postHello(deviceId ?: "", body).execute()
        val body = if (response.isSuccessful) response.body() else null
        HelloReply(
            response.code(),
            if (body != null) parseWsPort(body) else Defs.DEFAULT_WS_PORT,
            parsePaired(body),
            parseUpdate(body)
        )
    } catch (e: Exception) {
        Log.w("feedback", "hello failed: ${e.message}")
        null
    }

    private fun parseUpdate(body: String?): UpdateOffer? = try {
        UpdateOffer.parse(JSONObject(body.orEmpty()).optJSONObject("update"))
    } catch (e: Exception) {
        null
    }

    private fun parseWsPort(body: String?): Int = try {
        JSONObject(body.orEmpty()).optInt("wsPort", Defs.DEFAULT_WS_PORT).takeIf { it in 1..65535 }
            ?: Defs.DEFAULT_WS_PORT
    } catch (e: Exception) {
        Defs.DEFAULT_WS_PORT
    }

    fun postLaunchersBlocking(str: String, notifStatus: Boolean): Boolean =
        executeCall(retro.apiService.postLaunchers(deviceId ?: "", notifStatus, str))

    fun postNotificationBlocking(str: String): Boolean =
        executeCall(retro.apiService.postNotification(deviceId ?: "", str))

    /** Uploads the wallpaper JPEG (Base64, no wrapping). 204 from the desktop (identical) counts as success. */
    fun postWallpaperBlocking(jpeg: ByteArray): Boolean {
        val body = Base64.encodeToString(jpeg, Base64.NO_WRAP)
        return executeCall(retro.apiService.postWallpaper(deviceId ?: "", jpeg.size, body))
    }

    /** Uploads one PNG (Base64, no wrapping). 204 from the desktop (already cached) counts as success. */
    fun postIconBlocking(name: String, png: ByteArray): Boolean {
        val body = Base64.encodeToString(png, Base64.NO_WRAP)
        val ok = executeCall(retro.apiService.postImageLauncher(deviceId ?: "", name, png.size, body))
        if (ok) uploadedIcons.add(iconKey(name))
        return ok
    }

    private fun callCall(call: Call<String>, onDone: (() -> Unit)? = null, onError: (() -> Unit)? = null) {
        call.enqueue(object : Callback<String> {
            override fun onResponse(call: Call<String>, response: Response<String>) {
                if (response.isSuccessful) {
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
