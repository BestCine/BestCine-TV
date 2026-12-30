package space.nuvio.nativelegacy

import android.util.Log
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.okhttp.OkHttpDataSource
import okhttp3.ConnectionPool
import okhttp3.Dns
import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.IOException
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.Socket
import java.net.URL
import java.net.URLEncoder
import java.util.Collections
import java.util.WeakHashMap
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit
import javax.net.ssl.HostnameVerifier
import javax.net.ssl.HttpsURLConnection
import javax.net.ssl.SSLSocket
import javax.net.ssl.SSLSocketFactory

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
    private val logicalUrls = Collections.synchronizedMap(WeakHashMap<HttpURLConnection, URL>())

    // Cliente isolado para consultar 1.1.1.1 / 8.8.8.8 por IP literal (sem recursao de DNS).
    private val dohBootstrapClient: OkHttpClient by lazy {
        OkHttpClient.Builder()
            .connectTimeout(2500, TimeUnit.MILLISECONDS)
            .readTimeout(2500, TimeUnit.MILLISECONDS)
            .writeTimeout(2500, TimeUnit.MILLISECONDS)
            .followRedirects(false)
            .build()
    }

    private val sharedConnectionPool = ConnectionPool(12, 60, TimeUnit.SECONDS)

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
     * Abre uma HttpURLConnection usando o IP resolvido por DoH (Cloudflare/Google) sem tocar no
     * DNS da operadora — preservando o header `Host`, o TLS SNI e a verificacao de certificado
     * para o hostname original. Usado por ParaleloDataSource e NuvioActivity.httpPedir.
     */
    @Throws(IOException::class)
    fun openConnection(u: URL): HttpURLConnection {
        val proto = u.protocol.lowercase()
        val host = u.host.orEmpty().trim()
        if ((proto != "http" && proto != "https") || !isDohActive() || shouldBypassDoh(host)) {
            return u.openConnection() as HttpURLConnection
        }

        val resolvedIp = runCatching {
            val list = lookup(host)
            // Prefere IPv4 para maior compatibilidade com servidores Xtream/IPTV
            val preferred = list.firstOrNull { it.address.size == 4 } ?: list.firstOrNull()
            preferred?.hostAddress
        }.getOrNull()

        if (resolvedIp.isNullOrBlank()) {
            return u.openConnection() as HttpURLConnection
        }

        val urlHost = if (resolvedIp.contains(':') && !resolvedIp.startsWith('[')) "[$resolvedIp]" else resolvedIp
        val target = URL(proto, urlHost, u.port, u.file)
        val conn = target.openConnection() as HttpURLConnection
        val hostHeader = if (u.port > 0 && u.port != u.defaultPort) "$host:${u.port}" else host
        conn.setRequestProperty("Host", hostHeader)

        if (conn is HttpsURLConnection) {
            val delegate = HttpsURLConnection.getDefaultSSLSocketFactory()
            conn.sslSocketFactory = DohSniSslSocketFactory(delegate, host)
            conn.hostnameVerifier = HostnameVerifier { _, session ->
                HttpsURLConnection.getDefaultHostnameVerifier().verify(host, session)
            }
        }

        logicalUrls[conn] = u
        return conn
    }

    fun logicalUrl(c: HttpURLConnection): URL = logicalUrls[c] ?: c.url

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
     * SSLSocketFactory que envia o hostname real no TLS SNI mesmo quando a conexao TCP
     * foi aberta diretamente para o IP resolvido por DoH.
     */
    private class DohSniSslSocketFactory(
        private val delegate: SSLSocketFactory,
        private val sniHost: String,
    ) : SSLSocketFactory() {
        override fun getDefaultCipherSuites(): Array<String> = delegate.defaultCipherSuites
        override fun getSupportedCipherSuites(): Array<String> = delegate.supportedCipherSuites

        private fun wrapSni(socket: Socket): Socket {
            if (socket is SSLSocket) {
                runCatching {
                    val params = socket.sslParameters
                    params.serverNames = listOf(javax.net.ssl.SNIHostName(sniHost))
                    socket.sslParameters = params
                }
            }
            return socket
        }

        override fun createSocket(s: Socket, host: String, port: Int, autoClose: Boolean): Socket =
            wrapSni(delegate.createSocket(s, sniHost, port, autoClose))

        override fun createSocket(host: String, port: Int): Socket =
            wrapSni(delegate.createSocket(host, port))

        override fun createSocket(host: String, port: Int, localHost: InetAddress, localPort: Int): Socket =
            wrapSni(delegate.createSocket(host, port, localHost, localPort))

        override fun createSocket(host: InetAddress, port: Int): Socket =
            wrapSni(delegate.createSocket(host, port))

        override fun createSocket(address: InetAddress, port: Int, localAddress: InetAddress, localPort: Int): Socket =
            wrapSni(delegate.createSocket(address, port, localAddress, localPort))
    }
}
