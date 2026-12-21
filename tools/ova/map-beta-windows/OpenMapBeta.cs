// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

internal static class OpenMapBeta
{
    private const int MaxPacket = 4096;
    private const string Challenge = "ova-beta-launch";

    private static int Main(string[] args)
    {
        try
        {
            string mode = null;
            string target = Environment.GetEnvironmentVariable("OVA_MAP_BETA_SSH_TARGET");
            string relay = Environment.GetEnvironmentVariable("OVA_MAP_BETA_RELAY");
            string identity = null;
            for (int i = 0; i < args.Length; i++)
            {
                string arg = args[i];
                if ((arg == "--target" || arg == "--identity" || arg == "--relay") && i + 1 < args.Length)
                {
                    if (arg == "--target") target = args[++i];
                    else if (arg == "--relay") relay = args[++i];
                    else identity = args[++i];
                }
                else if (mode == null && (arg == "classic" || arg == "vamp")) mode = arg;
                else throw new ArgumentException("Usage: Open-OVA-Map-Beta.cmd [vamp|classic] [--target SSH-alias] [--relay absolute-path] [--identity path]");
            }
            if (mode == null)
            {
                Console.WriteLine("1. Vamp   2. Classic   0. Exit");
                string answer = Console.ReadLine();
                if (answer != "1" && answer != "2") return 0;
                mode = answer == "1" ? "vamp" : "classic";
            }
            if (String.IsNullOrEmpty(target) || target[0] == '-' || target.IndexOfAny(new[] { ' ', '\t', '\r', '\n', '"' }) >= 0)
                throw new ArgumentException("Set OVA_MAP_BETA_SSH_TARGET or pass --target with an OpenSSH destination.");
            if (String.IsNullOrEmpty(relay) || !System.Text.RegularExpressions.Regex.IsMatch(relay, @"\A/[a-zA-Z0-9_./-]+\z"))
                throw new ArgumentException("Set OVA_MAP_BETA_RELAY or pass --relay with an absolute relay path.");
            if (identity != null && !File.Exists(identity))
                throw new ArgumentException("The SSH identity file does not exist. Set an existing identity in OpenSSH or pass --identity.");
            string ssh = Path.Combine(Environment.SystemDirectory, "OpenSSH", "ssh.exe");
            if (!File.Exists(ssh))
                throw new FileNotFoundException("Windows OpenSSH Client is unavailable. Enable the OpenSSH Client Windows optional feature.");
            return Run(ssh, target, identity, relay, mode);
        }
        catch (Exception error)
        {
            Console.Error.WriteLine("OVA Map Beta: " + error.Message);
            return 1;
        }
    }

    private static int Run(string sshExe, string target, string identity, string relay, string mode)
    {
        int port = mode == "vamp" ? 27975 : 27976;
        string relayCommand = "systemctl --user start ova-beta-maps-http-local.service ova-beta-maps-" + mode +
            "-local.service >/dev/null && exec python3 " + relay + " " + mode;
        var start = new ProcessStartInfo(sshExe)
        {
            UseShellExecute = false,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            Arguments = "-T -o BatchMode=yes -o StrictHostKeyChecking=yes -o ConnectTimeout=7 " +
                "-o ExitOnForwardFailure=yes -o ServerAliveInterval=15 -o ServerAliveCountMax=2 " +
                "-L 127.0.0.1:27985:127.0.0.1:28969 " +
                (identity == null ? "" : "-o IdentitiesOnly=yes -i " + Quote(Path.GetFullPath(identity)) + " ") +
                Quote(target) + " " + Quote(relayCommand)
        };

        using (var stop = new ManualResetEvent(false))
        using (var ready = new ManualResetEvent(false))
        using (var eof = new ManualResetEvent(false))
        using (var udp = new UdpClient(new IPEndPoint(IPAddress.Loopback, port)))
        using (var ssh = new Process { StartInfo = start })
        using (var job = new ChildJob())
        {
            var addressLock = new object();
            IPEndPoint client = null;
            string diagnostic = null;
            ConsoleCancelEventHandler cancel = delegate(object sender, ConsoleCancelEventArgs e)
            {
                e.Cancel = true;
                stop.Set();
            };
            Console.CancelKeyPress += cancel;
            try
            {
                if (!ssh.Start()) throw new IOException("Windows OpenSSH could not be started.");
                try { job.Attach(ssh); }
                catch { if (!ssh.HasExited) ssh.Kill(); throw; }
                ssh.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs e)
                {
                    if (!String.IsNullOrEmpty(e.Data)) Console.Error.WriteLine("OpenSSH: " + e.Data);
                };
                ssh.BeginErrorReadLine();
                Stream request = ssh.StandardInput.BaseStream;
                Stream response = ssh.StandardOutput.BaseStream;
                var reader = new Thread(delegate()
                {
                    try
                    {
                        while (!stop.WaitOne(0))
                        {
                            int high = response.ReadByte();
                            int low = response.ReadByte();
                            if (high < 0 || low < 0) break;
                            int length = high * 256 + low;
                            if (length == 0 || length > MaxPacket)
                                throw new IOException("The server sent an invalid relay frame.");
                            var packet = new byte[length];
                            for (int pos = 0; pos < length;)
                            {
                                int count = response.Read(packet, pos, length - pos);
                                if (count == 0) throw new EndOfStreamException("The relay closed during a packet.");
                                pos += count;
                            }
                            if (IsProbeResponse(packet))
                            {
                                ready.Set();
                                continue;
                            }
                            IPEndPoint destination;
                            lock (addressLock) destination = client;
                            if (destination != null) udp.Send(packet, packet.Length, destination);
                        }
                    }
                    catch (IOException error) { diagnostic = error.Message; }
                    catch (SocketException error) { diagnostic = error.Message; }
                    catch (ObjectDisposedException) { }
                    finally { eof.Set(); }
                });
                reader.IsBackground = true;
                reader.Start();

                try
                {
                    var probeText = Encoding.ASCII.GetBytes("getinfo " + Challenge);
                    var probe = new byte[4 + probeText.Length];
                    for (int i = 0; i < 4; i++) probe[i] = 255;
                    Buffer.BlockCopy(probeText, 0, probe, 4, probeText.Length);
                    var deadline = Stopwatch.StartNew();
                    var signals = new WaitHandle[] { ready, stop, eof };
                    while (!ready.WaitOne(0) && !stop.WaitOne(0) && !eof.WaitOne(0) && deadline.ElapsedMilliseconds < 18000)
                    {
                        Send(request, probe);
                        WaitHandle.WaitAny(signals, 500);
                    }
                    if (stop.WaitOne(0)) return 0;
                    if (!ready.WaitOne(0)) throw new IOException(diagnostic ?? "SSH or the beta server did not respond. Check the OpenSSH messages, host key and account or identity permissions.");
                    Console.WriteLine("OVA Map Beta " + mode + " connected.");
                    Console.WriteLine("In the game console enter: connect 127.0.0.1:" + port);
                    Console.WriteLine("Leave this window open while playing. Ctrl+C closes the tunnel.");
                    udp.Client.ReceiveTimeout = 300;
                    while (!stop.WaitOne(0) && !eof.WaitOne(0))
                    {
                        IPEndPoint source = null;
                        byte[] packet;
                        try { packet = udp.Receive(ref source); }
                        catch (SocketException e)
                        {
                            if (e.SocketErrorCode == SocketError.TimedOut || e.SocketErrorCode == SocketError.ConnectionReset)
                                continue;
                            throw;
                        }
                        if (packet.Length == 0 || packet.Length > MaxPacket) continue;
                        lock (addressLock) client = source;
                        Send(request, packet);
                    }
                    if (stop.WaitOne(0)) return 0;
                    throw new IOException(diagnostic ?? "The OpenSSH connection closed. Check the network and try again.");
                }
                finally
                {
                    stop.Set();
                    // Closing the job releases the tunnel even if the window is closed abruptly.
                    job.Dispose();
                    if (!ssh.WaitForExit(4000) && !ssh.HasExited) ssh.Kill();
                    reader.Join();
                }
            }
            finally { Console.CancelKeyPress -= cancel; }
        }
    }

    private static bool IsProbeResponse(byte[] packet)
    {
        if (packet.Length < 5 || packet[0] != 255 || packet[1] != 255 || packet[2] != 255 || packet[3] != 255)
            return false;
        string text = Encoding.ASCII.GetString(packet, 4, packet.Length - 4);
        return text.StartsWith("infoResponse\n", StringComparison.Ordinal) &&
            text.Contains("\\challenge\\" + Challenge + "\\") && text.Contains("Private Map Beta");
    }

    private static void Send(Stream output, byte[] data)
    {
        output.WriteByte((byte)(data.Length >> 8));
        output.WriteByte((byte)(data.Length & 255));
        output.Write(data, 0, data.Length);
        output.Flush();
    }

    private static string Quote(string value)
    {
        var result = new StringBuilder("\"");
        int slashes = 0;
        foreach (char c in value)
        {
            if (c == '\\') { slashes++; continue; }
            result.Append('\\', c == '"' ? slashes * 2 + 1 : slashes);
            result.Append(c);
            slashes = 0;
        }
        return result.Append('\\', slashes * 2).Append('"').ToString();
    }

    private sealed class ChildJob : IDisposable
    {
        private IntPtr handle;

        [StructLayout(LayoutKind.Sequential)]
        private struct Limits
        {
            public long PerProcessTime, PerJobTime;
            public uint Flags;
            public UIntPtr MinWorkingSet, MaxWorkingSet;
            public uint ActiveProcesses;
            public UIntPtr Affinity;
            public uint Priority, Scheduling;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct ExtendedLimits
        {
            public Limits Basic;
            public ulong ReadOperations, WriteOperations, OtherOperations, ReadBytes, WriteBytes, OtherBytes;
            public UIntPtr ProcessMemory, JobMemory, PeakProcessMemory, PeakJobMemory;
        }

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr CreateJobObject(IntPtr attributes, string name);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool SetInformationJobObject(IntPtr job, int kind, ref ExtendedLimits limits, uint size);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);

        [DllImport("kernel32.dll")]
        private static extern bool CloseHandle(IntPtr handle);

        public ChildJob()
        {
            handle = CreateJobObject(IntPtr.Zero, null);
            if (handle == IntPtr.Zero) throw new IOException("Cannot create the Windows SSH cleanup job.");
            var limits = new ExtendedLimits();
            limits.Basic.Flags = 0x2000; // JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
            if (!SetInformationJobObject(handle, 9, ref limits, (uint)Marshal.SizeOf(limits)))
            {
                Dispose();
                throw new IOException("Cannot set the Windows SSH cleanup policy.");
            }
        }

        public void Attach(Process process)
        {
            if (!AssignProcessToJobObject(handle, process.Handle))
                throw new IOException("Cannot attach OpenSSH to the Windows cleanup job.");
        }

        public void Dispose()
        {
            if (handle == IntPtr.Zero) return;
            CloseHandle(handle);
            handle = IntPtr.Zero;
        }
    }
}
