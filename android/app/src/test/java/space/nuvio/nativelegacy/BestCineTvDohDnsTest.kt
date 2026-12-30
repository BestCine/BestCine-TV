package space.nuvio.nativelegacy

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.net.HttpURLConnection
import java.net.URL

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
}
