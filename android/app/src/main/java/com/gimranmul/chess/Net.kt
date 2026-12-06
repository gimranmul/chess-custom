package com.gimranmul.chess

import android.content.Context
import android.os.Handler
import android.os.Looper
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.Executors

// Связь с сервером: тот же API, что у сайта и Windows-версии.
// Запросы идут в фоновом потоке, ответы возвращаются в главный поток (там же меняется интерфейс).
object Net {
    private const val BASE = "https://chess-online.chess-server.workers.dev/api/"
    private const val PREFS = "chess_session"

    private val pool = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())

    var token = ""      // токен входа (пусто - не вошли)
    var nick = ""       // ник вошедшего игрока
    var isAdmin = false // сервер подтвердил права администратора

    class Reply(val status: Int, val body: String) {
        val ok: Boolean get() = status == 200 || status == 201

        fun obj(): JSONObject = try { JSONObject(body) } catch (e: Exception) { JSONObject() }
        fun arr(): JSONArray = try { JSONArray(body) } catch (e: Exception) { JSONArray() }
    }

    // Вызов API. path - без /api/ (например "games/<id>/move"). auth=false - для входа и регистрации.
    fun call(method: String, path: String, body: String? = null, auth: Boolean = true, cb: (Reply) -> Unit) {
        val tok = if (auth) token else ""
        pool.execute {
            val r = raw(method, path, body, tok)
            main.post { cb(r) }
        }
    }

    private fun raw(method: String, path: String, body: String?, tok: String): Reply {
        return try {
            val conn = URL(BASE + path).openConnection() as HttpURLConnection
            conn.requestMethod = method
            conn.connectTimeout = 8000
            conn.readTimeout = 10000
            conn.setRequestProperty("Content-Type", "application/json")
            if (tok.isNotEmpty()) conn.setRequestProperty("Authorization", "Bearer $tok")
            if (body != null) {
                conn.doOutput = true
                conn.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            }
            val code = conn.responseCode
            val stream = if (code >= 400) conn.errorStream else conn.inputStream
            val text = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() } ?: ""
            conn.disconnect()
            Reply(code, text)
        } catch (e: Exception) {
            Reply(0, "")
        }
    }

    // Текст ошибки: поле "error" из ответа сервера или запасной текст.
    fun errorText(r: Reply, fallback: String): String {
        if (r.status == 0) return I18n.t("Нет связи с сервером.")
        val e = r.obj().optString("error", "")
        return if (e.isEmpty()) I18n.t(fallback) else I18n.t(e)
    }

    // Строковое поле, которое может быть null (тогда пусто).
    fun JSONObject.str(key: String): String = if (isNull(key)) "" else optString(key, "")

    fun load(ctx: Context) {
        val p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        token = p.getString("token", "") ?: ""
        nick = p.getString("nick", "") ?: ""
    }

    fun save(ctx: Context) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
            .putString("token", token).putString("nick", nick).apply()
    }

    fun clear(ctx: Context) {
        token = ""
        nick = ""
        isAdmin = false
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().clear().apply()
    }
}
