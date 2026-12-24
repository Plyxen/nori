using System;
using System.IO;
using System.Net;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Diagnostics;
using System.Threading;
using System.Runtime.InteropServices;

static class Program
{
    const string Repo = "Plyxen/nori";
    const string LocalDll = "Nori.dll";
    const string LocalTag = "current.txt";

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr VirtualAllocEx(IntPtr h, IntPtr addr, uint size, uint type, uint protect);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool WriteProcessMemory(IntPtr h, IntPtr addr, byte[] buf, uint size, out IntPtr written);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr CreateRemoteThread(IntPtr h, IntPtr attr, uint stack, IntPtr start, IntPtr param, uint flags, out int tid);
    [DllImport("kernel32.dll")]
    static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")]
    static extern bool GetExitCodeThread(IntPtr h, out uint code);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr GetProcAddress(IntPtr mod, string name);
    [DllImport("kernel32.dll")]
    static extern IntPtr GetModuleHandle(string name);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr h);

    // Loading it twice would keep the DLL in the game after unhooking
    static bool IsLoaded(Process game)
    {
        try
        {
            foreach (ProcessModule m in game.Modules)
                if (Regex.IsMatch(m.ModuleName, @"Nori.*\.dll$", RegexOptions.IgnoreCase)) return true;
        }
        catch { } // not readable, or still starting
        return false;
    }

    // Nori looks for the game's code and window as soon as it is loaded, so the game has to be done starting.
    // serverbrowser.dll is the last one the game loads on the way to the main menu.
    static readonly string[] NeededModules = { "client.dll", "engine.dll", "serverbrowser.dll" };

    // 0: still starting, 1: client, engine and window are there, 2: everything is
    static int Readiness(Process game)
    {
        try
        {
            game.Refresh();
            if (game.HasExited || game.MainWindowHandle == IntPtr.Zero) return 0;
            var found = new bool[NeededModules.Length];
            foreach (ProcessModule m in game.Modules)
                for (int i = 0; i < NeededModules.Length; i++)
                    if (string.Equals(m.ModuleName, NeededModules[i], StringComparison.OrdinalIgnoreCase)) found[i] = true;
            if (!found[0] || !found[1]) return 0;
            return found[2] ? 2 : 1;
        }
        catch { return 0; } // not readable, or still starting
    }

    static Process[] Games()
    {
        try { return Process.GetProcessesByName("csgo"); }
        catch { return new Process[0]; }
    }

    // With two copies of the game running, Nori in one of them doesn't stop us from loading it into the other
    static bool LoadedInAll(Process[] games)
    {
        if (games.Length == 0) return false;
        foreach (var p in games)
            if (!IsLoaded(p)) return false;
        return true;
    }

    static bool StopIfLoaded()
    {
        if (!LoadedInAll(Games())) return false;
        Console.WriteLine("Nori is already loaded in CS:GO. Unhook it in the menu (or close the game), then start the loader again.");
        Console.WriteLine("If you already unhooked: Nori v0.9.7 and older stay loaded until the game is closed.");
        Console.WriteLine("Press Enter to exit...");
        Console.ReadLine();
        return true;
    }

    // Returns the game to load Nori into once it is ready, null if Nori is in every copy that runs
    static Process WaitForGame()
    {
        const int secondsWithoutBrowser = 20; // go on without serverbrowser.dll in case a setup never loads it
        int waited = 0, almostReady = 0;
        bool told = false;
        for (; ; waited++)
        {
            var games = Games();
            if (LoadedInAll(games)) return null;
            bool starting = false;
            foreach (var p in games)
            {
                if (IsLoaded(p)) continue;
                int readiness = Readiness(p);
                if (readiness == 2 || (readiness == 1 && almostReady >= secondsWithoutBrowser)) return p;
                starting = starting || readiness == 1;
            }
            almostReady = starting ? almostReady + 1 : 0;
            if (games.Length > 0 && !told)
            {
                Console.WriteLine("csgo.exe found, waiting until the game has loaded (main menu)...");
                told = true;
            }
            if (games.Length == 0)
            {
                told = false;
                if (waited % 10 == 0) Console.WriteLine("  ...waiting for csgo.exe");
            }
            Thread.Sleep(1000);
        }
    }

    // NoriLoader.exe --check: shows what the loader sees, changes nothing
    static void Check()
    {
        var games = Games();
        if (games.Length == 0) Console.WriteLine("csgo.exe is not running.");
        foreach (var p in games)
        {
            int readiness = Readiness(p);
            Console.WriteLine("csgo.exe pid " + p.Id + ": Nori " + (IsLoaded(p) ? "loaded" : "not loaded") + ", game "
                + (readiness == 2 ? "ready" : readiness == 1 ? "almost ready (no serverbrowser.dll yet)" : "still starting or not readable"));
        }
    }

    static string Token()
    {
        try
        {
            var t = Environment.GetEnvironmentVariable("OSIRIS_GH_TOKEN");
            if (!string.IsNullOrEmpty(t)) return t;
            var f = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "token.txt");
            if (File.Exists(f)) return File.ReadAllText(f).Trim();
        }
        catch { }
        return null;
    }

    static string ApiGetOnce(string url, string token)
    {
        using (var wc = new WebClient())
        {
            wc.Headers.Add("User-Agent", "NoriLoader");
            wc.Headers.Add("Accept", "application/vnd.github+json");
            if (!string.IsNullOrEmpty(token)) wc.Headers.Add("Authorization", "Bearer " + token);
            return wc.DownloadString(url);
        }
    }

    // The repo is public now. A token left over from when it was private may have expired, and GitHub then refuses
    // the request although it would answer one without a token.
    static string ApiGet(string url, ref string token)
    {
        try { return ApiGetOnce(url, token); }
        catch (WebException e)
        {
            var response = e.Response as HttpWebResponse;
            int status = response != null ? (int)response.StatusCode : 0;
            if (string.IsNullOrEmpty(token) || (status != 401 && status != 403 && status != 404)) throw;
            Console.WriteLine("GitHub refused the saved token (" + status + "), trying without it.");
            token = null;
            return ApiGetOnce(url, null);
        }
    }

    static string Sha256(string file)
    {
        using (var sha = SHA256.Create())
        using (var stream = File.OpenRead(file))
            return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
    }

    // Compares the download with what GitHub says about the file. Returns what is wrong, or null.
    // This finds a broken or changed download. It can't help if somebody else can publish releases in the repo.
    static string WhatIsWrong(string file, long size, string sha256)
    {
        var length = new FileInfo(file).Length;
        if (size > 0 && length != size) return "it has " + length + " bytes, not " + size;
        if (sha256 != "" && Sha256(file) != sha256) return "its checksum is not the one GitHub has";
        using (var reader = new BinaryReader(File.OpenRead(file)))
        {
            if (length < 0x40 || reader.ReadUInt16() != 0x5A4D) return "it is not a DLL";
            reader.BaseStream.Position = 0x3C;
            var header = reader.ReadUInt32();
            if (header + 6 > length) return "it is not a DLL";
            reader.BaseStream.Position = header;
            if (reader.ReadUInt32() != 0x4550 || reader.ReadUInt16() != 0x14C) return "it is not a 32-bit DLL";
        }
        return null;
    }

    static void Download(string url, string token, string file)
    {
        var req = (HttpWebRequest)WebRequest.Create(url);
        req.UserAgent = "NoriLoader";
        req.Accept = "application/octet-stream";
        req.AllowAutoRedirect = false; // the token is only for GitHub, not for the server the file is on
        if (!string.IsNullOrEmpty(token)) req.Headers["Authorization"] = "Bearer " + token;
        using (var resp = (HttpWebResponse)req.GetResponse())
        {
            if ((int)resp.StatusCode < 300)
            {
                using (var from = resp.GetResponseStream())
                using (var to = File.Create(file))
                    from.CopyTo(to);
                return;
            }
            var target = resp.Headers["Location"];
            if (string.IsNullOrEmpty(target)) throw new Exception("GitHub did not say where the file is.");
            using (var wc = new WebClient())
            {
                wc.Headers.Add("User-Agent", "NoriLoader");
                wc.DownloadFile(target, file);
            }
        }
    }

    static void Main(string[] args)
    {
        if (args.Length > 0 && args[0] == "--check")
        {
            Check();
            return;
        }

        ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; // TLS 1.2 (GitHub requires it)
        Console.Title = "Nori Loader";
        var dir = AppDomain.CurrentDomain.BaseDirectory;
        var dllPath = Path.Combine(dir, LocalDll);
        var tagPath = Path.Combine(dir, LocalTag);
        var token = Token();
        var latestTag = "";

        if (StopIfLoaded()) return;

        try
        {
            Console.WriteLine("Checking updates (" + Repo + ")...");
            var json = ApiGet("https://api.github.com/repos/" + Repo + "/releases/latest", ref token);
            latestTag = Regex.Match(json, "\"tag_name\"\\s*:\\s*\"([^\"]+)\"").Groups[1].Value;
            var asset = Regex.Match(json, @"""url""\s*:\s*""(https://api\.github\.com/repos/[^""]*/releases/assets/\d+)""[^{}]*?""name""\s*:\s*""[^""]*Nori[^""]*\.dll""");
            var url = asset.Groups[1].Value;

            var localTag = File.Exists(tagPath) ? File.ReadAllText(tagPath).Trim() : "";
            if (string.IsNullOrEmpty(url))
            {
                Console.WriteLine("No DLL asset in latest release.");
            }
            else if (localTag == latestTag && File.Exists(dllPath))
            {
                Console.WriteLine("Up to date (" + latestTag + ").");
            }
            else
            {
                Console.WriteLine("Downloading " + latestTag + "...");
                // the rest of this file's entry, up to its download link
                var entry = json.Substring(asset.Index + asset.Length);
                var end = entry.IndexOf("\"browser_download_url\"");
                if (end >= 0) entry = entry.Substring(0, end);
                long size;
                long.TryParse(Regex.Match(entry, "\"size\"\\s*:\\s*(\\d+)").Groups[1].Value, out size);
                var sha256 = Regex.Match(entry, "\"digest\"\\s*:\\s*\"sha256:([0-9a-fA-F]{64})\"").Groups[1].Value.ToLowerInvariant();

                var tmp = dllPath + ".tmp";
                Download(url, token, tmp);
                var wrong = WhatIsWrong(tmp, size, sha256);
                if (wrong != null)
                {
                    File.Delete(tmp);
                    throw new Exception("the downloaded file was thrown away, " + wrong + ".");
                }
                if (File.Exists(dllPath)) File.Replace(tmp, dllPath, null);
                else File.Move(tmp, dllPath);
                File.WriteAllText(tagPath, latestTag);
                Console.WriteLine("Updated to " + latestTag + ".");
            }
        }
        catch (Exception e)
        {
            Console.WriteLine("Update check failed: " + e.Message);
            if (e is UnauthorizedAccessException || (e is IOException && !(e is WebException)))
                Console.WriteLine("The loader must be able to write to its folder, and Nori.dll must not be in use by a running game.");
            if (!File.Exists(dllPath))
            {
                Console.WriteLine("No local Nori.dll and the update failed. Try again, or download the newest Nori_v*.dll from");
                Console.WriteLine("https://github.com/" + Repo + "/releases and save it as Nori.dll beside this exe.");
                Console.WriteLine("Press Enter to exit...");
                Console.ReadLine();
                return;
            }
        }

        if (!File.Exists(dllPath))
        {
            Console.WriteLine("Nori.dll not found - cannot load.");
            Console.ReadLine();
            return;
        }

        // the DLL that is here, which is not the newest one if the download failed
        var haveTag = "";
        try { if (File.Exists(tagPath)) haveTag = File.ReadAllText(tagPath).Trim(); } catch { }
        Console.WriteLine("Version: " + (haveTag != "" ? haveTag : "local"));
        Console.WriteLine("Waiting for csgo.exe ... launch CS:GO Legacy. (Ctrl+C to quit)");

        var game = WaitForGame();
        if (game == null)
        {
            StopIfLoaded();
            return;
        }

        Console.WriteLine("csgo.exe pid " + game.Id + " - injecting " + Path.GetFileName(dllPath));
        string err;
        bool ok = Inject(game.Id, dllPath, out err);
        Console.WriteLine(ok ? "Injected! You can close this window." : "Injection failed: " + err);
        if (!ok)
        {
            Console.WriteLine("Press Enter to exit...");
            Console.ReadLine();
            return;
        }
        Thread.Sleep(5000);
    }

    static bool Inject(int pid, string dll, out string err)
    {
        err = "";
        IntPtr h = OpenProcess(0x1F0FFF, false, pid);
        if (h == IntPtr.Zero) { err = "OpenProcess error " + Marshal.GetLastWin32Error(); return false; }
        try
        {
            byte[] bytes = System.Text.Encoding.Unicode.GetBytes(dll + "\0");
            // now and then this fails with "not enough memory" although it works a moment later
            IntPtr mem = IntPtr.Zero;
            for (int attempt = 0; ; attempt++)
            {
                mem = VirtualAllocEx(h, IntPtr.Zero, (uint)bytes.Length, 0x3000, 0x04);
                if (mem != IntPtr.Zero || attempt >= 10) break;
                Thread.Sleep(500);
            }
            if (mem == IntPtr.Zero) { err = "VirtualAllocEx error " + Marshal.GetLastWin32Error(); return false; }
            IntPtr written;
            if (!WriteProcessMemory(h, mem, bytes, (uint)bytes.Length, out written)) { err = "WriteProcessMemory error " + Marshal.GetLastWin32Error(); return false; }
            IntPtr loadLib = GetProcAddress(GetModuleHandle("kernel32.dll"), "LoadLibraryW");
            int tid;
            IntPtr th = CreateRemoteThread(h, IntPtr.Zero, 0, loadLib, mem, 0, out tid);
            if (th == IntPtr.Zero) { err = "CreateRemoteThread error " + Marshal.GetLastWin32Error(); return false; }
            // the thread ends with what LoadLibrary returned: 0 if the game could not load the DLL
            uint wait = WaitForSingleObject(th, 10000);
            uint result = 0;
            bool finished = wait == 0 && GetExitCodeThread(th, out result);
            CloseHandle(th);
            if (wait != 0) { err = "the game did not answer within 10 seconds. Look in the game whether the menu opens with INSERT"; return false; }
            if (!finished || result == 0) { err = "the game could not load " + Path.GetFileName(dll) + ". Is the file complete, and not blocked by an antivirus?"; return false; }
            return true;
        }
        finally { CloseHandle(h); }
    }
}
