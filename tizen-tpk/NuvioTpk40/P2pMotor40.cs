// Motor P2P nativo 100% C# (MonoTorrent 2.0.7) EXCLUSIVO do NuvioTpk40 (Samsung Tizen 4.0 / 5.0 / 5.5).
//
// Por que em C# gerenciado no NuvioTpk40:
//   - Nas TVs 2018-2020 (Tizen 4.0/5.0/5.5), a UEP bloqueia dlopen() de .so em disco
//     e o carregador ELF proprio de Program40.cs nao suporta C++ / PT_TLS da libnuvio_engine.so.
//   - Bibliotecas .NET gerenciadas (MonoTorrent.dll, licenca MIT) rodam nativamente no
//     runtime .NET Core da TV sem bloqueio de UEP, sem depender de servidor externo.
//   - Pluga no mesmo contrato P2pmOps (src/p2pmotor.c) via nv_tpk40_p2p_registrar (#ifdef NV_TPK40),
//     mantendo Tizen 6+ (NuvioTpk60 / NuvioTpk65 / NuvioTpk / libnuvio.so) 100% intocado.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using MonoTorrent;
using MonoTorrent.Client;

namespace NuvioTpk
{
    static class P2pMotor40
    {
        // Codigos de evento identicos ao enum de src/p2pmotor.h
        const int P2PM_EV_OUTRO = 0;
        const int P2PM_EV_ADDED = 1;
        const int P2PM_EV_META = 2;
        const int P2PM_EV_ERRO = 3;
        const int P2PM_EV_PREPARADO = 4;
        const int P2PM_EV_REMOVIDO = 5;
        const int P2PM_EV_PARADO = 6;

        // Linux fallocate64 flags para liberar blocos atras do player em ext4 sem mudar o tamanho do arquivo
        const int FALLOC_FL_KEEP_SIZE = 0x01;
        const int FALLOC_FL_PUNCH_HOLE = 0x02;
        const int O_RDWR = 2;

        [DllImport("libc.so.6", EntryPoint = "open", SetLastError = true)]
        static extern int libc_open(string path, int flags, int mode);
        [DllImport("libc.so.6", EntryPoint = "close", SetLastError = true)]
        static extern int libc_close(int fd);
        [DllImport("libc.so.6", EntryPoint = "fallocate64", SetLastError = true)]
        static extern int libc_fallocate64(int fd, int mode, long offset, long len);

        // Assinaturas da ponte C (nv_tpk40_p2p_registrar em src/p2pmotor_motor.c)
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void RegistrarNativeDel(
            IntPtr versao, IntPtr criar, IntPtr destruir, IntPtr addMagnet,
            IntPtr poll, IntPtr qtdArquivos, IntPtr arquivo, IntPtr preparar,
            IntPtr pararStream, IntPtr remover, IntPtr stats);

        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void FnVersao(IntPtr outBuf, uint n);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnCriar(IntPtr dados, IntPtr cache, ulong ram, ulong disco, ulong uploadBps, ulong janela, out IntPtr motor);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void FnDestruir(IntPtr motor);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnAddMagnet(IntPtr motor, IntPtr magnet, out ulong rid);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnPoll(IntPtr motor, out int tipo, out ulong rid,
                            IntPtr tid, uint ntid, IntPtr sid, uint nsid,
                            IntPtr url, uint nurl, IntPtr msg, uint nmsg);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnQtdArquivos(IntPtr motor, IntPtr tid, out uint n);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnArquivo(IntPtr motor, IntPtr tid, uint idx, IntPtr path, uint np, out ulong tam);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnPreparar(IntPtr motor, IntPtr tid, uint idx, out ulong rid);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void FnPararStream(IntPtr motor, IntPtr sid);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void FnRemover(IntPtr motor, IntPtr tid);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate int FnStats(IntPtr motor, out ulong ramUsada, out ulong discoMotor,
                             out ulong baixandoBps, out ulong baixado, out uint pares,
                             out ulong janelaApagado, out ulong janelaRebaixadas, out int janelaSemSuporte);

        static RegistrarNativeDel registrarNative;

        // Mantem todos os delegates vivos pela vida do processo (o GC nunca pode coleta-los)
        static FnVersao cbVersao;
        static FnCriar cbCriar;
        static FnDestruir cbDestruir;
        static FnAddMagnet cbAddMagnet;
        static FnPoll cbPoll;
        static FnQtdArquivos cbQtdArquivos;
        static FnArquivo cbArquivo;
        static FnPreparar cbPreparar;
        static FnPararStream cbPararStream;
        static FnRemover cbRemover;
        static FnStats cbStats;

        static readonly ConcurrentDictionary<IntPtr, MotorInstancia> instancias =
            new ConcurrentDictionary<IntPtr, MotorInstancia>();
        static int proxHandleId;
        static int registrado;

        // Resolvido por Program40.LigaSimbolos (sem DllImport por soname: nao obriga libnuvio.so 6+ a exportar)
        public static void Ligar(Func<string, IntPtr> resolve)
        {
            if (resolve == null) return;
            IntPtr p = resolve("nv_tpk40_p2p_registrar");
            if (p != IntPtr.Zero)
                registrarNative = Marshal.GetDelegateForFunctionPointer<RegistrarNativeDel>(p);
        }

        public static void Registrar()
        {
            if (registrarNative == null) return;
            if (Interlocked.Exchange(ref registrado, 1) != 0) return;

            cbVersao = VersaoCb;
            cbCriar = CriarCb;
            cbDestruir = DestruirCb;
            cbAddMagnet = AddMagnetCb;
            cbPoll = PollCb;
            cbQtdArquivos = QtdArquivosCb;
            cbArquivo = ArquivoCb;
            cbPreparar = PrepararCb;
            cbPararStream = PararStreamCb;
            cbRemover = RemoverCb;
            cbStats = StatsCb;

            registrarNative(
                Marshal.GetFunctionPointerForDelegate(cbVersao),
                Marshal.GetFunctionPointerForDelegate(cbCriar),
                Marshal.GetFunctionPointerForDelegate(cbDestruir),
                Marshal.GetFunctionPointerForDelegate(cbAddMagnet),
                Marshal.GetFunctionPointerForDelegate(cbPoll),
                Marshal.GetFunctionPointerForDelegate(cbQtdArquivos),
                Marshal.GetFunctionPointerForDelegate(cbArquivo),
                Marshal.GetFunctionPointerForDelegate(cbPreparar),
                Marshal.GetFunctionPointerForDelegate(cbPararStream),
                Marshal.GetFunctionPointerForDelegate(cbRemover),
                Marshal.GetFunctionPointerForDelegate(cbStats));
            Log("callbacks P2P registrados no NuvioTpk40");
        }

        public static void Encerrar()
        {
            foreach (var kv in instancias)
            {
                if (instancias.TryRemove(kv.Key, out MotorInstancia inst))
                {
                    try { inst.Dispose(); } catch { }
                }
            }
        }

        // ======================== CALLBACKS C ========================

        static void VersaoCb(IntPtr outBuf, uint n)
        {
            WriteUtf8(outBuf, n, "MonoTorrent 2.0.7 (Tizen 4/5)");
        }

        static int CriarCb(IntPtr dados, IntPtr cache, ulong ram, ulong disco, ulong uploadBps, ulong janela, out IntPtr motor)
        {
            motor = IntPtr.Zero;
            try
            {
                string dadosDir = ReadUtf8(dados);
                string cacheDir = ReadUtf8(cache);
                if (string.IsNullOrEmpty(cacheDir)) cacheDir = dadosDir;
                if (string.IsNullOrEmpty(cacheDir)) return -1;

                Directory.CreateDirectory(cacheDir);
                var inst = new MotorInstancia(dadosDir, cacheDir, ram, disco, uploadBps, janela);
                IntPtr handle = (IntPtr)Interlocked.Increment(ref proxHandleId);
                if (handle == IntPtr.Zero) handle = (IntPtr)Interlocked.Increment(ref proxHandleId);
                instancias[handle] = inst;
                motor = handle;
                return 0;
            }
            catch (Exception e)
            {
                Log("criar falhou: " + e.GetType().Name + ": " + e.Message);
                return -1;
            }
        }

        static void DestruirCb(IntPtr motor)
        {
            try
            {
                if (instancias.TryRemove(motor, out MotorInstancia inst))
                    inst.Dispose();
            }
            catch (Exception e)
            {
                Log("destruir erro: " + e.Message);
            }
        }

        static int AddMagnetCb(IntPtr motor, IntPtr magnet, out ulong rid)
        {
            rid = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return -1;
                string uri = ReadUtf8(magnet);
                return inst.AddMagnet(uri, out rid);
            }
            catch (Exception e)
            {
                Log("add_magnet erro: " + e.Message);
                return -1;
            }
        }

        static int PollCb(IntPtr motor, out int tipo, out ulong rid,
                          IntPtr tid, uint ntid, IntPtr sid, uint nsid,
                          IntPtr url, uint nurl, IntPtr msg, uint nmsg)
        {
            tipo = 0;
            rid = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return 0;
                if (!inst.TryDequeueEvent(out EventoItem ev)) return 0;
                tipo = ev.Tipo;
                rid = ev.Rid;
                WriteUtf8(tid, ntid, ev.Tid);
                WriteUtf8(sid, nsid, ev.Sid);
                WriteUtf8(url, nurl, ev.Url);
                WriteUtf8(msg, nmsg, ev.Msg);
                return 1;
            }
            catch
            {
                return 0;
            }
        }

        static int QtdArquivosCb(IntPtr motor, IntPtr tid, out uint n)
        {
            n = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return -1;
                return inst.QtdArquivos(ReadUtf8(tid), out n);
            }
            catch
            {
                return -1;
            }
        }

        static int ArquivoCb(IntPtr motor, IntPtr tid, uint idx, IntPtr path, uint np, out ulong tam)
        {
            tam = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return -1;
                if (inst.Arquivo(ReadUtf8(tid), idx, out string p, out tam) != 0) return -1;
                WriteUtf8(path, np, p);
                return 0;
            }
            catch
            {
                return -1;
            }
        }

        static int PrepararCb(IntPtr motor, IntPtr tid, uint idx, out ulong rid)
        {
            rid = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return -1;
                return inst.Preparar(ReadUtf8(tid), idx, out rid);
            }
            catch (Exception e)
            {
                Log("preparar erro: " + e.Message);
                return -1;
            }
        }

        static void PararStreamCb(IntPtr motor, IntPtr sid)
        {
            try
            {
                if (instancias.TryGetValue(motor, out MotorInstancia inst))
                    inst.PararStream(ReadUtf8(sid));
            }
            catch { }
        }

        static void RemoverCb(IntPtr motor, IntPtr tid)
        {
            try
            {
                if (instancias.TryGetValue(motor, out MotorInstancia inst))
                    inst.Remover(ReadUtf8(tid));
            }
            catch { }
        }

        static int StatsCb(IntPtr motor, out ulong ramUsada, out ulong discoMotor,
                           out ulong baixandoBps, out ulong baixado, out uint pares,
                           out ulong janelaApagado, out ulong janelaRebaixadas, out int janelaSemSuporte)
        {
            ramUsada = discoMotor = baixandoBps = baixado = janelaApagado = janelaRebaixadas = 0;
            pares = 0;
            janelaSemSuporte = 0;
            try
            {
                if (!instancias.TryGetValue(motor, out MotorInstancia inst)) return -1;
                inst.ObterStats(out ramUsada, out discoMotor, out baixandoBps, out baixado,
                                out pares, out janelaApagado, out janelaRebaixadas, out janelaSemSuporte);
                return 0;
            }
            catch
            {
                return -1;
            }
        }

        // ======================== INSTANCIA DO MOTOR ========================

        sealed class EventoItem
        {
            public int Tipo;
            public ulong Rid;
            public string Tid;
            public string Sid;
            public string Url;
            public string Msg;
        }

        sealed class ActiveStreamState : IDisposable
        {
            public readonly string Sid;
            public readonly string Tid;
            public readonly TorrentManager Manager;
            public readonly ITorrentFileInfo File;
            public readonly Stream Stream;
            public readonly long Length;
            public readonly string ContentType;
            public readonly CancellationTokenSource StreamCts = new CancellationTokenSource();
            public readonly SemaphoreSlim ReadLock = new SemaphoreSlim(1, 1);

            readonly object readerGate = new object();
            CancellationTokenSource activeReaderCts;

            public long LastReadPos;
            public bool[] PunchedPieces;
            public long JanelaApagado;
            public bool DownloadThrottled;
            int disposed;

            public ActiveStreamState(string sid, string tid, TorrentManager manager, ITorrentFileInfo file, Stream stream)
            {
                Sid = sid;
                Tid = tid;
                Manager = manager;
                File = file;
                Stream = stream;
                Length = file.Length;
                ContentType = GuessContentType(file.Path);
                int pieceCount = Math.Max(1, file.EndPieceIndex - file.StartPieceIndex + 1);
                PunchedPieces = new bool[pieceCount];
            }

            // Cancela qualquer leitor HTTP anterior para que um seek/probe novo tome posse imediatamente
            public CancellationTokenSource BeginReader()
            {
                CancellationTokenSource novo = CancellationTokenSource.CreateLinkedTokenSource(StreamCts.Token);
                CancellationTokenSource velho;
                lock (readerGate)
                {
                    velho = activeReaderCts;
                    activeReaderCts = novo;
                }
                if (velho != null)
                {
                    try { velho.Cancel(); } catch { }
                }
                return novo;
            }

            public void EndReader(CancellationTokenSource cts)
            {
                lock (readerGate)
                {
                    if (ReferenceEquals(activeReaderCts, cts))
                        activeReaderCts = null;
                }
                try { cts.Dispose(); } catch { }
            }

            public void Dispose()
            {
                if (Interlocked.Exchange(ref disposed, 1) != 0) return;
                try { StreamCts.Cancel(); } catch { }
                CancellationTokenSource velho;
                lock (readerGate)
                {
                    velho = activeReaderCts;
                    activeReaderCts = null;
                }
                if (velho != null) { try { velho.Cancel(); } catch { } }
                try { Stream.Dispose(); } catch { }
                try { ReadLock.Dispose(); } catch { }
                try { StreamCts.Dispose(); } catch { }
            }
        }

        sealed class MotorInstancia : IDisposable
        {
            const int MAX_CONEXOES_TV = 48;
            const int MAX_HALF_OPEN_TV = 16;
            const int MAX_UPLOAD_TV = 128 * 1024;          // 128 KB/s max upload na TV
            const long READ_AHEAD_HIGH_BYTES = 48L << 20;  // pausa aceleracao se > 48 MB na frente do player
            const long READ_AHEAD_LOW_BYTES = 24L << 20;   // retoma velocidade total abaixo de 24 MB
            const long HEAD_KEEP_BYTES = 8L << 20;         // preserva cabecalho (MP4/MKV)
            const long TAIL_KEEP_BYTES = 8L << 20;         // preserva moov/Cues no fim do arquivo
            const long BEHIND_KEEP_BYTES = 48L << 20;      // preserva 48 MB atras do player para seek curto

            // Trackers publicos rapidos (UDP + HTTP/HTTPS) adicionados como reforco
            // ao magnet para acelerar descoberta de peers TCP na Tizen 4/5.5.
            static readonly string[] TRACKERS_REFORCO_TV = new[]
            {
                "udp://tracker.opentrackr.org:1337/announce",
                "http://tracker.opentrackr.org:1337/announce",
                "udp://open.stealth.si:80/announce",
                "udp://tracker.torrent.eu.org:451/announce",
                "udp://exodus.desync.com:6969/announce",
                "udp://open.demonii.com:1337/announce",
                "https://tracker.tamersunion.org:443/announce",
                "http://tracker.bt4g.com:2095/announce",
            };

            static string EnriquecerMagnetComTrackers(string magnetUri)
            {
                if (string.IsNullOrWhiteSpace(magnetUri)) return magnetUri;
                var sb = new StringBuilder(magnetUri, magnetUri.Length + 512);
                foreach (string tr in TRACKERS_REFORCO_TV)
                {
                    string esc = Uri.EscapeDataString(tr);
                    if (magnetUri.IndexOf(tr, StringComparison.OrdinalIgnoreCase) >= 0 ||
                        magnetUri.IndexOf(esc, StringComparison.OrdinalIgnoreCase) >= 0)
                        continue;
                    sb.Append("&tr=").Append(esc);
                }
                return sb.ToString();
            }

            readonly string cacheDir;
            readonly ulong maxUploadBps;
            readonly ulong janelaBytes;
            readonly bool punchHoleOk;
            readonly ClientEngine engine;
            readonly TcpListener httpListener;
            readonly int httpPort;
            readonly CancellationTokenSource engineCts = new CancellationTokenSource();
            readonly ConcurrentQueue<EventoItem> eventos = new ConcurrentQueue<EventoItem>();
            readonly ConcurrentDictionary<string, TorrentManager> torrents =
                new ConcurrentDictionary<string, TorrentManager>(StringComparer.OrdinalIgnoreCase);
            readonly ConcurrentDictionary<string, CancellationTokenSource> metaCtsMap =
                new ConcurrentDictionary<string, CancellationTokenSource>(StringComparer.OrdinalIgnoreCase);
            readonly object streamGate = new object();

            ActiveStreamState currentStream;
            long ridSeq;
            int disposed;
            int maintenanceRunning;

            public MotorInstancia(string dadosDir, string cacheDir, ulong ram, ulong disco, ulong uploadBps, ulong janela)
            {
                this.cacheDir = cacheDir;
                maxUploadBps = uploadBps > 0 ? Math.Min(uploadBps, (ulong)MAX_UPLOAD_TV) : (ulong)MAX_UPLOAD_TV;
                janelaBytes = janela;
                punchHoleOk = ProbePunchHole(cacheDir);

                int diskCache = (int)Math.Min(Math.Max(ram, 4UL << 20), 8UL << 20);
                var sb = new EngineSettingsBuilder
                {
                    CacheDirectory = cacheDir,
                    AllowPortForwarding = false,
                    AllowLocalPeerDiscovery = false,
                    AutoSaveLoadDhtCache = true,
                    AutoSaveLoadFastResume = false,
                    AutoSaveLoadMagnetLinkMetadata = true,
                    ListenPort = 0,
                    DhtPort = 0,
                    DiskCacheBytes = diskCache,
                    MaximumConnections = MAX_CONEXOES_TV,
                    MaximumHalfOpenConnections = MAX_HALF_OPEN_TV,
                    MaximumOpenFiles = 8,
                    MaximumUploadSpeed = (int)maxUploadBps,
                };
                engine = new ClientEngine(sb.ToSettings());

                httpListener = new TcpListener(IPAddress.Loopback, 0);
                httpListener.Start(16);
                httpPort = ((IPEndPoint)httpListener.LocalEndpoint).Port;
                Task.Run(() => AcceptLoopAsync(engineCts.Token));

                Log($"instancia iniciada em 127.0.0.1:{httpPort} (ramCache={diskCache >> 20}MB, janela={janela >> 20}MB, punchHole={punchHoleOk})");
            }

            void Enqueue(EventoItem ev)
            {
                if (Volatile.Read(ref disposed) != 0) return;
                eventos.Enqueue(ev);
            }

            public bool TryDequeueEvent(out EventoItem ev) => eventos.TryDequeue(out ev);

            public int AddMagnet(string magnetUri, out ulong rid)
            {
                rid = 0;
                if (Volatile.Read(ref disposed) != 0) return -1;
                if (string.IsNullOrWhiteSpace(magnetUri)) return -1;
                string enrichedUri = EnriquecerMagnetComTrackers(magnetUri);
                if (!MagnetLink.TryParse(enrichedUri, out MagnetLink link) &&
                    !MagnetLink.TryParse(magnetUri, out link))
                {
                    Log("magnet invalido");
                    return -1;
                }

                ulong myRid = (ulong)Interlocked.Increment(ref ridSeq);
                rid = myRid;
                string tid = link.InfoHash.ToHex().ToLowerInvariant();
                var metaCts = CancellationTokenSource.CreateLinkedTokenSource(engineCts.Token);
                if (metaCtsMap.TryRemove(tid, out CancellationTokenSource oldCts))
                {
                    try { oldCts.Cancel(); oldCts.Dispose(); } catch { }
                }
                metaCtsMap[tid] = metaCts;

                Task.Run(async () =>
                {
                    try
                    {
                        TorrentManager mgr;
                        if (!torrents.TryGetValue(tid, out mgr))
                        {
                            var tsb = new TorrentSettingsBuilder
                            {
                                AllowDht = true,
                                AllowPeerExchange = true,
                                AllowInitialSeeding = false,
                                CreateContainingDirectory = false,
                                MaximumConnections = MAX_CONEXOES_TV,
                                MaximumUploadSpeed = (int)maxUploadBps,
                                UploadSlots = 2,
                            };
                            string saveDir = Path.Combine(cacheDir, tid);
                            Directory.CreateDirectory(saveDir);
                            mgr = await engine.AddStreamingAsync(link, saveDir, tsb.ToSettings()).ConfigureAwait(false);
                            torrents[tid] = mgr;
                        }

                        Enqueue(new EventoItem { Tipo = P2PM_EV_ADDED, Rid = myRid, Tid = tid });

                        if (mgr.State == TorrentState.Stopped || mgr.State == TorrentState.Paused)
                            await mgr.StartAsync().ConfigureAwait(false);

                        if (!mgr.HasMetadata)
                            await mgr.WaitForMetadataAsync(metaCts.Token).ConfigureAwait(false);

                        if (metaCts.IsCancellationRequested || Volatile.Read(ref disposed) != 0) return;

                        // Desativa download de todos os arquivos ate o player escolher o video alvo
                        foreach (var f in mgr.Files)
                        {
                            try { await mgr.SetFilePriorityAsync(f, Priority.DoNotDownload).ConfigureAwait(false); }
                            catch { }
                        }

                        Enqueue(new EventoItem { Tipo = P2PM_EV_META, Rid = 0, Tid = tid });
                    }
                    catch (OperationCanceledException)
                    {
                    }
                    catch (Exception ex)
                    {
                        Log("add_magnet async erro: " + ex.GetType().Name + ": " + ex.Message);
                        Enqueue(new EventoItem { Tipo = P2PM_EV_ERRO, Rid = myRid, Tid = tid, Msg = ex.Message });
                    }
                });

                return 0;
            }

            public int QtdArquivos(string tid, out uint n)
            {
                n = 0;
                if (!torrents.TryGetValue(tid, out TorrentManager mgr) || !mgr.HasMetadata) return -1;
                n = (uint)mgr.Files.Count;
                return 0;
            }

            public int Arquivo(string tid, uint idx, out string path, out ulong tam)
            {
                path = "";
                tam = 0;
                if (!torrents.TryGetValue(tid, out TorrentManager mgr) || !mgr.HasMetadata) return -1;
                if (idx >= mgr.Files.Count) return -1;
                var f = mgr.Files[(int)idx];
                path = f.Path ?? "";
                tam = (ulong)Math.Max(0L, f.Length);
                return 0;
            }

            public int Preparar(string tid, uint idx, out ulong rid)
            {
                rid = 0;
                if (Volatile.Read(ref disposed) != 0) return -1;
                if (!torrents.TryGetValue(tid, out TorrentManager mgr) || !mgr.HasMetadata) return -1;
                if (idx >= mgr.Files.Count) return -1;

                ulong myRid = (ulong)Interlocked.Increment(ref ridSeq);
                rid = myRid;
                string sid = "s" + myRid;
                var targetFile = mgr.Files[(int)idx];

                Task.Run(async () =>
                {
                    try
                    {
                        FecharStreamAtual(null);

                        for (int i = 0; i < mgr.Files.Count; i++)
                        {
                            Priority prio = (i == (int)idx) ? Priority.Normal : Priority.DoNotDownload;
                            try { await mgr.SetFilePriorityAsync(mgr.Files[i], prio).ConfigureAwait(false); }
                            catch { }
                        }

                        // Garante velocidade sem estrangulamento no inicio
                        try
                        {
                            var sb = new TorrentSettingsBuilder(mgr.Settings) { MaximumDownloadSpeed = 0 };
                            await mgr.UpdateSettingsAsync(sb.ToSettings()).ConfigureAwait(false);
                        }
                        catch { }

                        // prebuffer: false -> retorna de imediato para o sondaReal() de p2pmotor.c
                        // fazer a prova dos primeiros 64 KB com cancelamento instantaneo
                        Stream s = await mgr.StreamProvider.CreateStreamAsync(targetFile, false, engineCts.Token).ConfigureAwait(false);
                        var state = new ActiveStreamState(sid, tid, mgr, targetFile, s);

                        lock (streamGate)
                        {
                            if (Volatile.Read(ref disposed) != 0)
                            {
                                state.Dispose();
                                return;
                            }
                            currentStream = state;
                        }

                        string ext = Path.GetExtension(targetFile.Path);
                        if (string.IsNullOrEmpty(ext) || ext.Length > 8) ext = ".mp4";
                        string url = $"http://127.0.0.1:{httpPort}/stream/{sid}/video{ext}";
                        Enqueue(new EventoItem { Tipo = P2PM_EV_PREPARADO, Rid = myRid, Tid = tid, Sid = sid, Url = url });
                    }
                    catch (OperationCanceledException)
                    {
                    }
                    catch (Exception ex)
                    {
                        Log("preparar async erro: " + ex.GetType().Name + ": " + ex.Message);
                        Enqueue(new EventoItem { Tipo = P2PM_EV_ERRO, Rid = myRid, Tid = tid, Sid = sid, Msg = ex.Message });
                    }
                });

                return 0;
            }

            public void PararStream(string sid)
            {
                FecharStreamAtual(sid);
            }

            void FecharStreamAtual(string sidFiltro)
            {
                ActiveStreamState old = null;
                lock (streamGate)
                {
                    if (currentStream != null && (string.IsNullOrEmpty(sidFiltro) || currentStream.Sid == sidFiltro))
                    {
                        old = currentStream;
                        currentStream = null;
                    }
                }
                if (old != null)
                {
                    try { old.Dispose(); } catch { }
                }
            }

            public void Remover(string tid)
            {
                if (string.IsNullOrEmpty(tid)) return;
                if (metaCtsMap.TryRemove(tid, out CancellationTokenSource cts))
                {
                    try { cts.Cancel(); cts.Dispose(); } catch { }
                }

                ActiveStreamState cur;
                lock (streamGate) { cur = currentStream; }
                if (cur != null && string.Equals(cur.Tid, tid, StringComparison.OrdinalIgnoreCase))
                    FecharStreamAtual(cur.Sid);

                if (torrents.TryRemove(tid, out TorrentManager mgr))
                {
                    try
                    {
                        mgr.StopAsync(TimeSpan.FromSeconds(2)).GetAwaiter().GetResult();
                    }
                    catch { }
                    try
                    {
                        engine.RemoveAsync(mgr, RemoveMode.CacheDataAndDownloadedData).GetAwaiter().GetResult();
                    }
                    catch { }
                    TryDeleteDir(Path.Combine(cacheDir, tid));
                }
            }

            public void ObterStats(out ulong ramUsada, out ulong discoMotor, out ulong baixandoBps,
                                   out ulong baixado, out uint pares, out ulong janelaApagado,
                                   out ulong janelaRebaixadas, out int janelaSemSuporte)
            {
                ramUsada = 0;
                discoMotor = 0;
                baixandoBps = 0;
                baixado = 0;
                pares = 0;
                janelaApagado = 0;
                janelaRebaixadas = 0;
                janelaSemSuporte = punchHoleOk ? 0 : 1;

                if (Volatile.Read(ref disposed) != 0) return;

                try { ramUsada = (ulong)Math.Max(0L, engine.DiskManager.CacheBytesUsed); } catch { }
                try { baixandoBps = (ulong)Math.Max(0L, engine.TotalDownloadSpeed); } catch { }

                int totalPeers = 0;
                long totalDown = 0;
                foreach (var kv in torrents)
                {
                    try
                    {
                        totalPeers += Math.Max(0, kv.Value.OpenConnections);
                        totalDown += Math.Max(0L, kv.Value.Monitor.DataBytesDownloaded);
                    }
                    catch { }
                }
                pares = (uint)totalPeers;
                baixado = (ulong)totalDown;

                ActiveStreamState st;
                lock (streamGate) { st = currentStream; }
                if (st != null)
                {
                    janelaApagado = (ulong)Math.Max(0L, Volatile.Read(ref st.JanelaApagado));
                    discoMotor = baixado > janelaApagado ? (baixado - janelaApagado) : 0;

                    // Manutencao em background (read-ahead throttle + janela PUNCH_HOLE) sem travar a vigia
                    if (Interlocked.CompareExchange(ref maintenanceRunning, 1, 0) == 0)
                    {
                        Task.Run(async () =>
                        {
                            try { await ManterJanelaAsync(st).ConfigureAwait(false); }
                            catch { }
                            finally { Interlocked.Exchange(ref maintenanceRunning, 0); }
                        });
                    }
                }
                else
                {
                    discoMotor = baixado;
                }
            }

            async Task ManterJanelaAsync(ActiveStreamState st)
            {
                if (Volatile.Read(ref disposed) != 0) return;
                var mgr = st.Manager;
                var bf = mgr.Bitfield;
                int pieceLen = mgr.PieceLength;
                if (bf == null || pieceLen <= 0) return;

                long readPos = Volatile.Read(ref st.LastReadPos);
                long fileAbsPos = st.File.OffsetInTorrent + readPos;
                int playPiece = (int)Math.Max(st.File.StartPieceIndex,
                    Math.Min(st.File.EndPieceIndex, fileAbsPos / pieceLen));

                // 1) Read-ahead throttle: mede quantos bytes ja estao baixados a frente do player
                long aheadBytes = 0;
                int maxCheck = Math.Min(st.File.EndPieceIndex, playPiece + (int)((READ_AHEAD_HIGH_BYTES * 2) / pieceLen) + 4);
                for (int p = playPiece; p <= maxCheck; p++)
                {
                    if (p >= 0 && p < bf.Length && bf[p])
                        aheadBytes += pieceLen;
                }

                if (!st.DownloadThrottled && aheadBytes >= READ_AHEAD_HIGH_BYTES)
                {
                    st.DownloadThrottled = true;
                    var sb = new TorrentSettingsBuilder(mgr.Settings) { MaximumDownloadSpeed = 16384 };
                    await mgr.UpdateSettingsAsync(sb.ToSettings()).ConfigureAwait(false);
                }
                else if (st.DownloadThrottled && aheadBytes <= READ_AHEAD_LOW_BYTES)
                {
                    st.DownloadThrottled = false;
                    var sb = new TorrentSettingsBuilder(mgr.Settings) { MaximumDownloadSpeed = 0 };
                    await mgr.UpdateSettingsAsync(sb.ToSettings()).ConfigureAwait(false);
                }

                // 2) Janela de disco com fallocate(PUNCH_HOLE): so entra se arquivo > janela e proximo do limite
                if (!punchHoleOk || janelaBytes == 0 || (ulong)st.Length <= janelaBytes) return;
                long baixadoAtual = mgr.Monitor.DataBytesDownloaded - Volatile.Read(ref st.JanelaApagado);
                if (baixadoAtual < (long)(janelaBytes * 60UL / 100UL)) return;

                long minPunchOff = HEAD_KEEP_BYTES;
                long maxPunchOff = Math.Min(readPos - BEHIND_KEEP_BYTES, st.Length - TAIL_KEEP_BYTES);
                if (maxPunchOff <= minPunchOff + pieceLen) return;

                string fullPath = st.File.FullPath;
                if (string.IsNullOrEmpty(fullPath) || !File.Exists(fullPath)) return;

                int fd = libc_open(fullPath, O_RDWR, 0);
                if (fd < 0) return;
                try
                {
                    int firstRel = (int)((minPunchOff + pieceLen - 1) / pieceLen);
                    int lastRel = (int)(maxPunchOff / pieceLen) - 1;
                    for (int rel = firstRel; rel <= lastRel && rel < st.PunchedPieces.Length; rel++)
                    {
                        if (st.PunchedPieces[rel]) continue;
                        int absPiece = st.File.StartPieceIndex + rel;
                        if (absPiece < 0 || absPiece >= bf.Length || !bf[absPiece]) continue;
                        long off = (long)rel * pieceLen;
                        long len = Math.Min(pieceLen, st.Length - off);
                        if (off < minPunchOff || off + len > maxPunchOff || len <= 0) continue;

                        if (libc_fallocate64(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, off, len) == 0)
                        {
                            st.PunchedPieces[rel] = true;
                            Interlocked.Add(ref st.JanelaApagado, len);
                        }
                    }
                }
                finally
                {
                    libc_close(fd);
                }
            }

            // ======================== SERVIDOR HTTP/1.1 RANGE ========================

            async Task AcceptLoopAsync(CancellationToken ct)
            {
                while (!ct.IsCancellationRequested)
                {
                    TcpClient client;
                    try
                    {
                        client = await httpListener.AcceptTcpClientAsync().ConfigureAwait(false);
                    }
                    catch
                    {
                        break;
                    }
                    _ = Task.Run(() => HandleClientAsync(client, ct));
                }
            }

            async Task HandleClientAsync(TcpClient client, CancellationToken engineCt)
            {
                using (client)
                {
                    client.NoDelay = true;
                    using (NetworkStream net = client.GetStream())
                    {
                        string headerBlock = await ReadHttpHeadersAsync(net, engineCt).ConfigureAwait(false);
                        if (string.IsNullOrEmpty(headerBlock)) return;

                        string[] lines = headerBlock.Split(new[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries);
                        if (lines.Length == 0) return;
                        string[] reqParts = lines[0].Split(' ');
                        if (reqParts.Length < 2) return;

                        string method = reqParts[0].ToUpperInvariant();
                        string path = reqParts[1];
                        int qIdx = path.IndexOf('?');
                        if (qIdx >= 0) path = path.Substring(0, qIdx);

                        if (method != "GET" && method != "HEAD")
                        {
                            await SendSimpleStatusAsync(net, 405, "Method Not Allowed").ConfigureAwait(false);
                            return;
                        }

                        // Espera /stream/<sid>/...
                        string sid = ExtractSid(path);
                        ActiveStreamState st;
                        lock (streamGate) { st = currentStream; }
                        if (st == null || string.IsNullOrEmpty(sid) || st.Sid != sid)
                        {
                            await SendSimpleStatusAsync(net, 404, "Not Found").ConfigureAwait(false);
                            return;
                        }

                        long total = st.Length;
                        string rangeHeader = null;
                        for (int i = 1; i < lines.Length; i++)
                        {
                            if (lines[i].StartsWith("Range:", StringComparison.OrdinalIgnoreCase))
                            {
                                rangeHeader = lines[i].Substring(6).Trim();
                                break;
                            }
                        }

                        long start = 0;
                        long end = total > 0 ? total - 1 : 0;
                        bool isRange = false;
                        if (!string.IsNullOrEmpty(rangeHeader))
                        {
                            if (!TryParseRange(rangeHeader, total, out start, out end))
                            {
                                string resp416 =
                                    "HTTP/1.1 416 Range Not Satisfiable\r\n" +
                                    "Content-Range: bytes */" + total + "\r\n" +
                                    "Content-Length: 0\r\n" +
                                    "Connection: close\r\n\r\n";
                                byte[] b416 = Encoding.ASCII.GetBytes(resp416);
                                await net.WriteAsync(b416, 0, b416.Length, engineCt).ConfigureAwait(false);
                                return;
                            }
                            isRange = true;
                        }

                        long contentLen = total > 0 ? (end - start + 1) : 0;
                        var sb = new StringBuilder();
                        sb.Append(isRange ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n");
                        sb.Append("Content-Type: ").Append(st.ContentType).Append("\r\n");
                        sb.Append("Accept-Ranges: bytes\r\n");
                        if (isRange)
                            sb.Append("Content-Range: bytes ").Append(start).Append('-').Append(end).Append('/').Append(total).Append("\r\n");
                        sb.Append("Content-Length: ").Append(contentLen).Append("\r\n");
                        sb.Append("Connection: close\r\n\r\n");

                        byte[] hdrBytes = Encoding.ASCII.GetBytes(sb.ToString());
                        await net.WriteAsync(hdrBytes, 0, hdrBytes.Length, engineCt).ConfigureAwait(false);
                        if (method == "HEAD" || contentLen <= 0) return;

                        CancellationTokenSource readerCts = st.BeginReader();
                        bool acquired = false;
                        try
                        {
                            await st.ReadLock.WaitAsync(readerCts.Token).ConfigureAwait(false);
                            acquired = true;

                            // Se o download estava desacelerado e o player deu seek, libera velocidade ja
                            if (st.DownloadThrottled)
                            {
                                st.DownloadThrottled = false;
                                _ = Task.Run(async () =>
                                {
                                    try
                                    {
                                        var tsb = new TorrentSettingsBuilder(st.Manager.Settings) { MaximumDownloadSpeed = 0 };
                                        await st.Manager.UpdateSettingsAsync(tsb.ToSettings()).ConfigureAwait(false);
                                    }
                                    catch { }
                                });
                            }

                            st.Stream.Seek(start, SeekOrigin.Begin);
                            byte[] buf = new byte[65536];
                            long remaining = contentLen;
                            long curPos = start;

                            while (remaining > 0 && !readerCts.IsCancellationRequested)
                            {
                                int toRead = (int)Math.Min(buf.Length, remaining);
                                int got = await st.Stream.ReadAsync(buf, 0, toRead, readerCts.Token).ConfigureAwait(false);
                                if (got <= 0) break;

                                await net.WriteAsync(buf, 0, got, readerCts.Token).ConfigureAwait(false);
                                remaining -= got;
                                curPos += got;
                                // Ignora probes de fim de arquivo (moov atom) ao atualizar o cursor principal
                                if (curPos < total - TAIL_KEEP_BYTES || start == 0)
                                    Interlocked.Exchange(ref st.LastReadPos, curPos);
                            }
                        }
                        catch (OperationCanceledException) { }
                        catch (IOException) { }
                        catch (SocketException) { }
                        catch (ObjectDisposedException) { }
                        finally
                        {
                            if (acquired) { try { st.ReadLock.Release(); } catch { } }
                            st.EndReader(readerCts);
                        }
                    }
                }
            }

            static async Task<string> ReadHttpHeadersAsync(NetworkStream net, CancellationToken ct)
            {
                byte[] buf = new byte[8192];
                int total = 0;
                while (total < buf.Length)
                {
                    int n;
                    try { n = await net.ReadAsync(buf, total, buf.Length - total, ct).ConfigureAwait(false); }
                    catch { return null; }
                    if (n <= 0) return null;
                    total += n;
                    if (total >= 4)
                    {
                        for (int i = Math.Max(0, total - n - 3); i <= total - 4; i++)
                        {
                            if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n')
                                return Encoding.ASCII.GetString(buf, 0, i);
                        }
                    }
                }
                return null;
            }

            static async Task SendSimpleStatusAsync(NetworkStream net, int code, string reason)
            {
                byte[] b = Encoding.ASCII.GetBytes($"HTTP/1.1 {code} {reason}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                try { await net.WriteAsync(b, 0, b.Length).ConfigureAwait(false); } catch { }
            }

            static string ExtractSid(string path)
            {
                if (string.IsNullOrEmpty(path) || !path.StartsWith("/stream/", StringComparison.Ordinal)) return null;
                string rest = path.Substring(8);
                int slash = rest.IndexOf('/');
                return slash > 0 ? rest.Substring(0, slash) : rest;
            }

            static bool TryParseRange(string header, long total, out long start, out long end)
            {
                start = 0;
                end = total - 1;
                if (total <= 0) return false;
                if (!header.StartsWith("bytes=", StringComparison.OrdinalIgnoreCase)) return false;
                string spec = header.Substring(6).Trim();
                int comma = spec.IndexOf(',');
                if (comma >= 0) spec = spec.Substring(0, comma).Trim();
                int dash = spec.IndexOf('-');
                if (dash < 0) return false;

                string sPart = spec.Substring(0, dash).Trim();
                string ePart = spec.Substring(dash + 1).Trim();
                if (sPart.Length == 0)
                {
                    if (!long.TryParse(ePart, out long suffix) || suffix <= 0) return false;
                    start = Math.Max(0, total - suffix);
                    end = total - 1;
                    return true;
                }
                if (!long.TryParse(sPart, out start) || start < 0 || start >= total) return false;
                if (ePart.Length == 0)
                {
                    end = total - 1;
                    return true;
                }
                if (!long.TryParse(ePart, out end) || end < start) return false;
                if (end >= total) end = total - 1;
                return true;
            }

            static bool ProbePunchHole(string dir)
            {
                string tmp = Path.Combine(dir, ".punch_probe");
                try
                {
                    File.WriteAllBytes(tmp, new byte[8192]);
                    int fd = libc_open(tmp, O_RDWR, 0);
                    if (fd < 0) return false;
                    try
                    {
                        return libc_fallocate64(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, 0, 4096) == 0;
                    }
                    finally
                    {
                        libc_close(fd);
                    }
                }
                catch
                {
                    return false;
                }
                finally
                {
                    try { if (File.Exists(tmp)) File.Delete(tmp); } catch { }
                }
            }

            public void Dispose()
            {
                if (Interlocked.Exchange(ref disposed, 1) != 0) return;
                try { engineCts.Cancel(); } catch { }
                try { httpListener.Stop(); } catch { }
                FecharStreamAtual(null);

                foreach (var kv in metaCtsMap)
                {
                    try { kv.Value.Cancel(); kv.Value.Dispose(); } catch { }
                }
                metaCtsMap.Clear();

                try { engine.StopAllAsync(TimeSpan.FromSeconds(2)).GetAwaiter().GetResult(); } catch { }
                foreach (var kv in torrents)
                {
                    try { engine.RemoveAsync(kv.Value, RemoveMode.CacheDataAndDownloadedData).GetAwaiter().GetResult(); } catch { }
                }
                torrents.Clear();

                try { engine.Dispose(); } catch { }
                try { engineCts.Dispose(); } catch { }
                Log("instancia encerrada");
            }
        }

        // ======================== HELPERS ========================

        static string GuessContentType(string path)
        {
            string ext = (Path.GetExtension(path ?? "") ?? "").ToLowerInvariant();
            switch (ext)
            {
                case ".mp4":
                case ".m4v": return "video/mp4";
                case ".mkv": return "video/x-matroska";
                case ".webm": return "video/webm";
                case ".avi": return "video/x-msvideo";
                case ".mov": return "video/quicktime";
                case ".ts":
                case ".m2ts": return "video/mp2t";
                default: return "application/octet-stream";
            }
        }

        static string ReadUtf8(IntPtr ptr)
        {
            if (ptr == IntPtr.Zero) return "";
            int len = 0;
            while (Marshal.ReadByte(ptr, len) != 0 && len < 65536) len++;
            if (len == 0) return "";
            byte[] buf = new byte[len];
            Marshal.Copy(ptr, buf, 0, len);
            return Encoding.UTF8.GetString(buf);
        }

        static void WriteUtf8(IntPtr dst, uint maxBytes, string value)
        {
            if (dst == IntPtr.Zero || maxBytes == 0) return;
            if (string.IsNullOrEmpty(value))
            {
                Marshal.WriteByte(dst, 0, 0);
                return;
            }
            byte[] bytes = Encoding.UTF8.GetBytes(value);
            int n = Math.Min(bytes.Length, (int)maxBytes - 1);
            if (n > 0) Marshal.Copy(bytes, 0, dst, n);
            Marshal.WriteByte(dst, n, 0);
        }

        static void TryDeleteDir(string path)
        {
            try { if (Directory.Exists(path)) Directory.Delete(path, true); } catch { }
        }

        static void Log(string s)
        {
            try { NvVid.LogNativo("[p2p40] " + s); } catch { }
        }
    }
}
