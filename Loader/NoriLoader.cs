using System;
using System.IO;
using System.Net;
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

    static bool StopIfLoaded()
    {
        foreach (var p in Process.GetProcessesByName("csgo"))
        {
            if (!IsLoaded(p)) continue;
            Console.WriteLine("Nori is already loaded in CS:GO. Unhook it in the menu (or close the game), then start the loader again.");
            Console.WriteLine("If you already unhooked: Nori v0.9.7 and older stay loaded until the game is closed.");
            Console.WriteLine("Press Enter to exit...");
            Console.ReadLine();
            return true;
        }
        return false;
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

    static string ApiGet(string url, string token)
    {
        using (var wc = new WebClient())
        {
            wc.Headers.Add("User-Agent", "NoriLoader");
            wc.Headers.Add("Accept", "application/vnd.github+json");
            if (!string.IsNullOrEmpty(token)) wc.Headers.Add("Authorization", "Bearer " + token);
            return wc.DownloadString(url);
        }
    }

    static void Main()
    {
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
            var json = ApiGet("https://api.github.com/repos/" + Repo + "/releases/latest", token);
            latestTag = Regex.Match(json, "\"tag_name\"\\s*:\\s*\"([^\"]+)\"").Groups[1].Value;
            var url = Regex.Match(json, @"""url""\s*:\s*""(https://api\.github\.com/repos/[^""]*/releases/assets/\d+)""[^{}]*?""name""\s*:\s*""[^""]*Nori[^""]*\.dll""").Groups[1].Value;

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
                var tmp = dllPath + ".tmp";
                var dlUrl = url;
                if (!string.IsNullOrEmpty(url))
                {
                    var req = (HttpWebRequest)WebRequest.Create(url);
                    req.UserAgent = "NoriLoader";
                    req.Accept = "application/octet-stream";
                    req.AllowAutoRedirect = false;
                    if (!string.IsNullOrEmpty(token)) req.Headers["Authorization"] = "Bearer " + token;
                    try { using (var resp = (HttpWebResponse)req.GetResponse()) dlUrl = resp.Headers["Location"]; }
                    catch (WebException we)
                    {
                        var r = we.Response as HttpWebResponse;
                        if (r != null && (int)r.StatusCode >= 300 && (int)r.StatusCode < 400) dlUrl = r.Headers["Location"];
                        else throw;
                    }
                }
                using (var wc = new WebClient())
                {
                    wc.Headers.Add("User-Agent", "NoriLoader");
                    wc.DownloadFile(dlUrl, tmp);
                }
                if (File.Exists(dllPath)) File.Delete(dllPath);
                File.Move(tmp, dllPath);
                File.WriteAllText(tagPath, latestTag);
                Console.WriteLine("Updated to " + latestTag + ".");
            }
        }
        catch (Exception e)
        {
            Console.WriteLine("Update check failed: " + e.Message);
            if (!File.Exists(dllPath))
            {
                Console.WriteLine("No local Nori.dll and update failed. Put a valid token.txt (GitHub token with repo read) beside this exe.");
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

        Console.WriteLine("Version: " + (latestTag != "" ? latestTag : "local"));
        Console.WriteLine("Waiting for csgo.exe ... launch CS:GO Legacy. (Ctrl+C to quit)");

        Process game = null;
        for (int i = 0; ; i++)
        {
            try
            {
                var ps = Process.GetProcessesByName("csgo");
                if (ps.Length > 0) { game = ps[0]; break; }
            }
            catch { }
            if (i % 10 == 0) Console.WriteLine("  ...waiting for csgo.exe");
            Thread.Sleep(1000);
        }

        if (StopIfLoaded()) return;
        Console.WriteLine("csgo.exe pid " + game.Id + " - injecting " + Path.GetFileName(dllPath));
        string err;
        bool ok = Inject(game.Id, dllPath, out err);
        Console.WriteLine(ok ? "Injected! You can close this window." : "Injection failed: " + err);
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
            IntPtr mem = VirtualAllocEx(h, IntPtr.Zero, (uint)bytes.Length, 0x3000, 0x04);
            if (mem == IntPtr.Zero) { err = "VirtualAllocEx error " + Marshal.GetLastWin32Error(); return false; }
            IntPtr written;
            if (!WriteProcessMemory(h, mem, bytes, (uint)bytes.Length, out written)) { err = "WriteProcessMemory error " + Marshal.GetLastWin32Error(); return false; }
            IntPtr loadLib = GetProcAddress(GetModuleHandle("kernel32.dll"), "LoadLibraryW");
            int tid;
            IntPtr th = CreateRemoteThread(h, IntPtr.Zero, 0, loadLib, mem, 0, out tid);
            if (th == IntPtr.Zero) { err = "CreateRemoteThread error " + Marshal.GetLastWin32Error(); return false; }
            WaitForSingleObject(th, 5000);
            CloseHandle(th);
            return true;
        }
        finally { CloseHandle(h); }
    }
}
