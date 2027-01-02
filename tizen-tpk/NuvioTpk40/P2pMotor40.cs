// Motor P2P nativo 100% C# (MonoTorrent 2.0.7) EXCLUSIVO do NuvioTpk40 (Samsung Tizen 4.0 / 5.0 / 5.5).
//
// Por que em C# gerenciado no NuvioTpk40:
//   - Nas TVs 2018-2020 (Tizen 4.0/5.0/5.5), a UEP bloqueia dlopen() de .so em disco
//     e o carregador ELF proprio de Program40.cs nao suporta C++ / PT_TLS da libnuvio_engine.so.
//   - Bibliotecas .NET gerenciadas (MonoTorrent.dll, licenca MIT) rodam nativamente no
//     runtime .NET Core da TV sem bloqueio de UEP, sem depender de servidor externo.
//   - Pluga no mesmo contrato P2pmOps (src/p2pmotor.c) via nv_tpk40_p2p_registrar (#ifdef NV_TPK40),
//     mantendo Tizen 6+ (NuvioTpk60 / NuvioTpk65 / NuvioTpk / libnuvio.so) 100% intocado.
//
// Armazenamento em modo piece-files (IPieceWriter customizado):
//   - Grava cada peca do torrent em arquivo proprio (p_XXXXXX.bin) dentro de cacheDir e apaga
//     em tempo real com File.Delete() as pecas ja assistidas atras do player.
//   - Funciona em 100% das TVs Tizen 4/5 e pendrives (inclusive FAT32), sem depender de fallocate(PUNCH_HOLE).
//   - Em seek para tras sobre peca ja apagada, desmarca apenas a janela de seek no BitField para
//     rebaixar sob demanda sem criar loop de re-download no LowPriorityPicker.
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using MonoTorrent;
using MonoTorrent.Client;
using MonoTorrent.Client.PieceWriters;
using ReusableTasks;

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

        // Reflexao cacheada para executar reset de BitField na MainLoop do MonoTorrent com seguranca
        static readonly FieldInfo mainLoopField = typeof(ClientEngine).GetField(
            "MainLoop", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public);
        static readonly MethodInfo mainLoopQueueWait = mainLoopField?.FieldType.GetMethod(
            "QueueWait", new[] { typeof(Action) });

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
            Log("callbacks P2P registrados no NuvioTpk40 (piece-files)");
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

        static bool RunOnMainLoop(Action action)
        {
            if (action == null) return false;
            try
            {
                if (mainLoopField != null && mainLoopQueueWait != null)
                {
                    object loop = mainLoopField.GetValue(null);
                    if (loop != null)
                    {
                        mainLoopQueueWait.Invoke(loop, new object[] { action });
                        return true;
                    }
                }
            }
            catch { }
            return false;
        }

        // ======================== CALLBACKS C ========================

        static void VersaoCb(IntPtr outBuf, uint n)
        {
            WriteUtf8(outBuf, n, "MonoTorrent 2.0.7 piece-files (Tizen 4/5)");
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

        // ======================== GRAVADOR PIECE-FILES ========================

        sealed class PieceFilesWriter : IPieceWriter
        {
            // Tamanho FIXO de 1 MiB por arquivo de bloco (relativo ao offset do arquivo):
            // nunca muda apos metadata chegar (zero corrida de hash na peca 0) e apaga
            // blocos antigos com File.Delete() em qualquer sistema de arquivos (inclusive FAT32).
            public const int CHUNK_SIZE = 1 * 1024 * 1024;
            const int MAX_OPEN_HANDLES = 6;

            sealed class OpenHandle
            {
                public readonly string Path;
                public readonly FileStream Stream;
                public long LastUsedTick;

                public OpenHandle(string path, FileStream stream, long tick)
                {
                    Path = path;
                    Stream = stream;
                    LastUsedTick = tick;
                }
            }

            readonly string rootDir;
            readonly object ioLock = new object();
            readonly Dictionary<string, string> fileDirs = new Dictionary<string, string>(StringComparer.Ordinal);
            readonly Dictionary<string, OpenHandle> openHandles = new Dictionary<string, OpenHandle>(StringComparer.Ordinal);
            readonly Dictionary<string, long> chunkFileSizes = new Dictionary<string, long>(StringComparer.Ordinal);

            long tickSeq;
            long trackedBytes;
            bool disposed;

            public PieceFilesWriter(string cacheDir)
            {
                rootDir = Path.Combine(cacheDir, "pf");
                Directory.CreateDirectory(rootDir);
            }

            public long TrackedBytesOnDisk => Interlocked.Read(ref trackedBytes);

            public long EvictChunk(ITorrentFileInfo file, int chunkIdx)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath) || chunkIdx < 0) return 0;
                lock (ioLock)
                {
                    if (disposed) return 0;
                    string dir = GetOrCreateFileDirLocked(file.FullPath, false);
                    string p = Path.Combine(dir, $"c_{chunkIdx:D6}.bin");
                    CloseHandleLocked(p);
                    long freed = 0;
                    if (chunkFileSizes.TryGetValue(p, out long known))
                    {
                        freed = known;
                        chunkFileSizes.Remove(p);
                    }
                    try
                    {
                        if (File.Exists(p))
                        {
                            if (freed <= 0)
                            {
                                try { freed = new FileInfo(p).Length; } catch { }
                            }
                            File.Delete(p);
                        }
                    }
                    catch
                    {
                        return 0;
                    }
                    if (freed > 0)
                        Interlocked.Add(ref trackedBytes, -Math.Min(freed, Interlocked.Read(ref trackedBytes)));
                    return freed;
                }
            }

            public void DeleteFilePieces(ITorrentFileInfo file)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath)) return;
                lock (ioLock)
                {
                    string dir = GetOrCreateFileDirLocked(file.FullPath, false);
                    CloseHandlesWithPrefixLocked(dir);
                    var toRemove = new List<string>();
                    long freed = 0;
                    foreach (var kv in chunkFileSizes)
                    {
                        if (kv.Key.StartsWith(dir, StringComparison.Ordinal))
                        {
                            toRemove.Add(kv.Key);
                            freed += kv.Value;
                        }
                    }
                    foreach (var k in toRemove) chunkFileSizes.Remove(k);
                    if (freed > 0)
                        Interlocked.Add(ref trackedBytes, -Math.Min(freed, Interlocked.Read(ref trackedBytes)));
                    TryDeleteDir(dir);
                    fileDirs.Remove(file.FullPath);
                }
            }

            public ReusableTask<int> ReadAsync(ITorrentFileInfo file, long offset, byte[] buffer, int bufferOffset, int count)
            {
                if (file == null || buffer == null || count <= 0 || offset < 0)
                    return ReusableTask.FromResult(0);

                lock (ioLock)
                {
                    if (disposed) return ReusableTask.FromResult(0);
                    string dir = GetOrCreateFileDirLocked(file.FullPath, false);
                    long cur = offset;
                    long fileLen = file.Length;
                    int remaining = count;
                    int curBuf = bufferOffset;
                    int totalRead = 0;

                    while (remaining > 0 && cur < fileLen)
                    {
                        int chunkIdx = (int)(cur / CHUNK_SIZE);
                        long localOff = cur - (long)chunkIdx * CHUNK_SIZE;
                        int want = (int)Math.Min(remaining, Math.Min((long)CHUNK_SIZE - localOff, fileLen - cur));
                        if (want <= 0) break;

                        string chunkPath = Path.Combine(dir, $"c_{chunkIdx:D6}.bin");
                        FileStream fs = GetOrOpenHandleLocked(chunkPath, false);
                        if (fs == null) break;

                        if (localOff >= fs.Length) break;
                        fs.Seek(localOff, SeekOrigin.Begin);
                        int got = fs.Read(buffer, curBuf, want);
                        if (got <= 0) break;

                        totalRead += got;
                        cur += got;
                        curBuf += got;
                        remaining -= got;
                        if (got < want) break;
                    }

                    return ReusableTask.FromResult(totalRead);
                }
            }

            public ReusableTask WriteAsync(ITorrentFileInfo file, long offset, byte[] buffer, int bufferOffset, int count)
            {
                if (file == null || buffer == null || count <= 0 || offset < 0)
                    return ReusableTask.CompletedTask;

                lock (ioLock)
                {
                    if (disposed) return ReusableTask.CompletedTask;
                    string dir = GetOrCreateFileDirLocked(file.FullPath, true);
                    long cur = offset;
                    long fileLen = file.Length;
                    int remaining = count;
                    int curBuf = bufferOffset;

                    while (remaining > 0 && cur < fileLen)
                    {
                        int chunkIdx = (int)(cur / CHUNK_SIZE);
                        long localOff = cur - (long)chunkIdx * CHUNK_SIZE;
                        int toWrite = (int)Math.Min(remaining, Math.Min((long)CHUNK_SIZE - localOff, fileLen - cur));
                        if (toWrite <= 0) break;

                        string chunkPath = Path.Combine(dir, $"c_{chunkIdx:D6}.bin");
                        FileStream fs = GetOrOpenHandleLocked(chunkPath, true);
                        fs.Seek(localOff, SeekOrigin.Begin);
                        fs.Write(buffer, curBuf, toWrite);

                        long newLen = fs.Length;
                        chunkFileSizes.TryGetValue(chunkPath, out long oldLen);
                        if (newLen > oldLen)
                        {
                            chunkFileSizes[chunkPath] = newLen;
                            Interlocked.Add(ref trackedBytes, newLen - oldLen);
                        }

                        cur += toWrite;
                        curBuf += toWrite;
                        remaining -= toWrite;
                    }

                    return ReusableTask.CompletedTask;
                }
            }

            public ReusableTask CloseAsync(ITorrentFileInfo file)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath))
                    return ReusableTask.CompletedTask;
                lock (ioLock)
                {
                    if (fileDirs.TryGetValue(file.FullPath, out string dir))
                        CloseHandlesWithPrefixLocked(dir);
                }
                return ReusableTask.CompletedTask;
            }

            public ReusableTask<bool> ExistsAsync(ITorrentFileInfo file)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath))
                    return ReusableTask.FromResult(false);
                lock (ioLock)
                {
                    string dir = GetOrCreateFileDirLocked(file.FullPath, false);
                    if (!Directory.Exists(dir)) return ReusableTask.FromResult(false);
                    try
                    {
                        foreach (var _ in Directory.EnumerateFiles(dir, "c_*.bin"))
                            return ReusableTask.FromResult(true);
                    }
                    catch { }
                    return ReusableTask.FromResult(false);
                }
            }

            public ReusableTask FlushAsync(ITorrentFileInfo file)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath))
                    return ReusableTask.CompletedTask;
                lock (ioLock)
                {
                    if (fileDirs.TryGetValue(file.FullPath, out string dir))
                    {
                        foreach (var kv in openHandles)
                        {
                            if (kv.Key.StartsWith(dir, StringComparison.Ordinal))
                            {
                                try { kv.Value.Stream.Flush(); } catch { }
                            }
                        }
                    }
                }
                return ReusableTask.CompletedTask;
            }

            public ReusableTask MoveAsync(ITorrentFileInfo file, string fullPath, bool overwrite)
            {
                if (file == null || string.IsNullOrEmpty(file.FullPath) || string.IsNullOrEmpty(fullPath))
                    return ReusableTask.CompletedTask;
                lock (ioLock)
                {
                    if (fileDirs.TryGetValue(file.FullPath, out string dir))
                    {
                        fileDirs[fullPath] = dir;
                        fileDirs.Remove(file.FullPath);
                    }
                }
                return ReusableTask.CompletedTask;
            }

            string GetOrCreateFileDirLocked(string fullPath, bool createOnDisk)
            {
                if (!fileDirs.TryGetValue(fullPath, out string dir))
                {
                    dir = Path.Combine(rootDir, ShortHash(fullPath));
                    fileDirs[fullPath] = dir;
                }
                if (createOnDisk && !Directory.Exists(dir))
                    Directory.CreateDirectory(dir);
                return dir;
            }

            FileStream GetOrOpenHandleLocked(string chunkPath, bool create)
            {
                long tick = ++tickSeq;
                if (openHandles.TryGetValue(chunkPath, out OpenHandle h))
                {
                    h.LastUsedTick = tick;
                    return h.Stream;
                }
                if (!create && !File.Exists(chunkPath))
                    return null;

                EvictLruIfFullLocked();
                var mode = create ? FileMode.OpenOrCreate : FileMode.Open;
                var access = create ? FileAccess.ReadWrite : FileAccess.Read;
                var fs = new FileStream(chunkPath, mode, access, FileShare.ReadWrite, 4096, FileOptions.RandomAccess);
                openHandles[chunkPath] = new OpenHandle(chunkPath, fs, tick);
                return fs;
            }

            void EvictLruIfFullLocked()
            {
                while (openHandles.Count >= MAX_OPEN_HANDLES)
                {
                    string oldestKey = null;
                    long oldestTick = long.MaxValue;
                    foreach (var kv in openHandles)
                    {
                        if (kv.Value.LastUsedTick < oldestTick)
                        {
                            oldestTick = kv.Value.LastUsedTick;
                            oldestKey = kv.Key;
                        }
                    }
                    if (oldestKey == null) break;
                    CloseHandleLocked(oldestKey);
                }
            }

            void CloseHandleLocked(string chunkPath)
            {
                if (openHandles.TryGetValue(chunkPath, out OpenHandle h))
                {
                    openHandles.Remove(chunkPath);
                    try { h.Stream.Dispose(); } catch { }
                }
            }

            void CloseHandlesWithPrefixLocked(string dirPrefix)
            {
                var keys = new List<string>();
                foreach (var kv in openHandles)
                {
                    if (kv.Key.StartsWith(dirPrefix, StringComparison.Ordinal))
                        keys.Add(kv.Key);
                }
                foreach (var k in keys) CloseHandleLocked(k);
            }

            static string ShortHash(string s)
            {
                using (var sha = SHA1.Create())
                {
                    byte[] h = sha.ComputeHash(Encoding.UTF8.GetBytes(s ?? ""));
                    var sb = new StringBuilder(16);
                    for (int i = 0; i < 8; i++) sb.Append(h[i].ToString("x2"));
                    return sb.ToString();
                }
            }

            public void Dispose()
            {
                lock (ioLock)
                {
                    if (disposed) return;
                    disposed = true;
                    foreach (var kv in openHandles)
                    {
                        try { kv.Value.Stream.Dispose(); } catch { }
                    }
                    openHandles.Clear();
                    chunkFileSizes.Clear();
                    Interlocked.Exchange(ref trackedBytes, 0);
                }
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
            public readonly object EvictedLock = new object();
            public readonly HashSet<int> EvictedChunks = new HashSet<int>();
            public readonly HashSet<int> EvictedPieces = new HashSet<int>();

            readonly object readerGate = new object();
            CancellationTokenSource activeReaderCts;

            public long LastReadPos;
            public long JanelaApagado;
            public long JanelaRebaixadas;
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
            // Ajustes otimizados de peers para TCP na Tizen 4/5.5
            const int MAX_CONEXOES_TV = 64;
            const int MAX_HALF_OPEN_TV = 28;
            const int CONN_TIMEOUT_SECS = 4;
            const int MAX_UPLOAD_TV = 128 * 1024;           // 128 KB/s max upload na TV

            // Janela deslizante ultra-enxuta em modo piece-files (~48 MB ativos — roda ate com 200-270 MB livres na TV!)
            const long READ_AHEAD_HIGH_BYTES = 24L << 20;   // freia download se >= 24 MB a frente do player
            const long READ_AHEAD_LOW_BYTES = 12L << 20;    // retoma velocidade total abaixo de 12 MB
            const long HEAD_KEEP_BYTES = 4L << 20;          // preserva cabecalho (MP4/MKV)
            const long TAIL_KEEP_BYTES = 4L << 20;          // preserva moov/Cues no fim do arquivo
            const long BEHIND_KEEP_BYTES = 16L << 20;       // preserva 16 MB atras do player para seek curto instantaneo
            const int MAX_PERSISTENT_META_FILES = 12;

            // Trackers publicos rapidos (UDP + HTTP/HTTPS) adicionados como tiers independentes
            // para consultar todos em paralelo e somar os peers encontrados.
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

            static string ResolvePersistentDhtDir(string fallbackCacheDir)
            {
                try
                {
                    string appData = Tizen.Applications.Application.Current?.DirectoryInfo?.Data;
                    if (!string.IsNullOrEmpty(appData))
                    {
                        string dir = Path.Combine(appData, "p2p_dht");
                        Directory.CreateDirectory(dir);
                        PruneOldMetadataFiles(dir);
                        return dir;
                    }
                }
                catch { }
                return fallbackCacheDir;
            }

            static void PruneOldMetadataFiles(string dhtDir)
            {
                try
                {
                    string metaDir = Path.Combine(dhtDir, "metadata");
                    if (!Directory.Exists(metaDir)) return;
                    var files = new DirectoryInfo(metaDir).GetFiles("*.torrent");
                    if (files.Length <= MAX_PERSISTENT_META_FILES) return;
                    Array.Sort(files, (a, b) => b.LastWriteTimeUtc.CompareTo(a.LastWriteTimeUtc));
                    for (int i = MAX_PERSISTENT_META_FILES; i < files.Length; i++)
                    {
                        try { files[i].Delete(); } catch { }
                    }
                }
                catch { }
            }

            readonly string cacheDir;
            readonly string persistentDhtDir;
            readonly ulong maxUploadBps;
            readonly ulong janelaBytes;
            readonly PieceFilesWriter pieceWriter;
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
                persistentDhtDir = ResolvePersistentDhtDir(cacheDir);
                maxUploadBps = uploadBps > 0 ? Math.Min(uploadBps, (ulong)MAX_UPLOAD_TV) : (ulong)MAX_UPLOAD_TV;
                janelaBytes = janela;
                pieceWriter = new PieceFilesWriter(cacheDir);

                int diskCache = (int)Math.Min(Math.Max(ram, 4UL << 20), 8UL << 20);
                engine = new ClientEngine(BuildEngineSettings(persistentDhtDir, diskCache, (int)maxUploadBps));

                // Pluga o gravador piece-files ANTES de adicionar qualquer torrent
                engine.ChangePieceWriterAsync(pieceWriter).GetAwaiter().GetResult();

                httpListener = new TcpListener(IPAddress.Loopback, 0);
                httpListener.Start(16);
                httpPort = ((IPEndPoint)httpListener.LocalEndpoint).Port;
                Task.Run(() => AcceptLoopAsync(engineCts.Token));

                Log($"instancia iniciada em 127.0.0.1:{httpPort} (piece-files 1MB, ramCache={diskCache >> 20}MB, janela={janela >> 20}MB, dhtDir={persistentDhtDir})");
            }

            static EngineSettings BuildEngineSettings(string dhtCacheDir, int diskCache, int maxUpload)
            {
                var sb = new EngineSettingsBuilder
                {
                    CacheDirectory = dhtCacheDir,
                    AllowPortForwarding = false,
                    AllowLocalPeerDiscovery = false,
                    AutoSaveLoadDhtCache = true,
                    AutoSaveLoadFastResume = false,
                    AutoSaveLoadMagnetLinkMetadata = true,
                    ConnectionTimeout = TimeSpan.FromSeconds(CONN_TIMEOUT_SECS),
                    ListenPort = 0,
                    DhtPort = 0,
                    DiskCacheBytes = diskCache,
                    MaximumConnections = MAX_CONEXOES_TV,
                    MaximumHalfOpenConnections = MAX_HALF_OPEN_TV,
                    MaximumOpenFiles = 8,
                    MaximumUploadSpeed = maxUpload,
                };
                return sb.ToSettings();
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

                            // Adiciona trackers rapidos em tiers independentes para anunciar em paralelo
                            await AdicionarTrackersParalelosAsync(mgr).ConfigureAwait(false);
                        }

                        Enqueue(new EventoItem { Tipo = P2PM_EV_ADDED, Rid = myRid, Tid = tid });

                        if (mgr.State == TorrentState.Stopped || mgr.State == TorrentState.Paused)
                            await mgr.StartAsync().ConfigureAwait(false);

                        // Dispara anuncio imediato em todos os tiers + DHT em paralelo
                        _ = Task.Run(async () =>
                        {
                            try { await mgr.TrackerManager.AnnounceAsync(metaCts.Token).ConfigureAwait(false); } catch { }
                        });
                        _ = Task.Run(async () =>
                        {
                            try { await mgr.DhtAnnounceAsync().ConfigureAwait(false); } catch { }
                        });

                        if (!mgr.HasMetadata)
                            await mgr.WaitForMetadataAsync(metaCts.Token).ConfigureAwait(false);

                        if (metaCts.IsCancellationRequested || Volatile.Read(ref disposed) != 0) return;

                        // Desativa todos os arquivos ate o player escolher o video alvo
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

            static async Task AdicionarTrackersParalelosAsync(TorrentManager mgr)
            {
                if (mgr?.TrackerManager == null) return;
                var existentes = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                try
                {
                    foreach (var tier in mgr.TrackerManager.Tiers)
                    {
                        foreach (var t in tier.Trackers)
                        {
                            if (t?.Uri != null) existentes.Add(t.Uri.ToString());
                        }
                    }
                }
                catch { }

                foreach (string tr in TRACKERS_REFORCO_TV)
                {
                    if (existentes.Contains(tr)) continue;
                    try
                    {
                        await mgr.TrackerManager.AddTrackerAsync(new Uri(tr)).ConfigureAwait(false);
                        existentes.Add(tr);
                    }
                    catch { }
                }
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
                        if (mgr.HasMetadata)
                        {
                            foreach (var f in mgr.Files)
                                pieceWriter.DeleteFilePieces(f);
                        }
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
                discoMotor = (ulong)Math.Max(0L, pieceWriter.TrackedBytesOnDisk);
                baixandoBps = 0;
                baixado = 0;
                pares = 0;
                janelaApagado = 0;
                janelaRebaixadas = 0;
                // Modo piece-files usa File.Delete(): sempre suportado em qualquer sistema de arquivos (inclusive FAT32)
                janelaSemSuporte = 0;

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
                    janelaRebaixadas = (ulong)Math.Max(0L, Volatile.Read(ref st.JanelaRebaixadas));

                    // Manutencao em background (read-ahead throttle + janela piece-files File.Delete)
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
                    var sb = new TorrentSettingsBuilder(mgr.Settings) { MaximumDownloadSpeed = 4096 };
                    await mgr.UpdateSettingsAsync(sb.ToSettings()).ConfigureAwait(false);
                }
                else if (st.DownloadThrottled && aheadBytes <= READ_AHEAD_LOW_BYTES)
                {
                    st.DownloadThrottled = false;
                    var sb = new TorrentSettingsBuilder(mgr.Settings) { MaximumDownloadSpeed = 0 };
                    await mgr.UpdateSettingsAsync(sb.ToSettings()).ConfigureAwait(false);
                }

                // 2) Janela deslizante em modo piece-files (blocos fixos de 1 MiB):
                // apaga blocos antigos atras do player via File.Delete() assim que o cache cresce.
                if (janelaBytes == 0 || (ulong)st.Length <= janelaBytes) return;
                long discoAtual = pieceWriter.TrackedBytesOnDisk;
                long gatilho = Math.Min((long)(janelaBytes * 35UL / 100UL), 36L << 20);
                if (discoAtual < gatilho) return;

                long minEvictOff = HEAD_KEEP_BYTES;
                long maxEvictOff = Math.Min(readPos - BEHIND_KEEP_BYTES, st.Length - TAIL_KEEP_BYTES);
                if (maxEvictOff <= minEvictOff + PieceFilesWriter.CHUNK_SIZE) return;

                int firstChunk = (int)((minEvictOff + PieceFilesWriter.CHUNK_SIZE - 1) / PieceFilesWriter.CHUNK_SIZE);
                int lastChunk = (int)(maxEvictOff / PieceFilesWriter.CHUNK_SIZE) - 1;

                for (int chunkIdx = firstChunk; chunkIdx <= lastChunk; chunkIdx++)
                {
                    bool jaApagado;
                    lock (st.EvictedLock) { jaApagado = st.EvictedChunks.Contains(chunkIdx); }
                    if (jaApagado) continue;

                    long cStartRel = (long)chunkIdx * PieceFilesWriter.CHUNK_SIZE;
                    long cEndRel = Math.Min(st.Length, cStartRel + PieceFilesWriter.CHUNK_SIZE);
                    if (cStartRel < minEvictOff || cEndRel > maxEvictOff) continue;

                    // Verifica se todas as pecas do torrent que tocam este bloco ja foram baixadas
                    // e ficam estritamente atras da janela de seguranca (nunca apaga peca ativa).
                    int pIni = (int)Math.Max(st.File.StartPieceIndex, (st.File.OffsetInTorrent + cStartRel) / pieceLen);
                    int pFim = (int)Math.Min(st.File.EndPieceIndex, (st.File.OffsetInTorrent + cEndRel - 1) / pieceLen);
                    bool todasProntas = true;
                    for (int p = pIni; p <= pFim; p++)
                    {
                        if (p < 0 || p >= bf.Length || !bf[p]) { todasProntas = false; break; }
                        long pEndRel = Math.Min(st.Length, (long)(p + 1) * pieceLen - st.File.OffsetInTorrent);
                        if (pEndRel > maxEvictOff) { todasProntas = false; break; }
                    }
                    if (!todasProntas) continue;

                    long freed = pieceWriter.EvictChunk(st.File, chunkIdx);
                    lock (st.EvictedLock)
                    {
                        st.EvictedChunks.Add(chunkIdx);
                        for (int p = pIni; p <= pFim; p++) st.EvictedPieces.Add(p);
                    }
                    if (freed > 0)
                        Interlocked.Add(ref st.JanelaApagado, freed);
                }
            }

            // Se o usuario deu seek para tras em um trecho ja apagado pela janela,
            // desmarca apenas a janela de seek no BitField para rebaixar sob demanda.
            async Task RehabilitarPecasParaSeekAsync(ActiveStreamState st, long startOffset)
            {
                var mgr = st.Manager;
                int pieceLen = mgr.PieceLength;
                if (pieceLen <= 0) return;

                long absPos = st.File.OffsetInTorrent + startOffset;
                int seekPiece = (int)Math.Max(st.File.StartPieceIndex,
                    Math.Min(st.File.EndPieceIndex, absPos / pieceLen));
                int endWindow = Math.Min(st.File.EndPieceIndex, seekPiece + 12);

                List<int> reabilitar = null;
                lock (st.EvictedLock)
                {
                    if (st.EvictedPieces.Count == 0) return;
                    for (int p = seekPiece; p <= endWindow; p++)
                    {
                        if (st.EvictedPieces.Contains(p))
                        {
                            if (reabilitar == null) reabilitar = new List<int>();
                            reabilitar.Add(p);
                        }
                    }
                    if (reabilitar != null)
                    {
                        foreach (int p in reabilitar)
                        {
                            st.EvictedPieces.Remove(p);
                            long pStartRel = Math.Max(0L, (long)p * pieceLen - st.File.OffsetInTorrent);
                            long pEndRel = Math.Min(st.Length, (long)(p + 1) * pieceLen - st.File.OffsetInTorrent);
                            int cIni = (int)(pStartRel / PieceFilesWriter.CHUNK_SIZE);
                            int cFim = (int)(Math.Max(pStartRel, pEndRel - 1) / PieceFilesWriter.CHUNK_SIZE);
                            for (int c = cIni; c <= cFim; c++) st.EvictedChunks.Remove(c);
                        }
                    }
                }

                if (reabilitar == null || reabilitar.Count == 0) return;

                var mbf = mgr.Bitfield as MutableBitField;
                if (mbf != null)
                {
                    Action resetAction = () =>
                    {
                        foreach (int p in reabilitar)
                        {
                            if (p >= 0 && p < mbf.Length)
                                mbf.Set(p, false);
                        }
                    };
                    if (!RunOnMainLoop(resetAction))
                        resetAction();
                }

                Interlocked.Add(ref st.JanelaRebaixadas, reabilitar.Count);
                Log($"seek em peca apagada: reabilitando {reabilitar.Count} pecas a partir de #{seekPiece}");

                if (mgr.State == TorrentState.Seeding)
                {
                    try
                    {
                        await mgr.StopAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
                        await mgr.StartAsync().ConfigureAwait(false);
                    }
                    catch { }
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

            bool TryReadCachedRangeFromDisk(ActiveStreamState st, long start, int length, out byte[] data)
            {
                data = null;
                if (length <= 0 || length > 512 * 1024) return false;
                var mgr = st.Manager;
                var bf = mgr.Bitfield;
                int pieceLen = mgr.PieceLength;
                if (bf == null || pieceLen <= 0) return false;

                int pIni = (int)Math.Max(st.File.StartPieceIndex, (st.File.OffsetInTorrent + start) / pieceLen);
                int pFim = (int)Math.Min(st.File.EndPieceIndex, (st.File.OffsetInTorrent + start + length - 1) / pieceLen);
                for (int p = pIni; p <= pFim; p++)
                {
                    if (p < 0 || p >= bf.Length || !bf[p]) return false;
                }
                lock (st.EvictedLock)
                {
                    if (st.EvictedPieces.Count > 0)
                    {
                        for (int p = pIni; p <= pFim; p++)
                        {
                            if (st.EvictedPieces.Contains(p)) return false;
                        }
                    }
                }

                try
                {
                    byte[] buf = new byte[length];
                    int got = pieceWriter.ReadAsync(st.File, start, buf, 0, length).GetAwaiter().GetResult();
                    if (got != length) return false;
                    data = buf;
                    return true;
                }
                catch
                {
                    return false;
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

                        // Probes curtos (cabecalho, moov/Cues no fim, verificacoes paralelas) cujas
                        // pecas ja estejam em disco sao atendidos direto do PieceFilesWriter sem
                        // cancelar o leitor principal do player nem deslocar o StreamingPiecePicker.
                        byte[] cachedProbe = null;
                        if (method == "GET" && contentLen > 0 && contentLen <= 512 * 1024)
                        {
                            TryReadCachedRangeFromDisk(st, start, (int)contentLen, out cachedProbe);
                        }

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

                        if (cachedProbe != null)
                        {
                            await net.WriteAsync(cachedProbe, 0, cachedProbe.Length, engineCt).ConfigureAwait(false);
                            return;
                        }

                        CancellationTokenSource readerCts = st.BeginReader();
                        bool acquired = false;
                        try
                        {
                            await st.ReadLock.WaitAsync(readerCts.Token).ConfigureAwait(false);
                            acquired = true;

                            // Atualiza o cursor principal ANTES do Seek/ReadAsync para que ManterJanelaAsync
                            // nao meca aheadBytes na posicao antiga (ex.: 0) e re-estrangule o download para
                            // 4 KB/s enquanto o player aguarda as pecas do ponto de retomada/seek.
                            if (start < total - TAIL_KEEP_BYTES || start == 0)
                                Interlocked.Exchange(ref st.LastReadPos, start);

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

                            // Reabilita pecas apagadas caso o usuario tenha voltado para tras
                            await RehabilitarPecasParaSeekAsync(st, start).ConfigureAwait(false);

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
                    try
                    {
                        if (kv.Value.HasMetadata)
                        {
                            foreach (var f in kv.Value.Files)
                                pieceWriter.DeleteFilePieces(f);
                        }
                    }
                    catch { }
                    try { engine.RemoveAsync(kv.Value, RemoveMode.CacheDataAndDownloadedData).GetAwaiter().GetResult(); } catch { }
                }
                torrents.Clear();

                try { engine.Dispose(); } catch { }
                try { pieceWriter.Dispose(); } catch { }
                try { engineCts.Dispose(); } catch { }
                PruneOldMetadataFiles(persistentDhtDir);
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
