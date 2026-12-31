package space.nuvio.nativelegacy

import okhttp3.Dns
import okhttp3.OkHttpClient
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.ServerSocket
import java.net.URL
import java.util.concurrent.atomic.AtomicReference
import kotlin.concurrent.thread

class BestCineTvDohDnsTest {
    @After
    fun tearDown() {
        BestCineTvDohDns.setMode(BestCineTvDohDns.MODE_CLOUDFLARE)
    }

    @Test
    fun parsesCloudflareAndGoogleDohJsonAnswers() {
        val cfJson = """
            {"Status":0,"Answer":[
              {"name":"stream.example.test.","type":5,"TTL":300,"data":"edge.example.test."},
              {"name":"edge.example.test.","type":1,"TTL":300,"data":"104.21.45.10"},
              {"name":"edge.example.test.","type":1,"TTL":300,"data":"172.67.180.20"}
            ]}
        """.trimIndent()
        assertEquals(listOf("104.21.45.10", "172.67.180.20"), BestCineTvDohDns.parseDohJsonIps(cfJson))
    }

    @Test
    fun ignoresSinkholeAndLoopbackAnswers() {
        val sinkholeJson = """
            {"Status":0,"Answer":[
              {"name":"blocked.test.","type":1,"TTL":60,"data":"0.0.0.0"},
              {"name":"blocked.test.","type":1,"TTL":60,"data":"127.0.0.1"},
              {"name":"blocked.test.","type":1,"TTL":60,"data":"198.51.100.42"}
            ]}
        """.trimIndent()
        assertEquals(listOf("198.51.100.42"), BestCineTvDohDns.parseDohJsonIps(sinkholeJson))
    }

    @Test
    fun bypassesIpLiteralsAndLocalHosts() {
        assertTrue(BestCineTvDohDns.shouldBypassDoh("127.0.0.1"))
        assertTrue(BestCineTvDohDns.shouldBypassDoh("192.168.15.121"))
        assertTrue(BestCineTvDohDns.shouldBypassDoh("1.1.1.1"))
        assertTrue(BestCineTvDohDns.shouldBypassDoh("8.8.8.8"))
        assertTrue(BestCineTvDohDns.shouldBypassDoh("localhost"))
        assertTrue(BestCineTvDohDns.shouldBypassDoh("tv.local"))
        assertFalse(BestCineTvDohDns.shouldBypassDoh("cdn.example.test"))
        assertFalse(BestCineTvDohDns.shouldBypassDoh("api.example.test"))
    }

    @Test
    fun modeSwitchingMatchesNativeEnumValues() {
        BestCineTvDohDns.setMode(BestCineTvDohDns.MODE_CLOUDFLARE)
        assertEquals(0, BestCineTvDohDns.getMode())
        assertTrue(BestCineTvDohDns.isDohActive())

        BestCineTvDohDns.setMode(BestCineTvDohDns.MODE_GOOGLE)
        assertEquals(1, BestCineTvDohDns.getMode())
        assertTrue(BestCineTvDohDns.isDohActive())

        BestCineTvDohDns.setMode(BestCineTvDohDns.MODE_SYSTEM)
        assertEquals(2, BestCineTvDohDns.getMode())
        assertFalse(BestCineTvDohDns.isDohActive())

        // Valores invalidos normalizam para Cloudflare
        BestCineTvDohDns.setMode(99)
        assertEquals(0, BestCineTvDohDns.getMode())
    }

    @Test
    fun logicalUrlFallsBackToConnectionUrlWhenUntracked() {
        val original = URL("http://127.0.0.1:8080/video.mp4")
        val conn = original.openConnection() as HttpURLConnection
        assertEquals(original, BestCineTvDohDns.logicalUrl(conn))
    }

    @Test
    fun okHttpBackedConnectionPreservesHostnameAndManualRedirectsWithCustomDns() {
        val capturedHostHeader = AtomicReference<String>("")
        val capturedRangeHeader = AtomicReference<String>("")
        val server = ServerSocket(0, 5, InetAddress.getByName("127.0.0.1"))
        val port = server.localPort
        val worker = thread(start = true) {
            server.use { srv ->
                // 1a requisicao: 307 com Location + X-Stream-Single-Connection
                srv.accept().use { sock ->
                    val reader = BufferedReader(InputStreamReader(sock.getInputStream()))
                    while (true) {
                        val line = reader.readLine() ?: break
                        if (line.isEmpty()) break
                        if (line.startsWith("Host:", ignoreCase = true)) {
                            capturedHostHeader.set(line.substringAfter(':').trim())
                        }
                        if (line.startsWith("Range:", ignoreCase = true)) {
                            capturedRangeHeader.set(line.substringAfter(':').trim())
                        }
                    }
                    val resp = "HTTP/1.1 307 Temporary Redirect\r\n" +
                        "Location: http://cdn.example.test:$port/final.mp4\r\n" +
                        "X-Stream-Single-Connection: 1\r\n" +
                        "Content-Length: 0\r\n" +
                        "Connection: close\r\n\r\n"
                    sock.getOutputStream().write(resp.toByteArray())
                }
                // 2a requisicao: 206 Partial Content no destino final
                srv.accept().use { sock ->
                    val reader = BufferedReader(InputStreamReader(sock.getInputStream()))
                    while (true) {
                        val line = reader.readLine() ?: break
                        if (line.isEmpty()) break
                    }
                    val payload = "0123456789ABCDEF"
                    val resp = "HTTP/1.1 206 Partial Content\r\n" +
                        "Content-Range: bytes 0-15/1024\r\n" +
                        "Content-Length: ${payload.length}\r\n" +
                        "Connection: close\r\n\r\n" + payload
                    sock.getOutputStream().write(resp.toByteArray())
                }
            }
        }

        val fakeDohDns = Dns { hostname ->
            listOf(InetAddress.getByAddress(hostname, byteArrayOf(127, 0, 0, 1)))
        }
        val testClient = OkHttpClient.Builder().dns(fakeDohDns).build()

        // Teste 1: instanceFollowRedirects = false (como ParaleloDataSource usa)
        val c1 = BestCineTvDohDns.openOkHttpConnectionForTest(
            URL("http://stream.example.test:$port/r/token/video.mp4"),
            testClient
        )
        c1.instanceFollowRedirects = false
        c1.setRequestProperty("Range", "bytes=0-15")
        assertEquals(307, c1.responseCode)
        assertEquals("http://cdn.example.test:$port/final.mp4", c1.getHeaderField("Location"))
        assertEquals("1", c1.getHeaderField("X-Stream-Single-Connection"))
        assertEquals("stream.example.test:$port", capturedHostHeader.get())
        assertEquals("bytes=0-15", capturedRangeHeader.get())
        assertEquals("stream.example.test", BestCineTvDohDns.logicalUrl(c1).host)
        c1.disconnect()

        // Teste 2: 206 Partial Content com Content-Range e corpo
        val c2 = BestCineTvDohDns.openOkHttpConnectionForTest(
            URL("http://cdn.example.test:$port/final.mp4"),
            testClient
        )
        c2.instanceFollowRedirects = false
        c2.setRequestProperty("Range", "bytes=0-15")
        assertEquals(206, c2.responseCode)
        assertEquals("bytes 0-15/1024", c2.getHeaderField("Content-Range"))
        assertEquals(16L, c2.contentLengthLong)
        assertEquals("0123456789ABCDEF", c2.inputStream.bufferedReader().readText())
        assertEquals("cdn.example.test", BestCineTvDohDns.logicalUrl(c2).host)
        c2.disconnect()

        worker.join(3000)
    }
}
