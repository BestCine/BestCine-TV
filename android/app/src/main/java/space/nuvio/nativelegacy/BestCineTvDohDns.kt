package space.nuvio.nativelegacy

import android.util.Log
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.okhttp.OkHttpDataSource
import okhttp3.Call
import okhttp3.ConnectionPool
import okhttp3.Dns
import okhttp3.MediaType.Companion.toMediaTypeOrNull
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.Response
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.URL
import java.net.URLEncoder
import java.util.TreeMap
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/**
 * DNS Anti-Bloqueio (DoH) para o player Android TV (ExoPlayer / OkHttp / ParaleloDataSource).
 * Espelha os mesmos modos do nucleo C (`rede.h`):
 *   0 = Cloudflare DoH (1.1.1.1, padrao)
 *   1 = Google DoH (8.8.8.8)
 *   2 = DNS do Sistema
 *
 * Consulta 1.1.1.1 / 8.8.8.8 diretamente por IP literal via HTTPS (nunca passa pelo DNS
 * da operadora), mantem cache de 5 minutos com fallback automatico Cloudflare <-> Google -> Sistema,
 * e cobre TODOS os redirecionamentos (301/302/307/308) inclusive HTTP <-> HTTPS.
 */
object BestCineTvDohDns : Dns {
    private const val TAG = "BestCineTvDoh"

    const val MODE_CLOUDFLARE = 0
    const val MODE_GOOGLE = 1
    const val MODE_SYSTEM = 2

    private const val CACHE_TTL_MS = 5L * 60L * 1000L
    private const val NEGATIVE_TTL_MS = 20L * 1000L
    private const val MAX_CACHE_ENTRIES = 256

    @Volatile
    private var mode: Int = MODE_CLOUDFLARE

    private data class CacheEntry(
        val addresses: List<InetAddress>,
        val expiresAtMs: Long,
        val resolvedMode: Int,
    )

    private val cache = ConcurrentHashMap<String, CacheEntry>()
    private val inFlight = ConcurrentHashMap<String, Any>()

    // Cliente isolado para consultar 1.1.1.1 / 8.8.8.8 por IP literal (sem recursao de DNS).
    private val dohBootstrapClient: OkHttpClient by lazy {
        OkHttpClient.Builder()
            .connectTimeout(2500, TimeUnit.MILLISECONDS)
            .readTimeout(2500, TimeUnit.MILLISECONDS)
            .writeTimeout(2500, TimeUnit.MILLISECONDS)
            .followRedirects(false)
            .build()
    }

    private val sharedConnectionPool = ConnectionPool(24, 60, TimeUnit.SECONDS)

    private val baseVideoClient: OkHttpClient by lazy {
        OkHttpClient.Builder()
            .dns(this)
            .connectionPool(sharedConnectionPool)
            .followRedirects(true)
            .followSslRedirects(true)
            .retryOnConnectionFailure(true)
            .connectTimeout(15, TimeUnit.SECONDS)
            .readTimeout(20, TimeUnit.SECONDS)
            .build()
    }

    fun getMode(): Int = mode

    fun isDohActive(): Boolean = mode != MODE_SYSTEM

    fun setMode(newMode: Int) {
        val normalized = when (newMode) {
            MODE_CLOUDFLARE, MODE_GOOGLE, MODE_SYSTEM -> newMode
            else -> MODE_CLOUDFLARE
        }
        val previous = mode
        mode = normalized
        if (previous != normalized) {
            cache.clear()
            runCatching { sharedConnectionPool.evictAll() }
            Log.i(TAG, "modo DoH atualizado no player Android: $previous -> $normalized")
        }
    }

    @UnstableApi
    fun httpDataSourceFactory(
        connectTimeoutMs: Int,
        readTimeoutMs: Int,
    ): OkHttpDataSource.Factory {
        val client = baseVideoClient.newBuilder()
            .connectTimeout(connectTimeoutMs.toLong(), TimeUnit.MILLISECONDS)
            .readTimeout(readTimeoutMs.toLong(), TimeUnit.MILLISECONDS)
            .build()
        return OkHttpDataSource.Factory(client)
    }

    override fun lookup(hostname: String): List<InetAddress> {
        val host = hostname.trim().lowercase()
        val currentMode = mode
        if (currentMode == MODE_SYSTEM || shouldBypassDoh(host)) {
            return Dns.SYSTEM.lookup(hostname)
        }

        val now = System.currentTimeMillis()
        cache[host]?.let { entry ->
            if (entry.resolvedMode == currentMode && now < entry.expiresAtMs) {
                if (entry.addresses.isNotEmpty()) return entry.addresses
                return Dns.SYSTEM.lookup(hostname)
            }
        }

        val gate = inFlight.computeIfAbsent(host) { Any() }
        synchronized(gate) {
            val now2 = System.currentTimeMillis()
            cache[host]?.let { entry ->
                if (entry.resolvedMode == currentMode && now2 < entry.expiresAtMs) {
                    if (entry.addresses.isNotEmpty()) return entry.addresses
                    return Dns.SYSTEM.lookup(hostname)
                }
            }

            val resolved = resolveViaDohWithFallback(host, currentMode)
            if (cache.size >= MAX_CACHE_ENTRIES) {
                cache.clear()
            }
            if (resolved.isNotEmpty()) {
                cache[host] = CacheEntry(
                    addresses = resolved,
                    expiresAtMs = System.currentTimeMillis() + CACHE_TTL_MS,
                    resolvedMode = currentMode,
                )
                return resolved
            }

            cache[host] = CacheEntry(
                addresses = emptyList(),
                expiresAtMs = System.currentTimeMillis() + NEGATIVE_TTL_MS,
                resolvedMode = currentMode,
            )
            return Dns.SYSTEM.lookup(hostname)
        }
    }

    /**
     * Abre uma HttpURLConnection respaldada pelo OkHttpClient com `.dns(BestCineTvDohDns)` nativo.
     * Mantem o hostname original intacto (sem reescrever a URL para IP literal), preservando 100%
     * do TLS SNI, ALPN/HTTP2, header `Host` e verificacao de certificado no Android/Conscrypt
     * (essencial para Real-Debrid, TorBox, AllDebrid, Cloudflare e CDNs HTTPS).
     */
    @Throws(IOException::class)
    fun openConnection(u: URL): HttpURLConnection {
        val proto = u.protocol.lowercase()
        val host = u.host.orEmpty().trim()
        if ((proto != "http" && proto != "https") || !isDohActive() || shouldBypassDoh(host)) {
            return u.openConnection() as HttpURLConnection
        }
        return OkHttpBackedUrlConnection(u, baseVideoClient)
    }

    internal fun openOkHttpConnectionForTest(u: URL, client: OkHttpClient): HttpURLConnection =
        OkHttpBackedUrlConnection(u, client)

    fun logicalUrl(c: HttpURLConnection): URL = c.url

    internal fun shouldBypassDoh(rawHost: String): Boolean {
        val h = rawHost.trim().lowercase().removePrefix("[").removeSuffix("]")
        if (h.isEmpty()) return true
        if (h == "localhost" || h == "127.0.0.1" || h == "::1" || h.endsWith(".local")) return true
        if (h == "1.1.1.1" || h == "1.0.0.1" || h == "8.8.8.8" || h == "8.8.4.4") return true
        if (isIpLiteral(h)) return true
        if (h == "connectivitycheck.gstatic.com" || h == "clients3.google.com") return true
        return false
    }

    internal fun isIpLiteral(host: String): Boolean {
        if (host.isEmpty()) return false
        if (host.contains(':')) {
            return host.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' || it == ':' || it == '.' }
        }
        val parts = host.split('.')
        if (parts.size != 4) return false
        return parts.all { p ->
            val n = p.toIntOrNull()
            n != null && n in 0..255
        }
    }

    private fun resolveViaDohWithFallback(host: String, primaryMode: Int): List<InetAddress> {
        val primaryIps = queryDohProvider(host, primaryMode)
        if (primaryIps.isNotEmpty()) return toInetAddresses(host, primaryIps)

        val secondaryMode = if (primaryMode == MODE_GOOGLE) MODE_CLOUDFLARE else MODE_GOOGLE
        val secondaryIps = queryDohProvider(host, secondaryMode)
        if (secondaryIps.isNotEmpty()) return toInetAddresses(host, secondaryIps)

        return emptyList()
    }

    private fun queryDohProvider(host: String, providerMode: Int): List<String> {
        val encoded = runCatching { URLEncoder.encode(host, "UTF-8") }.getOrNull() ?: return emptyList()
        val endpoint = if (providerMode == MODE_GOOGLE) {
            "https://8.8.8.8/resolve?name=$encoded&type=A"
        } else {
            "https://1.1.1.1/dns-query?name=$encoded&type=A"
        }
        val req = Request.Builder()
            .url(endpoint)
            .header("Accept", "application/dns-json")
            .get()
            .build()
        return runCatching {
            dohBootstrapClient.newCall(req).execute().use { resp ->
                if (!resp.isSuccessful) return@use emptyList()
                val body = resp.body?.string().orEmpty()
                parseDohJsonIps(body)
            }
        }.getOrDefault(emptyList())
    }

    /**
     * Extrai enderecos IPv4/IPv6 do bloco "Answer" de respostas JSON DoH (Cloudflare / Google)
     * sem depender de org.json (funciona identicamente em Android TV e testes unitarios JVM).
     */
    internal fun parseDohJsonIps(json: String): List<String> {
        if (json.isBlank()) return emptyList()
        val answerIdx = json.indexOf("\"Answer\"")
        val slice = if (answerIdx >= 0) json.substring(answerIdx) else return emptyList()
        val result = ArrayList<String>(4)
        var pos = 0
        while (result.size < 4) {
            val dataIdx = slice.indexOf("\"data\"", pos)
            if (dataIdx < 0) break
            val colonIdx = slice.indexOf(':', dataIdx + 6)
            if (colonIdx < 0) break
            val openQuote = slice.indexOf('"', colonIdx + 1)
            if (openQuote < 0) break
            val closeQuote = slice.indexOf('"', openQuote + 1)
            if (closeQuote < 0) break
            val candidate = slice.substring(openQuote + 1, closeQuote).trim()
            if (isIpLiteral(candidate) && candidate != "0.0.0.0" && candidate != "127.0.0.1" && candidate != "::1") {
                if (!result.contains(candidate)) result.add(candidate)
            }
            pos = closeQuote + 1
        }
        return result
    }

    private fun toInetAddresses(hostname: String, ips: List<String>): List<InetAddress> {
        val out = ArrayList<InetAddress>(ips.size)
        for (ip in ips) {
            runCatching {
                val raw = InetAddress.getByName(ip).address
                out.add(InetAddress.getByAddress(hostname, raw))
            }
        }
        return out
    }

    /**
     * Adaptador enxuto de `HttpURLConnection` sobre `OkHttpClient` para uso por `ParaleloDataSource`
     * e `NuvioActivity.httpPedir`. Usa o `Dns` customizado (DoH) nativamente no OkHttp sem nunca
     * trocar o hostname da URL por IP literal — evitando o bug do `HttpURLConnection` do Android
     * (Conscrypt) que sobrescrevia o TLS SNI com o IP literal e derrubava handshakes HTTPS.
     */
    private class OkHttpBackedUrlConnection(
        initialUrl: URL,
        private val baseClient: OkHttpClient,
    ) : HttpURLConnection(initialUrl) {
        private val reqHeaders = LinkedHashMap<String, MutableList<String>>()
        private var reqBodyBuf: ByteArrayOutputStream? = null

        @Volatile
        private var activeCall: Call? = null

        @Volatile
        private var executedResponse: Response? = null

        @Volatile
        private var executionError: IOException? = null

        private val disconnected = AtomicBoolean(false)

        override fun setRequestProperty(key: String?, value: String?) {
            if (key.isNullOrBlank()) return
            val existingKey = reqHeaders.keys.firstOrNull { it.equals(key, ignoreCase = true) }
            if (existingKey != null && existingKey != key) {
                reqHeaders.remove(existingKey)
            }
            if (value == null) {
                reqHeaders.remove(key)
            } else {
                reqHeaders[key] = mutableListOf(value)
            }
        }

        override fun addRequestProperty(key: String?, value: String?) {
            if (key.isNullOrBlank() || value == null) return
            val existingKey = reqHeaders.keys.firstOrNull { it.equals(key, ignoreCase = true) } ?: key
            reqHeaders.getOrPut(existingKey) { mutableListOf() }.add(value)
        }

        override fun getRequestProperty(key: String?): String? {
            if (key.isNullOrBlank()) return null
            val existingKey = reqHeaders.keys.firstOrNull { it.equals(key, ignoreCase = true) } ?: return null
            return reqHeaders[existingKey]?.lastOrNull()
        }

        override fun getOutputStream(): OutputStream {
            if (executedResponse != null) throw IOException("already connected")
            doOutput = true
            return reqBodyBuf ?: ByteArrayOutputStream().also { reqBodyBuf = it }
        }

        @Throws(IOException::class)
        private fun ensureExecuted(): Response {
            executedResponse?.let { return it }
            executionError?.let { throw it }
            synchronized(this) {
                executedResponse?.let { return it }
                executionError?.let { throw it }
                if (disconnected.get()) throw IOException("connection closed")

                val methodName = (requestMethod ?: "GET").uppercase()
                val reqBuilder = Request.Builder().url(url)
                var contentTypeHeader: String? = null
                for ((k, vals) in reqHeaders) {
                    for (v in vals) {
                        if (k.equals("Content-Type", ignoreCase = true)) {
                            contentTypeHeader = v
                        }
                        reqBuilder.addHeader(k, v)
                    }
                }

                val bodyBytes = reqBodyBuf?.toByteArray()
                val requiresBody = methodName == "POST" || methodName == "PUT" || methodName == "PATCH" ||
                    methodName == "PROPPATCH" || methodName == "REPORT"
                val requestBody = when {
                    bodyBytes != null -> bodyBytes.toRequestBody(contentTypeHeader?.toMediaTypeOrNull())
                    requiresBody -> ByteArray(0).toRequestBody(contentTypeHeader?.toMediaTypeOrNull())
                    else -> null
                }
                reqBuilder.method(methodName, requestBody)

                val cTimeout = if (connectTimeout > 0) connectTimeout.toLong() else 15000L
                val rTimeout = if (readTimeout > 0) readTimeout.toLong() else 20000L
                val client = baseClient.newBuilder()
                    .connectTimeout(cTimeout, TimeUnit.MILLISECONDS)
                    .readTimeout(rTimeout, TimeUnit.MILLISECONDS)
                    .followRedirects(instanceFollowRedirects)
                    .followSslRedirects(instanceFollowRedirects)
                    .build()

                val call = client.newCall(reqBuilder.build())
                activeCall = call
                if (disconnected.get()) {
                    call.cancel()
                    throw IOException("connection closed")
                }

                try {
                    val resp = call.execute()
                    if (disconnected.get()) {
                        resp.close()
                        throw IOException("connection closed")
                    }
                    url = resp.request.url.toUrl()
                    responseCode = resp.code
                    responseMessage = resp.message
                    connected = true
                    executedResponse = resp
                    return resp
                } catch (e: IOException) {
                    executionError = e
                    throw e
                }
            }
        }

        @Throws(IOException::class)
        override fun connect() {
            ensureExecuted()
        }

        @Throws(IOException::class)
        override fun getResponseCode(): Int = ensureExecuted().code

        @Throws(IOException::class)
        override fun getResponseMessage(): String = ensureExecuted().message

        override fun getHeaderField(name: String?): String? {
            val resp = runCatching { ensureExecuted() }.getOrNull() ?: return null
            if (name == null) {
                return "HTTP/1.1 ${resp.code} ${resp.message}".trim()
            }
            return resp.header(name)
        }

        override fun getHeaderField(n: Int): String? {
            val resp = runCatching { ensureExecuted() }.getOrNull() ?: return null
            if (n == 0) return "HTTP/1.1 ${resp.code} ${resp.message}".trim()
            val idx = n - 1
            return if (idx in 0 until resp.headers.size) resp.headers.value(idx) else null
        }

        override fun getHeaderFieldKey(n: Int): String? {
            val resp = runCatching { ensureExecuted() }.getOrNull() ?: return null
            if (n == 0) return null
            val idx = n - 1
            return if (idx in 0 until resp.headers.size) resp.headers.name(idx) else null
        }

        override fun getHeaderFields(): Map<String?, List<String>> {
            val resp = runCatching { ensureExecuted() }.getOrNull() ?: return emptyMap()
            val map = TreeMap<String?, MutableList<String>>(Comparator { a, b ->
                when {
                    a === b -> 0
                    a == null -> -1
                    b == null -> 1
                    else -> a.compareTo(b, ignoreCase = true)
                }
            })
            map[null] = mutableListOf("HTTP/1.1 ${resp.code} ${resp.message}".trim())
            for (i in 0 until resp.headers.size) {
                val k = resp.headers.name(i)
                val v = resp.headers.value(i)
                map.getOrPut(k) { mutableListOf() }.add(v)
            }
            return map
        }

        override fun getContentLengthLong(): Long {
            val resp = runCatching { ensureExecuted() }.getOrNull() ?: return -1L
            val headerLen = resp.header("Content-Length")?.trim()?.toLongOrNull()
            if (headerLen != null && headerLen >= 0L) return headerLen
            return resp.body?.contentLength() ?: -1L
        }

        override fun getContentLength(): Int {
            val len = getContentLengthLong()
            return if (len in 0L..Int.MAX_VALUE.toLong()) len.toInt() else -1
        }

        @Throws(IOException::class)
        override fun getInputStream(): InputStream {
            val resp = ensureExecuted()
            if (resp.code >= 400) {
                throw IOException("HTTP ${resp.code} ${resp.message}")
            }
            return resp.body?.byteStream() ?: throw IOException("empty response body")
        }

        override fun getErrorStream(): InputStream? {
            val resp = executedResponse ?: return null
            return if (resp.code >= 400) resp.body?.byteStream() else null
        }

        override fun disconnect() {
            disconnected.set(true)
            runCatching { activeCall?.cancel() }
            runCatching { executedResponse?.close() }
        }

        override fun usingProxy(): Boolean = false
    }
}
