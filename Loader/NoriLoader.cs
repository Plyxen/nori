using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Diagnostics;
using System.Threading;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using System.Reflection;

[assembly: AssemblyTitle("Nori Loader")]
[assembly: AssemblyProduct("Nori Loader")]
// Raise this with every change of the loader and attach NoriLoader.exe to the release, then the loaders out there update themselves.
[assembly: AssemblyVersion("1.22.0.0")]
[assembly: AssemblyFileVersion("1.22.0.0")]

static class Program
{
    const string Repo = "Plyxen/nori";
    const string LocalTag = "current.txt";

    // What can be injected: Nori, which the loader keeps up to date, and two DLLs of the user's own, by their path or
    // by a link. A file on the PC is never changed or deleted, what comes from a link goes into a folder of its own.
    internal const int Slots = 3;
    static readonly string SlotsFile = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "slots.txt"); // the chosen one, the two paths, the two links, when the two go in
    internal static readonly string[] Dlls = { Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Nori.dll"), "", "" }; // "": empty
    internal static readonly string[] Links = { "", "", "" }; // where the DLL of the slot comes from, "": it is a file of the user
    internal static volatile int Chosen;

    // when the DLL of a slot goes in. Nori always does by hand. Map = manual mapping at game start
    internal enum When { Start, Menu, Hand, Map }
    internal static readonly When[] Whens = { When.Hand, When.Start, When.Start };
    static readonly string[] WhenNames = { "game start", "main menu", "by hand", "manual map" };

    internal static void LoadSlots()
    {
        try
        {
            if (!File.Exists(SlotsFile)) return;
            var lines = File.ReadAllLines(SlotsFile);
            for (int i = 1; i < Slots; i++)
            {
                string why;
                var link = i + 2 < lines.Length ? ParseLink(lines[i + 2], out why) : null;
                Links[i] = link != null ? link.AbsoluteUri : "";
                Dlls[i] = link != null ? LinkFile(i, link) : i < lines.Length ? lines[i].Trim() : "";
                int when = i + 4 < lines.Length ? Array.IndexOf(WhenNames, lines[i + 4].Trim()) : -1; // not there before v1.13
                Whens[i] = when < 0 ? When.Start : (When)when;
            }
            int chosen;
            if (lines.Length > 0 && int.TryParse(lines[0], out chosen) && chosen >= 0 && chosen < Slots && Dlls[chosen] != "") Chosen = chosen;
        }
        catch { } // then only Nori is there
    }

    static void SaveSlots() { try { File.WriteAllLines(SlotsFile, new[] { Chosen.ToString(), Dlls[1], Dlls[2], Links[1], Links[2], WhenNames[(int)Whens[1]], WhenNames[(int)Whens[2]] }); } catch { } }

    // null with the reason if the loader can't use this link
    internal static Uri ParseLink(string text, out string why)
    {
        Uri link;
        why = "";
        text = text.Trim();
        if (text == "") return null;
        if (!Uri.TryCreate(text, UriKind.Absolute, out link) || link.Host == "") why = "that is not a link";
        else if (link.Scheme != Uri.UriSchemeHttps) why = "the link has to start with https://, otherwise somebody on the way could swap the file";
        else if (link.UserInfo != "") why = "the link can't have a name or password in it";
        else if (!link.AbsolutePath.EndsWith(".dll", StringComparison.OrdinalIgnoreCase)) why = "the link has to end with .dll";
        return why == "" ? link : null;
    }

    // Where the DLL of a link is kept. Each slot has its own folder, so it can't get in the way of Nori or the loader.
    internal static string LinkFile(int slot, Uri link)
    {
        var name = Uri.UnescapeDataString(link.AbsolutePath.Substring(link.AbsolutePath.LastIndexOf('/') + 1));
        name = Regex.Replace(name.Substring(0, Math.Max(0, name.Length - 4)), @"[^\w .()-]", "_");
        name = name.Substring(0, Math.Min(name.Length, 60)).Trim('.', ' ');
        if (name == "") name = "slot" + slot;
        if (Regex.IsMatch(name, @"^((con|prn|aux|nul|com\d|lpt\d)(\.|$)|nori(_v\d+)?$)", RegexOptions.IgnoreCase)) name = "_" + name; // Windows keeps these for itself, and Nori has its own card
        return Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "slots", slot.ToString(), name + ".dll");
    }

    static string NameOf(int slot)
    {
        try
        {
            if (slot == 0) return "Nori";
            var name = Path.GetFileNameWithoutExtension(Dlls[slot]);
            if (string.Equals(name, "skeet", StringComparison.OrdinalIgnoreCase)) return "GameSense";
            if (string.Equals(name, "neverlose", StringComparison.OrdinalIgnoreCase)) return "Neverlose";
            return name;
        }
        catch (ArgumentException) { return "?"; } // the file was edited by hand
    }

    // Why the game can't load this file, "" if nothing speaks against it
    internal static string Unfit(string dll)
    {
        try
        {
            using (var file = File.OpenRead(dll))
            using (var reader = new BinaryReader(file))
            {
                if (reader.ReadUInt16() != 0x5A4D) return "is not a dll";
                file.Position = 60;
                file.Position = reader.ReadUInt32();
                if (reader.ReadUInt32() != 0x4550) return "is not a dll";
                int machine = reader.ReadUInt16();
                file.Position += 16;
                if ((reader.ReadUInt16() & 0x2000) == 0) return "is a program, not a dll";
                return machine == 0x14C ? "" : "is not a 32-bit dll, cs:go can't load it";
            }
        }
        catch (EndOfStreamException) { return "is not a dll"; }
        catch (Exception e) { return "can't be read: " + e.Message.TrimEnd('.', ' '); }
    }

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
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool ReadProcessMemory(IntPtr h, IntPtr addr, byte[] buf, IntPtr size, out IntPtr read);
    [DllImport("ntdll.dll")]
    static extern int NtQueryInformationProcess(IntPtr h, int what, IntPtr buf, int size, out int needed);

    internal static string GameName = "csgo"; // another one only in tests

    // Blocked: ready, but the game was started without LaunchOption
    internal enum GameState { Starting, Ready, Loaded, NoAccess, Blocked }

    internal class Game
    {
        public int Pid;
        public string Folder = "";
        public GameState State;
        public string Build = ""; // which one of ours is in there, only if it is loaded
    }

    // Nori looks for the game's code and window as soon as it is loaded, so the game has to be done starting.
    // serverbrowser.dll is the last one the game loads on the way to the main menu.
    // Go on without it after a while in case a setup never loads it.
    static readonly TimeSpan WithoutBrowser = TimeSpan.FromSeconds(20);
    static readonly Dictionary<int, DateTime> almostReadySince = new Dictionary<int, DateTime>(); // only for the thread that looks for games

    // Which of the three is this file in the game? "" if none
    internal static string BuildOf(string name, string file)
    {
        if (Regex.IsMatch(name, @"^nori(_v\d+)?\.dll$", RegexOptions.IgnoreCase)) return "Nori";
        for (int i = 1; i < Slots; i++)
            if (Dlls[i] != "" && string.Equals(Dlls[i], file, StringComparison.OrdinalIgnoreCase)) return NameOf(i);
        return "";
    }

    // Loading it twice would keep the DLL in the game after unhooking
    static string LoadedBuild(int pid)
    {
        try
        {
            using (var process = Process.GetProcessById(pid))
                foreach (ProcessModule m in process.Modules)
                    if (BuildOf(m.ModuleName, m.FileName) != "") return BuildOf(m.ModuleName, m.FileName);
        }
        catch { } // closed or not readable, injecting says why
        return "";
    }

    // Without this the game checks every DLL before it loads it and refuses Nori. -allow_third_party_software sounds right,
    // but the check stays on with it.
    internal const string LaunchOption = "-insecure";

    static string CommandLine(IntPtr process)
    {
        const int commandLine = 60, size = 0x10010; // the longest one Windows allows and what is in front of it
        IntPtr buffer = Marshal.AllocHGlobal(size);
        try
        {
            int needed;
            if (NtQueryInformationProcess(process, commandLine, buffer, size, out needed) != 0) return null;
            int letters = (ushort)Marshal.ReadInt16(buffer) / 2;
            return letters == 0 ? "" : Marshal.PtrToStringUni(Marshal.ReadIntPtr(buffer, IntPtr.Size), letters);
        }
        finally { Marshal.FreeHGlobal(buffer); }
    }

    static bool HasLaunchOption(string line) { return Regex.IsMatch(line, @"(^|[\s""])-insecure([\s""]|$)", RegexOptions.IgnoreCase); }

    // For DLLs of the user that have to go in while the game starts: many cheats need one certain place in its memory,
    // which the game has often used itself by the time the main menu is there. They wait for the menu on their own.
    internal enum Early { Wait, Go, NoOption, NoAccess, Closed }

    internal static Early LookEarly(int pid)
    {
        try
        {
            using (var process = Process.GetProcessById(pid))
            {
                // the first DLL the game loads itself, so Windows is done with setting up the program
                bool running = false;
                foreach (ProcessModule m in process.Modules) running = running || m.ModuleName.Equals("launcher.dll", StringComparison.OrdinalIgnoreCase);
                if (!running) return Early.Wait;
            }
        }
        catch (Win32Exception e) { return e.NativeErrorCode == 5 ? Early.NoAccess : Early.Wait; }
        catch (ArgumentException) { return Early.Closed; }
        catch (InvalidOperationException) { return Early.Closed; }

        // The game's own check of DLLs isn't running this early, so BlocksNori can't tell. Without the option nothing goes in.
        IntPtr h = OpenProcess(0x1010, false, pid);
        if (h == IntPtr.Zero) return Early.Wait;
        try
        {
            var line = CommandLine(h);
            return line == null ? Early.Wait : HasLaunchOption(line) ? Early.Go : Early.NoOption;
        }
        finally { CloseHandle(h); }
    }

    static List<int> GamePids()
    {
        var pids = new List<int>();
        try { foreach (var process in Process.GetProcessesByName(GameName)) using (process) pids.Add(process.Id); } catch { }
        return pids;
    }

    // Only says yes if the option is missing and the game really watches the files it opens. Windows has ntdll.dll at the same
    // place in all 32-bit programs, so the start of the function can be compared with the one in here.
    static bool BlocksNori(int pid)
    {
        IntPtr h = OpenProcess(0x1010, false, pid); // read memory, query limited information
        if (h == IntPtr.Zero) return false;
        try
        {
            var line = CommandLine(h);
            if (line == null || HasLaunchOption(line)) return false;
            IntPtr open = GetProcAddress(GetModuleHandle("ntdll.dll"), "NtOpenFile"), read;
            byte[] here = new byte[5], there = new byte[5];
            if (open == IntPtr.Zero || !ReadProcessMemory(h, open, there, (IntPtr)there.Length, out read)) return false;
            Marshal.Copy(open, here, 0, here.Length);
            return !here.SequenceEqual(there);
        }
        finally { CloseHandle(h); }
    }

    static Game Look(Process process)
    {
        var game = new Game { Pid = process.Id };
        try
        {
            bool client = false, engine = false, browser = false;
            foreach (ProcessModule m in process.Modules)
            {
                var name = m.ModuleName.ToLowerInvariant();
                if (name == "csgo.exe") game.Folder = Path.GetFileName(Path.GetDirectoryName(m.FileName)) ?? "";
                client = client || name == "client.dll";
                engine = engine || name == "engine.dll";
                browser = browser || name == "serverbrowser.dll";
                if (game.Build != "") continue;
                game.Build = BuildOf(name, m.FileName);
                if (game.Build != "") game.State = GameState.Loaded;
            }
            if (game.State == GameState.Loaded) return game;

            if (!client || !engine || process.MainWindowHandle == IntPtr.Zero)
            {
                almostReadySince.Remove(game.Pid);
                return game;
            }
            DateTime since;
            if (!almostReadySince.TryGetValue(game.Pid, out since)) almostReadySince[game.Pid] = since = DateTime.UtcNow;
            if (browser || DateTime.UtcNow - since >= WithoutBrowser) game.State = BlocksNori(game.Pid) ? GameState.Blocked : GameState.Ready;
        }
        catch (Win32Exception e)
        {
            if (e.NativeErrorCode == 5) game.State = GameState.NoAccess; // access denied, anything else: still starting
        }
        catch (InvalidOperationException) { } // closed right now
        return game;
    }

    static List<Game> FindGames()
    {
        var games = new List<Game>();
        Process[] processes;
        try { processes = Process.GetProcessesByName(GameName); }
        catch { return games; }
        foreach (var process in processes)
            using (process) games.Add(Look(process));
        games.Sort((a, b) => a.Pid.CompareTo(b.Pid)); // a row doesn't jump around
        return games;
    }

    // NoriLoader.exe --check: shows what the loader sees, changes nothing
    static void Check()
    {
        var games = FindGames();
        if (games.Count == 0) Console.WriteLine("csgo.exe is not running.");
        foreach (var game in games) Console.WriteLine("csgo.exe pid " + game.Pid + " in \"" + game.Folder + "\": " + game.State + (game.State == GameState.Loaded ? " (" + game.Build + ")" : "") + (game.State == GameState.Blocked ? ", started without " + LaunchOption : ""));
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
        var request = Request(url);
        request.Accept = "application/vnd.github+json";
        if (!string.IsNullOrEmpty(token)) request.Headers["Authorization"] = "Bearer " + token;
        using (var response = request.GetResponse())
        using (var reader = new StreamReader(response.GetResponseStream()))
            return reader.ReadToEnd();
    }

    // The repo is public now. A token left over from when it was private may have expired, and GitHub then refuses
    // the request although it would answer one without a token.
    static string ApiGet(string url, ref string token, Action<string> say)
    {
        try { return ApiGetOnce(url, token); }
        catch (WebException e)
        {
            var response = e.Response as HttpWebResponse;
            int status = response != null ? (int)response.StatusCode : 0;
            if (string.IsNullOrEmpty(token) || (status != 401 && status != 403 && status != 404)) throw;
            say("github refused the saved token (" + status + "), trying without it");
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
            if (length < 0x40 || reader.ReadUInt16() != 0x5A4D) return "it is not a program file";
            reader.BaseStream.Position = 0x3C;
            var header = reader.ReadUInt32();
            if (header + 6 > length) return "it is not a program file";
            reader.BaseStream.Position = header;
            if (reader.ReadUInt32() != 0x4550 || reader.ReadUInt16() != 0x14C) return "it is not a 32-bit program file";
        }
        return null;
    }

    static void Save(HttpWebResponse response, string file, long size, Action<float> progress, long most = long.MaxValue)
    {
        using (var from = response.GetResponseStream())
        using (var to = File.Create(file))
        {
            var part = new byte[64 * 1024];
            long done = 0;
            for (int count; (count = from.Read(part, 0, part.Length)) > 0;)
            {
                to.Write(part, 0, count);
                done += count;
                if (done > most) throw new Exception("the file is too big");
                if (size > 0) progress((float)done / size);
            }
        }
    }

    static HttpWebRequest Request(string url)
    {
        var request = (HttpWebRequest)WebRequest.Create(url);
        request.UserAgent = "NoriLoader";
        request.Timeout = request.ReadWriteTimeout = 20000;
        return request;
    }

    static void Download(string url, string token, string file, long size, Action<float> progress)
    {
        var request = Request(url);
        request.Accept = "application/octet-stream";
        request.AllowAutoRedirect = false; // the token is only for GitHub, not for the server the file is on
        if (!string.IsNullOrEmpty(token)) request.Headers["Authorization"] = "Bearer " + token;
        string target;
        using (var response = (HttpWebResponse)request.GetResponse())
        {
            if ((int)response.StatusCode < 300)
            {
                Save(response, file, size, progress);
                return;
            }
            target = response.Headers["Location"];
        }
        if (string.IsNullOrEmpty(target)) throw new Exception("GitHub did not say where the file is");
        using (var response = (HttpWebResponse)Request(target).GetResponse()) Save(response, file, size, progress);
    }

    const long BiggestLinkFile = 200L * 1024 * 1024;

    // Gets the DLL of a link. False if the one that is here is the same. Throws if it doesn't work, the one that was here is kept then.
    // The token for GitHub is never sent there.
    internal static bool FetchLink(Uri link, string file, Action<float> progress)
    {
        var folder = Path.GetDirectoryName(file);
        Directory.CreateDirectory(folder);
        try { foreach (var old in Directory.GetFiles(folder, "*.dll~RF*.TMP")) TryDelete(old); } catch { } // see Update()
        var tmp = file + ".tmp";
        try
        {
            for (int hops = 0; ; hops++)
            {
                var request = Request(link.AbsoluteUri);
                request.Timeout = 10000;
                request.AllowAutoRedirect = false; // each step has to be https too
                using (var response = (HttpWebResponse)request.GetResponse())
                {
                    if ((int)response.StatusCode < 300)
                    {
                        long size = response.ContentLength;
                        if (size > BiggestLinkFile) throw new Exception("the file is too big");
                        Save(response, tmp, size, progress, BiggestLinkFile);
                        if (size >= 0 && new FileInfo(tmp).Length != size) throw new Exception("the download stopped halfway");
                        break;
                    }
                    Uri next;
                    if (hops >= 5 || !Uri.TryCreate(link, response.Headers["Location"], out next)) throw new Exception("the link leads nowhere");
                    if (next.Scheme != Uri.UriSchemeHttps) throw new Exception("the link leads to an address without https");
                    link = next;
                }
            }
            var why = Unfit(tmp);
            if (why != "") throw new Exception("what is there " + why);
            if (File.Exists(file) && Sha256(tmp) == Sha256(file)) return false;
            if (File.Exists(file)) File.Replace(tmp, file, null);
            else File.Move(tmp, file);
            return true;
        }
        catch (WebException e)
        {
            if (e.Status == WebExceptionStatus.TrustFailure) throw new Exception("the certificate of " + link.Host + " isn't valid" + (link.HostNameType == UriHostNameType.Dns ? "" : ". for a plain ip it has to be made for that ip"));
            throw;
        }
        finally { TryDelete(tmp); }
    }

    // ---- update ----

    static readonly string Dir = AppDomain.CurrentDomain.BaseDirectory;
    static readonly string TagPath = Path.Combine(Dir, LocalTag);

    // the version of Nori that is here, "" if it isn't known
    static string InstalledTag()
    {
        try { return File.Exists(Dlls[0]) && File.Exists(TagPath) ? File.ReadAllText(TagPath).Trim() : ""; }
        catch { return ""; }
    }

    class Asset { public string Url, Sha256; public long Size; }

    // a file of the release, null if it doesn't have one with such a name
    static Asset FindAsset(string json, string name)
    {
        var asset = Regex.Match(json, @"""url""\s*:\s*""(https://api\.github\.com/repos/[^""]*/releases/assets/\d+)""[^{}]*?""name""\s*:\s*""" + name + "\"");
        if (!asset.Success) return null;
        // the rest of this file's entry, up to its download link
        var entry = json.Substring(asset.Index + asset.Length);
        var end = entry.IndexOf("\"browser_download_url\"");
        if (end >= 0) entry = entry.Substring(0, end);
        long size;
        long.TryParse(Regex.Match(entry, "\"size\"\\s*:\\s*(\\d+)").Groups[1].Value, out size);
        return new Asset { Url = asset.Groups[1].Value, Size = size, Sha256 = Regex.Match(entry, "\"digest\"\\s*:\\s*\"sha256:([0-9a-fA-F]{64})\"").Groups[1].Value.ToLowerInvariant() };
    }

    static void DownloadChecked(Asset asset, string token, string file, Action<float> progress)
    {
        Download(asset.Url, token, file, asset.Size, progress);
        var wrong = WhatIsWrong(file, asset.Size, asset.Sha256);
        if (wrong != null) throw new Exception("the download was thrown away, " + wrong);
    }

    static void TryDelete(string file)
    {
        try { File.Delete(file); } catch { }
    }

    static readonly string ExePath = Application.ExecutablePath, OldExePath = ExePath + ".old";
    static readonly Version OwnVersion = Assembly.GetExecutingAssembly().GetName().Version;
    static bool justUpdated; // started by the loader before this one

    // Puts the loader of the release in the place of this one if it is newer. True if that was done, the new one has to be started then.
    static bool UpdateLoader(string json, string token, Action<string> say, Action<float> progress)
    {
        var asset = FindAsset(json, @"NoriLoader\.exe");
        if (justUpdated || asset == null || asset.Sha256 == "" || Sha256(ExePath) == asset.Sha256) return false;
        var fresh = ExePath + ".new";
        try
        {
            DownloadChecked(asset, token, fresh, progress);
            var info = FileVersionInfo.GetVersionInfo(fresh);
            Version version;
            if (info.ProductName != "Nori Loader" || !Version.TryParse(info.FileVersion, out version) || version <= OwnVersion) return false;

            say("updating the loader to v" + version.ToString(2));
            File.Delete(OldExePath);
            File.Move(ExePath, OldExePath); // a running program can be renamed, but not overwritten
            try { File.Move(fresh, ExePath); }
            catch
            {
                File.Move(OldExePath, ExePath);
                throw;
            }
            return true;
        }
        finally { TryDelete(fresh); }
    }

    // the new loader couldn't be started
    static void UndoLoaderUpdate()
    {
        try
        {
            File.Delete(ExePath);
            File.Move(OldExePath, ExePath);
        }
        catch { }
    }

    static string TagOf(string json) { return Regex.Match(json, "\"tag_name\"\\s*:\\s*\"([^\"]+)\"").Groups[1].Value; }

    // The other release than the one that is here, "" if there is none. Only looks and says nothing, also not if it doesn't work.
    static string OtherRelease()
    {
        try
        {
            var token = Token();
            var latest = TagOf(ApiGet("https://api.github.com/repos/" + Repo + "/releases/latest", ref token, delegate { }));
            return latest != InstalledTag() ? latest : "";
        }
        catch { return ""; }
    }

    // Downloads the newest release if it isn't here yet. Throws if that doesn't work, the DLL that was here is kept then.
    // Returns true if the loader itself was replaced and has to start again, that one goes on with the DLL.
    static bool Update(Action<string> say, Action<string> newest, Action<float> progress)
    {
        // Windows keeps the old file under such a name if a game still uses it while it is replaced
        try
        {
            foreach (var old in Directory.GetFiles(Dir, "Nori.dll~RF*.TMP")) TryDelete(old);
        }
        catch { }

        var token = Token();
        say("looking for updates");
        var json = ApiGet("https://api.github.com/repos/" + Repo + "/releases/latest", ref token, say);
        try
        {
            if (UpdateLoader(json, token, say, progress)) return true;
        }
        catch (Exception e) { say("the loader could not update itself: " + e.Message.TrimEnd('.', ' ')); }
        progress(-1.0f);

        var latestTag = TagOf(json);
        var asset = FindAsset(json, @"[^""]*Nori[^""]*\.dll");
        if (asset == null) throw new Exception("the newest release has no DLL");
        newest(latestTag);
        if (InstalledTag() == latestTag)
        {
            say(latestTag + " is the newest version");
            return false;
        }

        say("downloading " + latestTag);
        var tmp = Dlls[0] + ".tmp";
        try
        {
            DownloadChecked(asset, token, tmp, progress);
            if (File.Exists(Dlls[0])) File.Replace(tmp, Dlls[0], null);
            else File.Move(tmp, Dlls[0]);
        }
        finally { TryDelete(tmp); } // it is only there if something went wrong
        File.WriteAllText(TagPath, latestTag);
        say("updated to " + latestTag);
        return false;
    }

    // ---- window ----

    // The look of steam-rice, discord-rice and ss-rice: the misty wallpaper in greys, Iosevka, thin boxes with their title
    // in the border, a light card or button for what is chosen.
    internal class LoaderWindow : Form
    {
        const int W = 740, H = 612, TitleHeight = 44, StatusHeight = 40, Side = 28, ShownGames = 2;
        static readonly Rectangle SlotsBox = new Rectangle(Side, 146, W - 2 * Side, 92);
        static readonly Rectangle GamesBox = new Rectangle(Side, 258, 432, 132), InfoBox = new Rectangle(476, 258, W - Side - 476, 132);
        static readonly Rectangle LogBox = new Rectangle(Side, 410, W - 2 * Side, 92), Button = new Rectangle(Side, 518, 482, 38), CheckButton = new Rectangle(W - Side - 190, 518, 190, 38);
        static readonly Rectangle MinBox = new Rectangle(W - 72, 8, 28, 28), CloseBox = new Rectangle(W - 40, 8, 28, 28);

        static Color Grey(int value, int alpha = 255) { return Color.FromArgb(alpha, value, value, value); }
        static readonly Color Ink = Grey(20), InkDim = Grey(80), FgStrong = Grey(240), Fg = Grey(214), FgDim = Grey(163), FgFaint = Grey(122), Bar = Grey(217);
        static readonly Color Line = Grey(255, 60), Edge = Grey(255, 85), Card = Grey(255, 18), CardOver = Grey(255, 32);
        static readonly Color Red = Color.FromArgb(222, 127, 137), Green = Color.FromArgb(114, 187, 142), Yellow = Color.FromArgb(222, 196, 127);
        static readonly Color[] SlotColors = { Bar, Green, Color.FromArgb(168, 128, 255) };

        internal struct LogLine { public string Time, Text; public Color Color; }

        // what is shown, only changed on the thread of the window
        internal List<Game> Found = new List<Game>();
        internal readonly List<LogLine> Log = new List<LogLine>();
        internal int SelectedPid;
        internal string Installed = "", Newest = "";
        internal bool Updating, Injecting;
        internal readonly bool[] Here = new bool[Slots]; // which of the DLLs exist
        internal bool HaveDll { get { return Here[Chosen]; } }
        internal string InjectingBuild = "";
        internal readonly Dictionary<int, string> Sent = new Dictionary<int, string>(); // own DLLs by game, many of them can't be seen in it
        internal Func<int, string, string> AskForDll; // which file or link goes into this slot, null if none. Gets what to start with
        readonly string[] tried = { "", "", "" }; // links that didn't work, so that they don't have to be typed again
        internal string Fetching = ""; // the DLL that is coming from a link right now
        internal readonly bool[] Fresh = new bool[Slots]; // the link had another file than before, and it wasn't injected yet
        int changes; // of what is in the slots
        internal volatile int Armed; // the slot that goes in on its own at the game start or the main menu, 0: none
        int armedRound; // locked by armedLock. Each cancel or start is a new one
        readonly object armedLock = new object();
        internal float Progress = -1.0f; // of the download, below 0 if there is none

        readonly float scale;
        readonly Font font, bold, big;
        readonly StringFormat format;
        readonly Bitmap backdrop;
        // a torii in front of the moon, simpler where it is small, and a bowl of rice once Nori is served
        readonly Image logo = FromResource("logo.png"), bowl = FromResource("bowl.png"), mark = FromResource("mark.png"), kanji = FromResource("kanji.png");
        Point mouse = new Point(-1, -1);
        bool pressed, checkPressed;
        volatile bool closing;
        DateTime injectedAt;

        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr window, int attribute, ref int value, int size);

        internal LoaderWindow(bool live)
        {
            Text = "Nori Loader";
            AutoScaleMode = AutoScaleMode.None;
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.CenterScreen;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true);
            using (var g = CreateGraphics()) scale = g.DpiX / 96.0f;
            ClientSize = new Size((int)(W * scale), (int)(H * scale));

            var regular = AddFont(regularFonts, "iosevka-400.ttf");
            var semibold = AddFont(semiboldFonts, "iosevka-600.ttf");
            font = new Font(regular, 16.0f, GraphicsUnit.Pixel);
            bold = new Font(semibold, 16.0f, GraphicsUnit.Pixel);
            big = new Font(semibold, 27.0f, GraphicsUnit.Pixel);
            format = new StringFormat(StringFormat.GenericTypographic);
            format.FormatFlags |= StringFormatFlags.MeasureTrailingSpaces | StringFormatFlags.NoWrap;
            backdrop = MakeBackdrop(ClientSize.Width, ClientSize.Height);
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            LoadSlots();
            Installed = InstalledTag();
            LookForDlls();
            AskForDll = delegate(int slot, string now) { using (var ask = new SlotDialog(slot, now, font, bold, scale)) return ask.ShowDialog(this) == DialogResult.OK ? ask.Answer : null; };
            if (live)
            {
                Shown += delegate { if (justUpdated) Say("the loader is now v" + OwnVersion.ToString(2), Green); StartUpdate(); StartWatching(); StartChecking(); };
                FormClosing += delegate { closing = true; };
            }
        }

        static Image FromResource(string name) { return Image.FromStream(new MemoryStream(Resource(name))); }

        static byte[] Resource(string name)
        {
            using (var from = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
            using (var to = new MemoryStream())
            {
                from.CopyTo(to);
                return to.ToArray();
            }
        }

        // For this program only, nothing gets installed. One collection for each file: with both in one, which family
        // belongs to which file isn't certain.
        static readonly PrivateFontCollection regularFonts = new PrivateFontCollection(), semiboldFonts = new PrivateFontCollection();

        static FontFamily AddFont(PrivateFontCollection fonts, string name)
        {
            if (fonts.Families.Length == 0)
            {
                var bytes = Resource(name);
                var memory = Marshal.AllocCoTaskMem(bytes.Length); // has to stay as long as the font
                Marshal.Copy(bytes, 0, memory, bytes.Length);
                fonts.AddMemoryFont(memory, bytes.Length);
            }
            return fonts.Families.Length > 0 ? fonts.Families[0] : FontFamily.GenericMonospace;
        }

        // The wallpaper over the whole window, with the shades of the theme and a little grain, the same as in ss-rice
        static Bitmap MakeBackdrop(int w, int h)
        {
            float[] source;
            int sourceW, sourceH;
            using (var picture = new Bitmap(new MemoryStream(Resource("wallpaper.jpg"))))
            {
                sourceW = picture.Width;
                sourceH = picture.Height;
                var data = picture.LockBits(new Rectangle(0, 0, sourceW, sourceH), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
                var raw = new int[sourceW * sourceH];
                Marshal.Copy(data.Scan0, raw, 0, raw.Length);
                picture.UnlockBits(data);
                source = Array.ConvertAll(raw, c => ((c & 0xFF) + (c >> 8 & 0xFF) * 2 + (c >> 16 & 0xFF)) / 4.0f);
            }

            var pixels = new int[w * h];
            float zoom = Math.Max(w / (sourceW - 1.0f), h / (sourceH - 1.0f));
            for (int y = 0; y < h; y++)
            {
                float py = Clamp((y - (h - (sourceH - 1) * zoom) / 2) / zoom, 0, sourceH - 1.001f), fy = (float)y / h;
                int sy = (int)py;
                float ty = py - sy;
                for (int x = 0; x < w; x++)
                {
                    float px = Clamp((x - (w - (sourceW - 1) * zoom) / 2) / zoom, 0, sourceW - 1.001f), fx = (float)x / w;
                    int at = sy * sourceW + (int)px;
                    float tx = px - (int)px;
                    float v = (source[at] * (1 - tx) + source[at + 1] * tx) * (1 - ty) + (source[at + sourceW] * (1 - tx) + source[at + sourceW + 1] * tx) * ty;
                    // darker at the left, at the top right, where the sky is brightest, and at the edges
                    float left = fx < 0.3f ? 0.5f - 0.2f * fx / 0.3f : 0.3f * Math.Max(0, 1 - (fx - 0.3f) / 0.2f);
                    float sky = 0.4f * Math.Max(0, 1 - Length((fx - 0.7f) / 0.6f, fy / 0.8f));
                    float edge = 0.45f * Clamp((Length((fx - 0.6f) / 0.85f, (fy - 0.4f) / 0.85f) - 0.35f) / 0.65f, 0, 1);
                    uint n = unchecked((uint)x * 374761393u ^ (uint)y * 668265263u);
                    n = unchecked((n ^ n >> 13) * 1274126177u);
                    int value = (int)(9 + v * 0.4f * (1 - left) * (1 - sky) * (1 - edge) + ((n ^ n >> 16) & 0xFF) / 255.0f * 5);
                    pixels[y * w + x] = unchecked((int)0xFF000000) | value << 16 | value << 8 | value;
                }
            }
            var result = new Bitmap(w, h, PixelFormat.Format32bppRgb);
            var target = result.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppRgb);
            Marshal.Copy(pixels, 0, target.Scan0, pixels.Length); // 32 bits a pixel, so the rows have no gaps
            result.UnlockBits(target);
            return result;
        }

        static float Clamp(float value, float low, float high) { return Math.Max(low, Math.Min(high, value)); }
        static float Length(float x, float y) { return (float)Math.Sqrt(x * x + y * y); }

        protected override CreateParams CreateParams
        {
            get
            {
                var p = base.CreateParams;
                p.Style |= 0x20000;      // WS_MINIMIZEBOX, so that a click in the task bar minimizes it
                p.ClassStyle |= 0x20000; // CS_DROPSHADOW
                return p;
            }
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            int small = 3; // DWMWCP_ROUNDSMALL, Windows 11
            try { DwmSetWindowAttribute(Handle, 33, ref small, 4); } catch { }
        }

        // ---- work, on other threads ----

        void OnWindow(Action action)
        {
            if (closing) return;
            try { BeginInvoke((Action)delegate { action(); Invalidate(); }); }
            catch (InvalidOperationException) { } // the window was just closed
        }

        void Say(string text) { Say(text, FgDim); }

        void Say(string text, Color color)
        {
            var line = new LogLine { Time = DateTime.Now.ToString("HH:mm:ss"), Text = text, Color = color };
            OnWindow(delegate { Log.Add(line); if (Log.Count > 50) Log.RemoveAt(0); });
        }

        static void InBackground(Action work)
        {
            var thread = new Thread(delegate() { work(); });
            thread.IsBackground = true;
            thread.Start();
        }

        void StartUpdate()
        {
            if (!CanCheck()) return;
            Updating = true;
            Invalidate();
            var links = (string[])Links.Clone();
            var files = (string[])Dlls.Clone();
            InBackground(delegate
            {
                bool failed = false, restart = false;
                var before = InstalledTag();
                try
                {
                    restart = Program.Update(Say, tag => OnWindow(delegate { Newest = tag; }), part => OnWindow(delegate { Progress = part; }));
                }
                catch (Exception e)
                {
                    failed = true;
                    Say("update failed: " + e.Message.TrimEnd('.', ' '), Red);
                    if (e is UnauthorizedAccessException || (e is IOException && !(e is WebException)))
                        Say("the loader has to be able to write to its folder. put it into another one, or close the game if it still uses Nori.dll", Yellow);
                }
                if (restart)
                {
                    try
                    {
                        Process.Start(new ProcessStartInfo(ExePath, "--updated") { UseShellExecute = false });
                        OnWindow(Close);
                        return;
                    }
                    catch (Exception e)
                    {
                        UndoLoaderUpdate();
                        Say("the new loader could not be started: " + e.Message.TrimEnd('.', ' '), Red);
                        justUpdated = true; // not again and again, go on with the DLL
                        OnWindow(delegate { Updating = false; StartUpdate(); });
                        return;
                    }
                }
                var have = InstalledTag();
                var exists = File.Exists(Dlls[0]);
                if (failed) Say(exists ? "you can still inject the version that is here" : "download the newest dll from github.com/" + Repo + "/releases and save it as Nori.dll next to the loader", FgDim);
                for (int i = 1; i < Slots; i++)
                {
                    if (links[i] == "") continue;
                    var name = Path.GetFileNameWithoutExtension(files[i]);
                    OnWindow(delegate { Fetching = name; Progress = -1.0f; });
                    int slot = i;
                    bool hadOne = File.Exists(files[i]);
                    try
                    {
                        if (FetchLink(new Uri(links[i]), files[i], part => OnWindow(delegate { Progress = part; })))
                        {
                            Say(hadOne ? "your link has another " + name + " than before" : "got " + name + " from your link", hadOne ? Yellow : FgDim);
                            if (hadOne) OnWindow(delegate { if (Dlls[slot] == files[slot]) Fresh[slot] = true; });
                        }
                        else Say(name + " from your link is still the same");
                    }
                    catch (Exception e) { Say("could not get " + name + " from your link: " + e.Message.TrimEnd('.', ' ') + (File.Exists(files[i]) ? ". you still have the one from before" : ""), Yellow); }
                }
                OnWindow(delegate
                {
                    Fetching = "";
                    if (have != before && Found.Exists(g => g.State == GameState.Loaded && g.Build == "Nori")) Say("the game keeps the old version until you unhook and inject again", Yellow);
                    Updating = false;
                    Progress = -1.0f;
                    Installed = have;
                    LookForDlls();
                });
            });
        }

        // A new release is downloaded while the window is open, so nobody has to start the loader again for it.
        // GitHub answers 60 requests an hour without an account.
        static readonly TimeSpan CheckEvery = TimeSpan.FromMinutes(5);

        void StartChecking()
        {
            InBackground(delegate
            {
                var tried = ""; // one that can't be downloaded or saved is only tried once, the button tries again
                while (!closing)
                {
                    Thread.Sleep(CheckEvery);
                    var tag = OtherRelease();
                    if (tag == "" || tag == tried) continue;
                    OnWindow(delegate
                    {
                        if (!CanCheck()) return; // the next look comes soon
                        tried = tag;
                        StartUpdate();
                    });
                }
            });
        }

        void StartWatching()
        {
            InBackground(delegate
            {
                var seen = new Dictionary<int, GameState>();
                while (!closing)
                {
                    var started = DateTime.UtcNow;
                    var games = FindGames();
                    foreach (var game in games)
                    {
                        GameState before;
                        bool known = seen.TryGetValue(game.Pid, out before);
                        if (!known) Say("found csgo.exe " + game.Pid);
                        if (known && before == game.State) continue;
                        if (game.State == GameState.Ready) Say(before == GameState.Loaded ? "it was unhooked from " + game.Pid : game.Pid + " is ready");
                        if (game.State == GameState.Blocked) Say(game.Pid + " was started without " + LaunchOption + ", so it won't load anything", Yellow);
                        if (game.State == GameState.NoAccess) Say("can't look into " + game.Pid + ". if the game runs as administrator, start the loader as administrator too", Yellow);
                        if (game.State == GameState.Loaded && !known) Say(game.Build + " is already in " + game.Pid);
                    }
                    foreach (var pid in seen.Keys)
                        if (!games.Exists(g => g.Pid == pid)) Say("csgo.exe " + pid + " was closed");
                    seen.Clear();
                    foreach (var game in games) seen[game.Pid] = game.State;

                    OnWindow(delegate
                    {
                        if (Injecting || started < injectedAt) return; // looked before Nori was in there
                        Found = games;
                        foreach (var pid in Sent.Keys.Where(pid => !games.Exists(g => g.Pid == pid)).ToList()) Sent.Remove(pid);
                        MenuReached();
                        // stay on the chosen one while it runs, otherwise the first one that is ready, or at least without Nori
                        if (!games.Exists(g => g.Pid == SelectedPid))
                        {
                            var free = games.Find(g => g.State == GameState.Ready) ?? games.Find(g => g.State != GameState.Loaded) ?? (games.Count > 0 ? games[0] : null);
                            SelectedPid = free != null ? free.Pid : 0;
                        }
                    });
                    Thread.Sleep(1000);
                }
            });
        }

        void StartInject()
        {
            var game = Selected();
            if (game == null || !CanCheck()) return;
            Injecting = true;
            Invalidate();
            int pid = game.Pid;
            int slot = Chosen; // another one can be picked while this one loads
            var dll = Dlls[slot];
            var build = InjectingBuild = NameOf(slot);
            Say("injecting " + build + (slot == 0 && Installed != "" ? " " + Installed : "") + " into " + pid);
            InBackground(delegate
            {
                string error;
                bool ok = false;
                var loaded = LoadedBuild(pid);
                if (loaded != "") error = loaded + " is already in there, unhook it first";
                else ok = Inject(pid, dll, slot == 0, out error, slot != 0 && Whens[slot] == When.Map);
                if (ok) WakeUp(pid);
                if (ok) Say(slot == 0 ? "done. insert opens the menu" : "done. " + build + " is in the game", Green);
                else Say("injecting failed: " + error, Red);
                OnWindow(delegate
                {
                    Injecting = false;
                    injectedAt = DateTime.UtcNow;
                    var now = Found.Find(g => g.Pid == pid);
                    if (ok && slot != 0) { Sent[pid] = build; Fresh[slot] = false; }
                    if (ok && now != null) { now.State = GameState.Loaded; now.Build = build; } // the next look only comes in a second
                });
            });
        }

        // For a slot that goes in at the main menu, after each look at the games
        internal void MenuReached()
        {
            if (Armed == 0 || Whens[Armed] != When.Menu) return;
            var game = Found.Find(g => g.State == GameState.Ready && !Sent.ContainsKey(g.Pid));
            if (game != null)
            {
                Armed = 0;
                SelectedPid = game.Pid;
                StartInject();
            }
            else if (Found.Exists(g => g.State == GameState.Blocked || g.State == GameState.NoAccess))
            {
                Say(NameOf(Armed) + " stays out", Yellow); // the reason is in the log already
                Armed = 0;
            }
        }

        // Waits for the next start of the game, or for its main menu, and puts the chosen DLL in right then
        void Arm()
        {
            if (Chosen == 0 || !CanCheck()) return;
            if (Whens[Chosen] == When.Menu)
            {
                Armed = Chosen;
                Say(NameOf(Chosen) + " goes in when the main menu is there. keep this window open");
                if (GamePids().Count == 0 && !StartGame()) Say("could not start cs:go through steam, start it yourself now", Yellow);
                Invalidate();
                return;
            }
            int slot = Armed = Chosen, round;
            lock (armedLock) round = ++armedRound;
            var dll = Dlls[slot];
            var build = NameOf(slot);
            var running = GamePids(); // too late for these: the game is closed and started again
            Say(build + " goes in when cs:go starts. the loader starts cs:go itself, keep this window open");
            Invalidate();
            InBackground(delegate
            {
                // start the game by itself: close a running one first, then launch it through steam
                foreach (var old in running)
                {
                    try { using (var proc = Process.GetProcessById(old)) { if (!proc.CloseMainWindow()) proc.Kill(); } }
                    catch { }
                }
                for (int i = 0; i < 80 && running.Exists(pid => GamePids().Contains(pid)); i++) Thread.Sleep(100);
                if (!StartGame()) Say("could not start cs:go through steam, start it yourself now", Yellow);
                int reservedFor = 0;
                for (; !closing; Thread.Sleep(50))
                {
                    lock (armedLock) if (armedRound != round) return;
                    foreach (var pid in GamePids())
                    {
                        if (running.Contains(pid)) continue;
                        if (reservedFor != pid && Whens[slot] == When.Map)
                        {
                            reservedFor = pid;
                            ReserveCheatBase(pid);
                        }
                        var now = LookEarly(pid);
                        if (now == Early.Wait || now == Early.Closed) continue;
                        lock (armedLock)
                        {
                            if (armedRound != round) return;
                            armedRound++;
                        }
                        if (now == Early.Go) InjectEarly(pid, slot, dll, build);
                        else
                        {
                            Say(now == Early.NoOption ? "cs:go was started without " + LaunchOption + ", so " + build + " stays out" : "can't look into cs:go. if it runs as administrator, start the loader as administrator too", Yellow);
                            OnWindow(delegate { Armed = 0; });
                        }
                        return;
                    }
                }
            });
        }

        void InjectEarly(int pid, int slot, string dll, string build)
        {
            OnWindow(delegate { Armed = 0; Injecting = true; InjectingBuild = build; });
            Say("cs:go starts, injecting " + build + " into " + pid);
            string error;
            bool ok = Inject(pid, dll, false, out error, Whens[slot] == When.Map);
            if (ok) Say(build + " is in the game, it starts with the main menu", Green);
            else Say("injecting failed: " + error, Red);
            OnWindow(delegate
            {
                Injecting = false;
                injectedAt = DateTime.UtcNow;
                if (ok) { Sent[pid] = build; Fresh[slot] = false; }
            });
        }

        void Disarm()
        {
            if (Armed == 0) return;
            lock (armedLock) armedRound++;
            Armed = 0;
            Say("cancelled, nothing goes in on its own");
            Invalidate();
        }

        void CopyLaunchOption()
        {
            try
            {
                Clipboard.SetText(" " + LaunchOption + " "); // the spaces keep it apart from the options that are there already
                Say("copied. in steam: right-click the game, properties, launch options. paste it in front of the others and restart the game", Green);
            }
            catch (ExternalException) { Say("could not copy it, another program uses the clipboard. try again", Yellow); }
        }

        // ---- what is going on ----

        static Color Accent() { return SlotColors[Chosen]; }
        void LookForDlls() { for (int i = 0; i < Slots; i++) Here[i] = Dlls[i] != "" && File.Exists(Dlls[i]); }

        // files may have been moved while another window was in front
        protected override void OnActivated(EventArgs e) { base.OnActivated(e); LookForDlls(); Invalidate(); }

        // what goes into the game next. An empty slot asks for a DLL first
        void Pick(int slot)
        {
            if (Dlls[slot] == "") { Change(slot); return; }
            if (slot == Chosen) return;
            Disarm();
            Chosen = slot;
            SaveSlots();
            LookForDlls();
            Say("next inject: " + NameOf(slot));
            Invalidate();
        }

        // to the next slot with something in it
        void Step(int step)
        {
            for (int i = Chosen + step; i >= 0 && i < Slots; i += step)
                if (Dlls[i] != "") { Pick(i); return; }
        }

        void Change(int slot)
        {
            if (slot == 0) return; // always Nori
            Disarm();
            var answer = AskForDll(slot, tried[slot] != "" ? tried[slot] : Links[slot] != "" ? Links[slot] : Dlls[slot]);
            if (answer == null || (answer = answer.Trim().Trim('"')) == "") return;
            if (answer.Contains("://")) { UseLink(slot, answer); return; }
            string why;
            try { why = !Path.IsPathRooted(answer) ? "is not a file or an https link" : string.Equals(Path.GetFullPath(answer), Dlls[0], StringComparison.OrdinalIgnoreCase) ? "is nori, it has its own card" : Unfit(answer); }
            catch (Exception) { Say("that is not a file or an https link", Yellow); return; }
            if (why != "") { Say(Path.GetFileName(answer) + " " + why, Yellow); return; }
            SetSlot(slot, answer, "");
            Say("next inject: " + NameOf(slot) + ". your own file, nori doesn't check it");
        }

        void SetSlot(int slot, string dll, string link)
        {
            Disarm();
            changes++;
            Fresh[slot] = false;
            Dlls[slot] = dll;
            Links[slot] = link;
            tried[slot] = "";
            Chosen = slot;
            SaveSlots();
            LookForDlls();
            Invalidate();
        }

        // the slot only changes once the file is here
        void UseLink(int slot, string text)
        {
            tried[slot] = text;
            string why;
            var link = ParseLink(text, out why);
            if (link == null) { Say(why, Yellow); return; }
            if (!CanCheck()) { Say("wait until the loader is done, then save the link again", Yellow); return; }
            var file = LinkFile(slot, link);
            int before = changes;
            Updating = true;
            Fetching = Path.GetFileNameWithoutExtension(file);
            Say("downloading " + Fetching + " from " + link.Host);
            Invalidate();
            InBackground(delegate
            {
                string error = "";
                try { FetchLink(link, file, part => OnWindow(delegate { Progress = part; })); }
                catch (Exception e) { error = e.Message.TrimEnd('.', ' '); }
                OnWindow(delegate
                {
                    Updating = false;
                    Fetching = "";
                    Progress = -1.0f;
                    if (error != "") { Say("that link didn't work: " + error, Red); return; }
                    if (changes != before) { Say("a slot was changed meanwhile, so the link was not saved", Yellow); return; }
                    SetSlot(slot, file, link.AbsoluteUri);
                    Say("next inject: " + NameOf(slot) + ". the link is saved, nori doesn't check the file");
                });
            });
        }

        // the next choice for when the DLL of the slot goes in
        void ChangeWhen(int slot)
        {
            if (slot == 0 || Dlls[slot] == "") return;
            Disarm();
            Whens[slot] = (When)(((int)Whens[slot] + 1) % WhenNames.Length);
            SaveSlots();
            Say(NameOf(slot) + (Whens[slot] == When.Start ? " goes in while cs:go starts" : Whens[slot] == When.Menu ? " goes in once the main menu is there" : Whens[slot] == When.Map ? " is manual mapped while cs:go starts" : " goes in when you press inject at the main menu"));
            Invalidate();
        }

        // only forgets the path, the file stays where it is
        void Empty(int slot)
        {
            if (slot == 0 || Dlls[slot] == "") return;
            Disarm();
            changes++;
            Fresh[slot] = false;
            Say(NameOf(slot) + " is out of the slot, the file is still there");
            Dlls[slot] = Links[slot] = tried[slot] = "";
            Whens[slot] = When.Start;
            Chosen = 0;
            SaveSlots();
            LookForDlls();
            Invalidate();
        }

        Game Selected() { return Found.Find(g => g.Pid == SelectedPid); }

        internal struct Status
        {
            public string Word, Title, Text, Button; // status line, heading, line below it, button
            public Color Color;
            public Action Click; // null: nothing to press now
        }

        internal Status Now()
        {
            if (Updating && Fetching != "")
                return new Status { Word = "busy", Title = "downloading " + Short(Fetching, 20), Text = "it comes from your own link.", Button = Progress >= 0.0f ? "downloading " + (int)(Progress * 100.0f) + "%" : "please wait", Color = FgStrong };
            if (Updating)
                return Progress >= 0.0f ? new Status { Word = "busy", Title = "downloading the update", Text = "the newest version of nori is on its way.", Button = "downloading " + (int)(Progress * 100.0f) + "%", Color = FgStrong }
                    : new Status { Word = "busy", Title = "looking for updates", Text = "this only takes a moment.", Button = "please wait", Color = FgStrong };
            var game = Selected();
            var chosen = Short(NameOf(Chosen), 20);
            if (Injecting) return new Status { Word = "busy", Title = "injecting " + Short(InjectingBuild, 20), Text = "the game can stand still for a second.", Button = "please wait", Color = FgStrong };
            if (!HaveDll && Links[Chosen] != "") return new Status { Word = "error", Title = chosen + " isn't here", Text = "it could not be downloaded from your link.", Button = "try again", Color = Red, Click = StartUpdate };
            if (!HaveDll && Chosen != 0) return new Status { Word = "error", Title = chosen + " is gone", Text = "the file was moved or deleted. pick it again.", Button = "pick a dll", Color = Red, Click = delegate { Change(Chosen); } };
            if (!HaveDll) return new Status { Word = "error", Title = "Nori isn't here yet", Text = "the download didn't work. is the internet on?", Button = "try again", Color = Red, Click = StartUpdate };
            bool atStart = Whens[Chosen] == When.Start || Whens[Chosen] == When.Map, atMenu = Whens[Chosen] == When.Menu, atMap = Whens[Chosen] == When.Map;
            if (Armed != 0 && atMenu) return new Status { Word = "armed", Title = Found.Count > 0 ? "waiting for the main menu" : "start cs:go now", Text = chosen + " goes in at the main menu. keep this open.", Button = "cancel", Color = Green, Click = Disarm };
            if (Armed != 0) return new Status { Word = "armed", Title = Found.Count > 0 ? "restart cs:go now" : "start cs:go now", Text = Found.Count > 0 ? "the loader closes cs:go and starts it again. " + chosen + " goes in by itself." : chosen + " goes in while the game starts. the loader starts it, keep this open.", Button = "cancel", Color = Green, Click = Disarm };
            if (game == null && (atStart || atMenu)) return new Status { Word = "waiting", Title = "waiting for cs:go", Text = "press the button, the loader starts cs:go itself.", Button = (atMap ? "manual map " : "inject ") + chosen.ToLower() + (atStart ? " at game start" : " at main menu"), Color = FgStrong, Click = Arm };
            if (game == null) return new Status { Word = "waiting", Title = "waiting for cs:go", Text = "start cs:go legacy, it shows up here on its own.", Button = "inject", Color = FgStrong };
            if (atStart && !Sent.ContainsKey(game.Pid) && (game.State == GameState.Ready || game.State == GameState.Starting))
                return new Status { Word = game.State == GameState.Ready ? "ready" : "waiting", Title = "restart cs:go for this one", Text = "it goes in at the start. the loader closes cs:go and starts it again.", Button = (atMap ? "manual map " : "inject ") + chosen.ToLower() + " at game start", Color = FgStrong, Click = Arm };
            if (atMenu && !Sent.ContainsKey(game.Pid) && game.State == GameState.Starting)
                return new Status { Word = "waiting", Title = "cs:go is starting", Text = "press the button, then it goes in at the main menu.", Button = "inject " + chosen.ToLower() + " at main menu", Color = FgStrong, Click = Arm };
            switch (game.State)
            {
                case GameState.Ready: return new Status { Word = "ready", Title = "cs:go is ready", Text = Sent.ContainsKey(game.Pid) ? Short(Sent[game.Pid], 20) + " is in already. go on only if you unloaded it." : "press inject to load " + chosen + " into the game.", Button = "inject " + chosen.ToLower(), Color = FgStrong, Click = StartInject };
                case GameState.Blocked: return new Status { Word = "blocked", Title = "cs:go won't let " + chosen + " in", Text = "its launch options need " + LaunchOption + ".", Button = "copy the option", Color = Yellow, Click = CopyLaunchOption };
                case GameState.Loaded: return new Status { Word = "loaded", Title = Short(game.Build, 20) + " is loaded", Text = game.Build != NameOf(Chosen) ? "unhook it or restart the game first, then inject " + chosen + "." : Chosen == 0 ? "you can close this window. insert opens the menu in the game." : "you can close this window.", Button = "injected", Color = FgStrong };
                case GameState.NoAccess: return new Status { Word = "error", Title = "no access to cs:go", Text = "the game runs as administrator, so start the loader like that too.", Button = "inject", Color = Red };
                default: if (Sent.ContainsKey(game.Pid)) return new Status { Word = "starting", Title = "cs:go is starting", Text = Short(Sent[game.Pid], 20) + " is in, it starts with the main menu.", Button = "injected", Color = FgStrong };
                    return new Status { Word = "waiting", Title = "cs:go is starting", Text = "you can inject once the main menu is there.", Button = "inject", Color = FgStrong };
            }
        }

        // ---- mouse and keyboard ----

        Point At(MouseEventArgs e) { return new Point((int)(e.X / scale), (int)(e.Y / scale)); }

        // with more games than fit, the ones around the chosen one are shown
        int FirstShown() { return Math.Max(0, Found.FindIndex(g => g.Pid == SelectedPid) - ShownGames + 1); }
        int LastShown() { return Math.Min(Found.Count, FirstShown() + ShownGames) - 1; }
        Rectangle CardAt(int index) { return new Rectangle(GamesBox.X + 12, GamesBox.Y + 16 + (index - FirstShown()) * 54, GamesBox.Width - 24, 48); }

        static Rectangle SlotAt(int index) { return new Rectangle(SlotsBox.X + 12 + index * 223, SlotsBox.Y + 16, 214, 62); }
        static Rectangle ChangeAt(int index) { var card = SlotAt(index); return new Rectangle(card.Right - 70, card.Y + 30, 64, 26); }

        static readonly Rectangle WhenBox = new Rectangle(InfoBox.X + 10, InfoBox.Y + 93, InfoBox.Width - 20, 28); // the last row
        bool OnWhen() { return Chosen != 0 && WhenBox.Contains(mouse); }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            mouse = At(e);
            bool hand = (Button.Contains(mouse) && Now().Click != null) || (CheckButton.Contains(mouse) && CanCheck()) || OnWhen();
            for (int i = 0; i < Slots; i++) hand = hand || (SlotAt(i).Contains(mouse) && i != Chosen) || (i != 0 && ChangeAt(i).Contains(mouse));
            for (int i = FirstShown(); i <= LastShown(); i++) hand = hand || (CardAt(i).Contains(mouse) && Found[i].Pid != SelectedPid);
            Cursor = hand ? Cursors.Hand : Cursors.Default;
            Invalidate();
        }

        protected override void OnMouseLeave(EventArgs e) { mouse = new Point(-1, -1); Invalidate(); }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            mouse = At(e);
            pressed = e.Button == MouseButtons.Left && Button.Contains(mouse);
            checkPressed = e.Button == MouseButtons.Left && CheckButton.Contains(mouse);
            Invalidate();
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            mouse = At(e);
            bool onButton = pressed, onCheck = checkPressed;
            pressed = checkPressed = false;
            Invalidate();
            if (e.Button != MouseButtons.Left) return;
            if (CloseBox.Contains(mouse)) { Close(); return; }
            if (MinBox.Contains(mouse)) { WindowState = FormWindowState.Minimized; return; }
            if (onButton && Button.Contains(mouse)) { Press(); return; }
            if (onCheck && CheckButton.Contains(mouse)) { StartUpdate(); return; }
            if (OnWhen()) { ChangeWhen(Chosen); return; }
            for (int i = 0; i < Slots; i++)
            {
                if (i != 0 && ChangeAt(i).Contains(mouse)) { Change(i); return; }
                if (SlotAt(i).Contains(mouse)) { Pick(i); return; }
            }
            for (int i = FirstShown(), last = LastShown(); i <= last; i++)
                if (CardAt(i).Contains(mouse)) { SelectedPid = Found[i].Pid; return; }
        }

        bool CanCheck() { return !Updating && !Injecting && Armed == 0; }

        void Press()
        {
            var click = Now().Click;
            if (click != null) click();
        }

        void Choose(int step)
        {
            int index = Found.FindIndex(g => g.Pid == SelectedPid) + step;
            if (index >= 0 && index < Found.Count) SelectedPid = Found[index].Pid;
            Invalidate();
        }

        protected override void OnMouseWheel(MouseEventArgs e) { if (GamesBox.Contains(At(e))) Choose(e.Delta < 0 ? 1 : -1); }

        protected override bool ProcessCmdKey(ref Message message, Keys key)
        {
            if (key == Keys.Enter) Press();
            else if (key == Keys.F5) StartUpdate();
            else if (key == Keys.Down) Choose(1);
            else if (key == Keys.Up) Choose(-1);
            else if (key == Keys.Right) Step(1);
            else if (key == Keys.Left) Step(-1);
            else if (key == Keys.Tab) ChangeWhen(Chosen);
            else if (key == Keys.Delete) Empty(Chosen);
            else return base.ProcessCmdKey(ref message, key);
            return true;
        }

        protected override void WndProc(ref Message m)
        {
            base.WndProc(ref m);
            const int hitTest = 0x84, client = 1, caption = 2;
            if (m.Msg != hitTest || (int)m.Result != client) return;
            long where = m.LParam.ToInt64();
            var p = PointToClient(new Point((short)(where & 0xFFFF), (short)((where >> 16) & 0xFFFF)));
            if (p.Y < TitleHeight * scale && p.X < MinBox.X * scale) m.Result = (IntPtr)caption; // moves the window
        }

        // ---- drawing ----

        void Put(Graphics g, string text, float x, float y, Color color, Font with = null)
        {
            using (var brush = new SolidBrush(color)) g.DrawString(text, with ?? font, brush, x, y, format);
        }

        float Wide(Graphics g, string text, Font with = null) { return g.MeasureString(text, with ?? font, 10000, format).Width; }

        static string Short(string text, int letters) { return text.Length <= letters ? text : text.Substring(0, letters - 2) + ".."; }

        static Color Mix(Color a, Color b, float share) { return Color.FromArgb((int)(a.R + (b.R - a.R) * share), (int)(a.G + (b.G - a.G) * share), (int)(a.B + (b.B - a.B) * share)); }

        static void Fill(Graphics g, Rectangle where, Color color) { using (var brush = new SolidBrush(color)) g.FillRectangle(brush, where); }

        static GraphicsPath Round(Rectangle r, int size)
        {
            var path = new GraphicsPath();
            path.AddArc(r.X, r.Y, size, size, 180, 90);
            path.AddArc(r.Right - size - 1, r.Y, size, size, 270, 90);
            path.AddArc(r.Right - size - 1, r.Bottom - size - 1, size, size, 0, 90);
            path.AddArc(r.X, r.Bottom - size - 1, size, size, 90, 90);
            path.CloseFigure();
            return path;
        }

        // the corners of 3px that buttons and cards have
        static void Panel(Graphics g, Rectangle where, Color fill, Color edge)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (var path = Round(where, 6))
            {
                using (var brush = new SolidBrush(fill)) g.FillPath(brush, path);
                using (var pen = new Pen(edge)) g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.None;
        }

        // a box with its title in the border
        void Box(Graphics g, Rectangle r, string title)
        {
            int from = r.X + 12, to = from + (int)Wide(g, title, bold) + 16;
            using (var pen = new Pen(Line))
                g.DrawLines(pen, new[] { new Point(from, r.Y), new Point(r.X, r.Y), new Point(r.X, r.Bottom), new Point(r.Right, r.Bottom), new Point(r.Right, r.Y), new Point(to, r.Y) });
            Put(g, title, from + 8, r.Y - 10, FgStrong, bold);
        }

        static void Disc(Graphics g, float x, float y, float radius, Color color) { using (var brush = new SolidBrush(color)) g.FillEllipse(brush, x - radius, y - radius, 2 * radius, 2 * radius); }

        // a picture with its upper left corner at a point, sharp at any size
        static void Picture(Graphics g, Image image, float x, float y, float width, float opacity = 1.0f)
        {
            float height = width * image.Height / image.Width;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            using (var look = new ImageAttributes())
            {
                look.SetColorMatrix(new ColorMatrix { Matrix33 = opacity });
                g.DrawImage(image, new[] { new PointF(x, y), new PointF(x + width, y), new PointF(x, y + height) }, new RectangleF(0, 0, image.Width, image.Height), GraphicsUnit.Pixel, look);
            }
            g.PixelOffsetMode = PixelOffsetMode.Default;
        }

        void Dot(Graphics g, Rectangle box, Color over, bool close)
        {
            bool on = box.Contains(mouse);
            float x = box.X + box.Width / 2.0f, y = box.Y + box.Height / 2.0f;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            Disc(g, x, y, on ? 7.5f : 6.0f, on ? over : FgFaint);
            if (on) // what it does, once the mouse is on it
                using (var pen = new Pen(Ink, 1.4f))
                {
                    if (!close) g.DrawLine(pen, x - 3.5f, y, x + 3.5f, y);
                    else { g.DrawLine(pen, x - 3, y - 3, x + 3, y + 3); g.DrawLine(pen, x - 3, y + 3, x + 3, y - 3); }
                }
            g.SmoothingMode = SmoothingMode.None;
        }

        static string StateText(Game game, out Color color)
        {
            switch (game.State)
            {
                case GameState.Ready: color = Green; return "main menu reached, ready";
                case GameState.Loaded: color = FgStrong; return game.Build + " is loaded";
                case GameState.Blocked: color = Yellow; return "launch option missing";
                case GameState.NoAccess: color = Red; return "no access";
                default: color = Yellow; return "still starting";
            }
        }

        void DrawSlots(Graphics g)
        {
            Box(g, SlotsBox, "pick what to inject");
            for (int i = 0; i < Slots; i++)
            {
                var card = SlotAt(i);
                bool empty = Dlls[i] == "", chosen = i == Chosen, loaded = !empty && Found.Exists(game => game.State == GameState.Loaded && game.Build == NameOf(i));
                var color = SlotColors[i];
                Panel(g, card, chosen ? color : card.Contains(mouse) ? CardOver : Card, chosen ? color : Edge);
                Fill(g, new Rectangle(card.X + 14, card.Y + 13, 4, card.Height - 26), chosen ? Ink : empty ? Edge : color);
                Put(g, empty ? "empty slot" : Short(NameOf(i).ToLower(), 16), card.X + 30, card.Y + 10, chosen ? Ink : empty ? FgDim : FgStrong, bold);
                var text = empty ? "pick a dll or link" : loaded ? "in the game" : Here[i] ? i == 0 ? "updates itself" : Fresh[i] ? "new from link" : Whens[i] == When.Hand ? "by hand" : Whens[i] == When.Map ? "manual map at start" : "at " + WhenNames[(int)Whens[i]] : Links[i] != "" ? Updating ? "on its way" : "not here yet" : i != 0 ? "file is gone" : Updating ? "on its way" : "not here yet";
                Put(g, text, card.X + 30, card.Y + 31, chosen ? Grey(50) : loaded ? FgStrong : empty ? FgFaint : FgDim);
                var mark = empty ? "[+]" : chosen ? "[x]" : "[ ]";
                Put(g, mark, card.Right - 14 - Wide(g, mark, bold), card.Y + 10, chosen ? Ink : FgFaint, bold);
                if (i == 0 || empty) continue;
                bool over = ChangeAt(i).Contains(mouse);
                Put(g, "change", card.Right - 14 - Wide(g, "change"), card.Y + 31, chosen ? over ? Color.Black : Grey(50) : over ? FgStrong : FgFaint);
            }
        }

        void DrawGames(Graphics g)
        {
            Box(g, GamesBox, Found.Count > 1 ? "detected games (" + Found.Count + ")" : "detected game");
            if (Found.Count == 0)
            {
                Put(g, "-", GamesBox.X + 18, GamesBox.Y + 20, FgFaint);
                Put(g, "no csgo.exe is running", GamesBox.X + 36, GamesBox.Y + 20, FgDim);
                return;
            }
            for (int i = FirstShown(); i <= LastShown(); i++)
            {
                var game = Found[i];
                var card = CardAt(i);
                bool chosen = game.Pid == SelectedPid;
                Panel(g, card, chosen ? Bar : card.Contains(mouse) ? CardOver : Card, chosen ? Bar : Edge);
                Put(g, "csgo.exe", card.X + 14, card.Y + 4, chosen ? Ink : FgStrong, bold);
                Put(g, Short("pid " + game.Pid + (game.Folder != "" ? ", " + game.Folder : ""), 32), card.X + 14 + Wide(g, "csgo.exe  ", bold), card.Y + 4, chosen ? InkDim : FgFaint);
                Color color;
                var state = StateText(game, out color);
                g.SmoothingMode = SmoothingMode.AntiAlias;
                // the colors are too pale for the light card, they are darker there
                Disc(g, card.X + 18, card.Y + 34, 4, chosen ? game.State == GameState.Loaded ? Ink : Color.FromArgb(color.R * 6 / 10, color.G * 6 / 10, color.B * 6 / 10) : color);
                g.SmoothingMode = SmoothingMode.None;
                Put(g, state, card.X + 30, card.Y + 23, chosen ? InkDim : FgDim);
                var mark = chosen ? "[x]" : "[ ]";
                Put(g, mark, card.Right - 14 - Wide(g, mark, bold), card.Y + 4, chosen ? Ink : FgFaint, bold);
            }
        }

        void DrawInfo(Graphics g)
        {
            if (Chosen != 0)
            {
                Box(g, InfoBox, "your dll");
                Row(g, 0, "file", NameOf(Chosen), Fg);
                Row(g, 1, "status", Here[Chosen] ? Fresh[Chosen] ? "new file" : "found" : Links[Chosen] == "" ? "gone" : Updating ? "on its way" : "not here", Here[Chosen] ? Fresh[Chosen] ? Yellow : Green : Links[Chosen] != "" && Updating ? Yellow : Red);
                Row(g, 2, "updates", Links[Chosen] != "" ? "from link" : "by you", Fg);
                if (OnWhen()) Panel(g, WhenBox, CardOver, Edge);
                Row(g, 3, "goes in", "[" + WhenNames[(int)Whens[Chosen]] + "]", FgStrong);
                return;
            }
            Box(g, InfoBox, "Nori");
            bool old = Newest != "" && Installed != Newest;
            var installed = !HaveDll ? "nothing" : Installed != "" ? Installed : "unknown";
            Row(g, 0, "installed", installed, !HaveDll ? Red : old ? Yellow : Newest != "" ? Green : Fg);
            Row(g, 1, "newest", Newest != "" ? Newest : Updating ? "checking" : "unknown", Newest != "" ? Fg : FgFaint);
            Row(g, 2, "loader", "v" + OwnVersion.ToString(2), Fg);
            Row(g, 3, "menu key", "insert", Fg);
        }

        void Row(Graphics g, int index, string name, string value, Color color)
        {
            float y = InfoBox.Y + 18 + index * 26;
            Put(g, name, InfoBox.X + 18, y, FgDim);
            Put(g, Short(value, 14), InfoBox.X + 18 + Wide(g, "installed  "), y, color);
        }

        // the newest lines at the bottom, long ones go on in the next line
        void DrawLog(Graphics g)
        {
            Box(g, LogBox, "log");
            const int lineHeight = 20;
            float textX = LogBox.X + 18 + Wide(g, "00:00:00  ");
            int letters = (int)((LogBox.Right - 14 - textX) / Wide(g, "0")), y = LogBox.Bottom - 6 - lineHeight;
            for (int i = Log.Count - 1; i >= 0; i--)
            {
                var parts = new List<string>();
                var rest = Log[i].Text;
                while (rest.Length > letters)
                {
                    int cut = rest.LastIndexOf(' ', letters);
                    if (cut <= 0) cut = letters;
                    parts.Add(rest.Substring(0, cut));
                    rest = rest.Substring(cut).TrimStart();
                }
                parts.Add(rest);
                y -= (parts.Count - 1) * lineHeight;
                if (y < LogBox.Y + 8) return;
                Put(g, Log[i].Time, LogBox.X + 18, y, FgFaint);
                for (int n = 0; n < parts.Count; n++) Put(g, parts[n], textX, y + n * lineHeight, Log[i].Color);
                y -= lineHeight;
            }
        }

        void DrawButton(Graphics g, Status now)
        {
            bool over = now.Click != null && Button.Contains(mouse);
            if (now.Click != null)
            {
                var accent = Accent(); // lighter under the mouse, darker while pressed
                var color = !over ? accent : pressed ? Mix(accent, Color.Black, 0.15f) : Mix(accent, Color.White, 0.3f);
                Panel(g, Button, color, color);
            }
            else
            {
                Panel(g, Button, Card, Edge);
                if (Updating && Progress > 0.0f) Fill(g, new Rectangle(Button.X + 1, Button.Y + 1, (int)((Button.Width - 2) * Math.Min(Progress, 1.0f)), Button.Height - 2), Grey(255, 50));
            }
            Put(g, now.Button, Button.X + (Button.Width - Wide(g, now.Button, bold)) / 2, Button.Y + 9, now.Click != null ? Ink : FgFaint, bold);

            const string check = "check for updates";
            Panel(g, CheckButton, CanCheck() && CheckButton.Contains(mouse) ? CardOver : Card, Edge);
            Put(g, check, CheckButton.X + (CheckButton.Width - Wide(g, check, bold)) / 2, CheckButton.Y + 9, CanCheck() ? FgStrong : FgFaint, bold);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            var now = Now();
            g.DrawImageUnscaled(backdrop, 0, 0);
            g.ScaleTransform(scale, scale);
            g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;

            Picture(g, mark, 13, 12, 20);
            Put(g, "nori", 44, 12, FgStrong, bold);
            Put(g, "loader", 44 + Wide(g, "nori  ", bold), 12, FgDim);
            Dot(g, MinBox, Fg, false);
            Dot(g, CloseBox, Red, true);
            using (var pen = new Pen(Line)) g.DrawLine(pen, 0, TitleHeight, W, TitleHeight);

            Picture(g, kanji, W - Side - 32, 62, 32, 0.22f); // "nori"
            bool served = !Updating && !Injecting && Selected() != null && Selected().State == GameState.Loaded;
            Picture(g, served ? bowl : logo, Side, 62, 64);
            Put(g, now.Title, Side + 80, 64, now.Color, big);
            Put(g, now.Text, Side + 80, 99, Fg);

            DrawSlots(g);
            DrawGames(g);
            DrawInfo(g);
            DrawLog(g);
            DrawButton(g, now);

            // status line with the light block
            int status = H - StatusHeight;
            Fill(g, new Rectangle(0, status, W, StatusHeight), Color.FromArgb(120, 0, 0, 0));
            using (var pen = new Pen(Line)) g.DrawLine(pen, 0, status, W, status);
            int block = (int)Wide(g, now.Word, bold) + 24;
            Fill(g, new Rectangle(0, status + 1, block, StatusHeight - 1), Accent());
            Put(g, now.Word, 12, status + 10, Ink, bold);
            Put(g, Found.Count == 0 ? "no game" : Found.Count == 1 ? "1 game" : Found.Count + " games", block + 14, status + 10, FgDim);
            float x = W - 16;
            var hints = new List<string>(); // from the right: what it does, the key
            if (now.Click != null) hints.AddRange(new[] { now.Button.StartsWith("inject") ? "inject" : now.Button, "enter" });
            if (CanCheck()) hints.AddRange(new[] { "update", "f5" });
            if (Dlls[1] != "" || Dlls[2] != "") hints.AddRange(new[] { "pick", "\u2190\u2192" });
            if (Chosen != 0) hints.AddRange(new[] { "clear", "del", "when", "tab" });
            if (Found.Count > 1) hints.AddRange(new[] { "game", "\u2191\u2193" });
            for (int i = 0; i < hints.Count; i++)
            {
                var hint = hints[i];
                bool key = i % 2 == 1;
                x -= Wide(g, hint, key ? bold : font);
                Put(g, hint, x, status + 10, key ? FgStrong : FgFaint, key ? bold : font);
                x -= key ? 18 : 8;
            }
            using (var pen = new Pen(Edge)) g.DrawRectangle(pen, 0, 0, W - 1, H - 1);
        }
    }

    // Asks for a file on the PC or a link
    internal class SlotDialog : Form
    {
        internal string Answer { get { return box.Text; } }
        readonly TextBox box;

        internal SlotDialog(int slot, string now, Font font, Font bold, float scale)
        {
            Text = "Slot " + slot;
            AutoScaleMode = AutoScaleMode.None;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = ShowInTaskbar = false;
            StartPosition = FormStartPosition.CenterParent;
            BackColor = Color.FromArgb(24, 24, 24);
            ForeColor = Color.FromArgb(214, 214, 214);
            ClientSize = new Size((int)(560 * scale), (int)(168 * scale));
            // the font of the loader is drawn in pixels, here nothing scales it
            var text = new Font(font.FontFamily, 16 * scale, GraphicsUnit.Pixel);
            var strong = new Font(bold.FontFamily, 16 * scale, GraphicsUnit.Pixel);
            Func<float, float, float, float, Rectangle> at = (x, y, w, h) => new Rectangle((int)(x * scale), (int)(y * scale), (int)(w * scale), (int)(h * scale));

            Controls.Add(new Label { Text = "a dll on your pc, or an https link to one", Font = strong, Bounds = at(20, 16, 520, 24), UseCompatibleTextRendering = true });
            box = new TextBox { Text = now, Font = new Font("Consolas", 15 * scale, GraphicsUnit.Pixel), Bounds = at(20, 46, 520, 26), BorderStyle = BorderStyle.FixedSingle, BackColor = Color.FromArgb(38, 38, 38), ForeColor = Color.FromArgb(240, 240, 240), MaxLength = 2000 };
            Controls.Add(box);
            Controls.Add(new Label { Text = "example: https://203.0.113.5/my.dll. only use files you trust.", Font = text, ForeColor = Color.FromArgb(140, 140, 140), Bounds = at(20, 80, 520, 24), UseCompatibleTextRendering = true });
            var browse = Add("browse", at(20, 118, 110, 34), strong, false);
            var cancel = Add("cancel", at(310, 118, 110, 34), strong, false);
            var save = Add("save", at(430, 118, 110, 34), strong, true);
            cancel.DialogResult = DialogResult.Cancel;
            save.DialogResult = DialogResult.OK;
            AcceptButton = save;
            CancelButton = cancel;
            browse.Click += delegate
            {
                using (var dialog = new OpenFileDialog { Title = "Pick a DLL for this slot", Filter = "DLL (*.dll)|*.dll", RestoreDirectory = true })
                    if (dialog.ShowDialog(this) == DialogResult.OK) { box.Text = dialog.FileName; save.Focus(); }
            };
            Shown += delegate { box.Focus(); box.SelectAll(); };
        }

        Button Add(string name, Rectangle where, Font font, bool main)
        {
            var button = new Button { Text = name, Bounds = where, Font = font, FlatStyle = FlatStyle.Flat, UseCompatibleTextRendering = true };
            button.BackColor = main ? Color.FromArgb(217, 217, 217) : Color.FromArgb(38, 38, 38);
            button.ForeColor = main ? Color.FromArgb(20, 20, 20) : Color.FromArgb(240, 240, 240);
            button.FlatAppearance.BorderColor = Color.FromArgb(100, 100, 100);
            Controls.Add(button);
            return button;
        }
    }

    [DllImport("user32.dll")]
    static extern bool SetProcessDPIAware();
    [DllImport("kernel32.dll")]
    static extern bool AttachConsole(int pid);

    [STAThread]
    static void Main(string[] args)
    {
        if (args.Length > 0 && args[0] == "--check")
        {
            AttachConsole(-1); // a program with a window has no console of its own
            Check();
            return;
        }

        if (args.Length >= 2 && args[0] == "--reserve")
        {
            int rpid; bool rok = false;
            if (int.TryParse(args[1], out rpid)) rok = ReserveCheatBase(rpid);
            try { File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "reserveresult.txt"), rok ? "ok" : "fail"); } catch { }
            return;
        }

        if (args.Length >= 3 && args[0] == "--load")
        {
            string lerr = "bad pid";
            int lpid;
            bool lok = false;
            if (int.TryParse(args[1], out lpid)) lok = Inject(lpid, args[2], false, out lerr, false);
            try { File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "loadresult.txt"), lok ? "ok" : "fail: " + lerr); } catch { }
            return;
        }

        if (args.Length >= 3 && args[0] == "--map")
        {
            string mapErr = "bad pid";
            int mpid;
            bool mok = false;
            if (int.TryParse(args[1], out mpid)) mok = ManualMap(mpid, args[2], out mapErr);
            try { File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "mapresult.txt"), mok ? "ok" : "fail: " + mapErr); } catch { }
            return;
        }

        justUpdated = args.Length > 0 && args[0] == "--updated";
        using (var mutex = new Mutex(false, "Local\\NoriLoader"))
        {
            bool alone;
            try { alone = mutex.WaitOne(justUpdated ? 10000 : 0); } // the one before still has to close
            catch (AbandonedMutexException) { alone = true; }
            if (!alone)
            {
                MessageBox.Show("The loader is already open.", "Nori Loader");
                return;
            }
            if (justUpdated)
                for (int i = 0; i < 20 && File.Exists(OldExePath); i++)
                {
                    TryDelete(OldExePath);
                    if (File.Exists(OldExePath)) Thread.Sleep(100);
                }
            else TryDelete(OldExePath); // the one before was still closing back then
            ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; // TLS 1.2 (GitHub requires it)
            SetProcessDPIAware();
            Application.EnableVisualStyles();
            Application.Run(new LoaderWindow(true));
        }
    }

    [DllImport("user32.dll")]
    static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    [DllImport("ntdll.dll")]
    static extern int NtCreateSection(out IntPtr section, uint access, IntPtr attrs, ref long maxSize, uint pageProtect, uint allocAttrs, IntPtr fileHandle);
    [DllImport("ntdll.dll")]
    static extern int NtMapViewOfSection(IntPtr section, IntPtr process, ref IntPtr baseAddr, UIntPtr zeroBits, UIntPtr commitSize, ref long sectionOffset, ref UIntPtr viewSize, uint inherit, uint allocationType, uint win32Protect);

    // Gamesense-style modules want a fixed 0x43310000..0x4360c000 block (0x2FC000 bytes). NexusLauncher reserves it with a
    // section mapped into the game; the block has to be there right when cs:go starts.
    static bool ReserveCheatBase(int pid)
    {
        IntPtr h = OpenProcess(0x1F0FFF, false, pid);
        if (h == IntPtr.Zero) return false;
        try
        {
            long size = 0x2FC000;
            IntPtr section;
            if (NtCreateSection(out section, 0xF, IntPtr.Zero, ref size, 0x40, 0x8000000, IntPtr.Zero) != 0) return false;
            try
            {
                IntPtr baseAddr = new IntPtr(0x43310000);
                long off = 0;
                UIntPtr viewSize = (UIntPtr)0x2FC000;
                int st = NtMapViewOfSection(section, h, ref baseAddr, UIntPtr.Zero, UIntPtr.Zero, ref off, ref viewSize, 1, 0, 0x40);
                if (st == 0) return true;
            }
            finally { CloseHandle(section); }
            return VirtualAllocEx(h, new IntPtr(0x43310000), 0x2FC000, 0x3000, 0x40) != IntPtr.Zero;
        }
        finally { CloseHandle(h); }
    }

    // Starts cs:go through Steam, so the launch options (-insecure) count
    static bool StartGame()
    {
        try
        {
            Process.Start(new ProcessStartInfo("steam://rungameid/4465480") { UseShellExecute = true }); // Counter-Strike: Global Offensive (legacy app), not 730 (that is cs2)
            return true;
        }
        catch { return false; }
    }

    // Nori finishes loading when the game's window gets its next message. In the background that can take until
    // somebody clicks into the game, so it gets a few empty ones.
    static void WakeUp(int pid)
    {
        try
        {
            using (var process = Process.GetProcessById(pid))
                for (int i = 0; i < 4; i++)
                {
                    PostMessage(process.MainWindowHandle, 0, IntPtr.Zero, IntPtr.Zero);
                    Thread.Sleep(150);
                }
        }
        catch { } // closed right now
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr GetProcAddress(IntPtr mod, IntPtr ordinal);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Ansi)]
    static extern IntPtr LoadLibraryA(string name);

    static uint U16(byte[] b, int o) { return BitConverter.ToUInt16(b, o); }
    static uint U32(byte[] b, int o) { return BitConverter.ToUInt32(b, o); }

    static bool ReadRemote(IntPtr h, IntPtr addr, byte[] buf)
    {
        IntPtr read;
        return ReadProcessMemory(h, addr, buf, new IntPtr(buf.Length), out read) && read.ToInt64() == buf.Length;
    }

    static string ReadRemoteString(IntPtr h, IntPtr addr)
    {
        var chars = new List<byte>();
        for (int i = 0; i < 256; i++)
        {
            var one = new byte[1];
            if (!ReadRemote(h, addr + i, one)) return "";
            if (one[0] == 0) break;
            chars.Add(one[0]);
        }
        return System.Text.Encoding.ASCII.GetString(chars.ToArray());
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint ResumeThread(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr OpenThread(uint access, bool inherit, int tid);
    [DllImport("ntdll.dll")]
    static extern int NtQueryInformationThread(IntPtr h, int cls, IntPtr buf, int size, out int ret);

    static IntPtr TebOf(IntPtr hThread)
    {
        IntPtr buf = Marshal.AllocHGlobal(0x40);
        try
        {
            int ret;
            if (NtQueryInformationThread(hThread, 0, buf, 0x40, out ret) != 0) return IntPtr.Zero;
            return new IntPtr(Marshal.ReadInt32(buf, 4));
        }
        finally { Marshal.FreeHGlobal(buf); }
    }

    // gives one thread its own TLS data and a TLS pointer array with our slot in it (copies the slots before)
    static bool SetTlsForThread(IntPtr h, IntPtr teb, int index, byte[] template)
    {
        if (teb == IntPtr.Zero) return false;
        IntPtr data = VirtualAllocEx(h, IntPtr.Zero, (uint)Math.Max(template.Length, 16), 0x3000, 0x04);
        if (data == IntPtr.Zero) return false;
        IntPtr w;
        if (template.Length > 0) WriteProcessMemory(h, data, template, (uint)template.Length, out w);
        IntPtr arr = VirtualAllocEx(h, IntPtr.Zero, 128 * 4, 0x3000, 0x04);
        if (arr == IntPtr.Zero) return false;
        var old = new byte[4];
        if (ReadRemote(h, teb + 0x2C, old)) // TEB->ThreadLocalStoragePointer
        {
            int oldArr = BitConverter.ToInt32(old, 0);
            if (oldArr != 0)
                for (int i = 0; i < 64; i++)
                {
                    var pv = new byte[4];
                    if (!ReadRemote(h, new IntPtr(oldArr + i * 4), pv)) break;
                    WriteProcessMemory(h, arr + i * 4, pv, 4, out w);
                }
        }
        WriteProcessMemory(h, arr + index * 4, BitConverter.GetBytes(data.ToInt32()), 4, out w);
        return WriteProcessMemory(h, teb + 0x2C, BitConverter.GetBytes(arr.ToInt32()), 4, out w);
    }

    // calls func(hinst, 1, NULL) in the game from a stub thread; the thread gets TLS when index >= 0
    static bool CallWithStub(IntPtr h, IntPtr func, IntPtr hinst, int index, byte[] tlsTemplate, out uint result, out string err, IntPtr scratch = default(IntPtr))
    {
        result = 0; err = "";
        var stub = new List<byte>();
        stub.AddRange(new byte[] { 0x6A, 0x00, 0x6A, 0x01 });
        stub.Add(0x68); stub.AddRange(BitConverter.GetBytes(hinst.ToInt32()));
        stub.Add(0xB8); stub.AddRange(BitConverter.GetBytes(func.ToInt32()));
        stub.AddRange(new byte[] { 0xFF, 0xD0, 0xC3 });
        var code = stub.ToArray();
        IntPtr stubMem = scratch; // the spare page after the image, so no extra allocation floats around in the game
        if (stubMem == IntPtr.Zero || code.Length > 0x1000)
        {
            stubMem = VirtualAllocEx(h, IntPtr.Zero, (uint)code.Length, 0x3000, 0x40);
            if (stubMem == IntPtr.Zero) { err = "VirtualAllocEx error " + Marshal.GetLastWin32Error(); return false; }
        }
        IntPtr w;
        WriteProcessMemory(h, stubMem, code, (uint)code.Length, out w);
        int tid;
        IntPtr th = CreateRemoteThread(h, IntPtr.Zero, 0, stubMem, IntPtr.Zero, 0x4 /* CREATE_SUSPENDED */, out tid);
        if (th == IntPtr.Zero) { err = "CreateRemoteThread error " + Marshal.GetLastWin32Error(); return false; }
        if (index >= 0) SetTlsForThread(h, TebOf(th), index, tlsTemplate);
        ResumeThread(th);
        uint wait = WaitForSingleObject(th, 10000);
        bool finished = wait == 0 && GetExitCodeThread(th, out result);
        CloseHandle(th);
        if (wait != 0) { err = "the game did not answer within 10 seconds. look in the game whether the menu opens with INSERT"; return false; }
        return finished;
    }

    // calls fn(a, b) in the game from a stub thread; the result is read back from scratch+0x100
    static bool RemoteCall2(IntPtr h, IntPtr fn, int a, int b, IntPtr scratch, out int result)
    {
        result = 0;
        var stub = new List<byte>();
        stub.Add(0x68); stub.AddRange(BitConverter.GetBytes(b));
        stub.Add(0x68); stub.AddRange(BitConverter.GetBytes(a));
        stub.Add(0xB8); stub.AddRange(BitConverter.GetBytes(fn.ToInt32()));
        stub.AddRange(new byte[] { 0xFF, 0xD0, 0xA3 });
        stub.AddRange(BitConverter.GetBytes(scratch.ToInt32() + 0x100));
        stub.AddRange(new byte[] { 0xC2, 0x04, 0x00 });
        IntPtr w;
        WriteProcessMemory(h, scratch, stub.ToArray(), (uint)stub.Count, out w);
        int tid;
        IntPtr th = CreateRemoteThread(h, IntPtr.Zero, 0, scratch, IntPtr.Zero, 0, out tid);
        if (th == IntPtr.Zero) return false;
        uint wait = WaitForSingleObject(th, 15000);
        CloseHandle(th);
        if (wait != 0) return false;
        var rr = new byte[4];
        if (!ReadRemote(h, scratch + 0x100, rr)) return false;
        result = BitConverter.ToInt32(rr, 0);
        return true;
    }

    static void MapLog(string line)
    {
        try { File.AppendAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "mapsteps.txt"), DateTime.Now.ToString("HH:mm:ss.fff") + " " + line + "\r\n"); }
        catch { }
    }

    // Manual mapping: the DLL is put into the game's memory by hand (headers, sections, relocations, imports,
    // TLS data/callbacks, DllMain), it never shows up in the game's module list. Only for 32-bit DLLs into 32-bit csgo.
    static bool ManualMap(int pid, string dllFile, out string err)
    {
        err = "";
        byte[] file;
        try { file = File.ReadAllBytes(dllFile); }
        catch (Exception e) { err = "can't read the file: " + e.Message.TrimEnd('.', ' '); return false; }
        if (file.Length < 0x100 || U16(file, 0) != 0x5A4D) { err = "not a dll"; return false; }
        int pe = (int)U32(file, 0x3C);
        if (pe <= 0 || pe + 0x100 > file.Length || U32(file, pe) != 0x4550) { err = "not a dll"; return false; }
        if (U16(file, pe + 4) != 0x14C) { err = "not a 32-bit dll, cs:go can't load it"; return false; }
        int sections = (int)U16(file, pe + 6);
        int optSize = (int)U16(file, pe + 20);
        int opt = pe + 24;
        if (U16(file, opt) != 0x10B) { err = "not a 32-bit dll"; return false; }
        uint entryRva = U32(file, opt + 16);
        uint imageBase = U32(file, opt + 28);
        uint sizeOfImage = U32(file, opt + 56);
        uint sizeOfHeaders = U32(file, opt + 60);
        int dd = opt + 96;
        uint importRva = U32(file, dd + 8);
        uint tlsRva = U32(file, dd + 9 * 8);

        IntPtr h = OpenProcess(0x1F0FFF, false, pid);
        if (h == IntPtr.Zero) { err = "OpenProcess error " + Marshal.GetLastWin32Error(); return false; }
        try
        {
            IntPtr remote = IntPtr.Zero;
            for (int attempt = 0; ; attempt++)
            {
                remote = VirtualAllocEx(h, new IntPtr(imageBase), sizeOfImage + 0x1000, 0x3000, 0x40);
                if (remote == IntPtr.Zero) remote = VirtualAllocEx(h, IntPtr.Zero, sizeOfImage + 0x1000, 0x3000, 0x40);
                if (remote != IntPtr.Zero || attempt >= 10) break;
                Thread.Sleep(500);
            }
            if (remote == IntPtr.Zero) { err = "VirtualAllocEx error " + Marshal.GetLastWin32Error(); return false; }
            MapLog("allocated at 0x" + remote.ToInt32().ToString("x") + " for pid " + pid + " (" + Path.GetFileName(dllFile) + ")");

            IntPtr w;
            var headers = new byte[sizeOfHeaders];
            Buffer.BlockCopy(file, 0, headers, 0, (int)Math.Min(sizeOfHeaders, (uint)file.Length));
            if (!WriteProcessMemory(h, remote, headers, (uint)headers.Length, out w)) { err = "WriteProcessMemory headers error " + Marshal.GetLastWin32Error(); return false; }

            int secTable = opt + optSize;
            var secVa = new List<uint>(); var secSpan = new List<uint>(); var secRaw = new List<uint>();
            for (int i = 0; i < sections; i++)
            {
                int sc = secTable + i * 40;
                uint vsize = U32(file, sc + 8), va = U32(file, sc + 12), rawSize = U32(file, sc + 16), rawPtr = U32(file, sc + 20);
                secVa.Add(va); secSpan.Add(vsize == 0 ? rawSize : vsize); secRaw.Add(rawPtr);
                uint size = Math.Min(vsize == 0 ? rawSize : vsize, rawSize);
                if (size == 0 || va == 0 || rawPtr + size > file.Length) continue;
                var data = new byte[size];
                Buffer.BlockCopy(file, (int)rawPtr, data, 0, (int)size);
                if (!WriteProcessMemory(h, remote + (int)va, data, size, out w)) { err = "WriteProcessMemory section error " + Marshal.GetLastWin32Error(); return false; }
            }

            // base relocations (HIGHLOW), only needed when it did not land where it wanted.
            // The relocation table is an RVA, so it has to be turned into a file offset through the sections
            int delta = remote.ToInt32() - (int)imageBase;
            if (delta != 0)
            {
                uint relocRva = U32(file, dd + 5 * 8), relocSize = U32(file, dd + 5 * 8 + 4);
                int relocOff = -1;
                for (int i = 0; i < secVa.Count; i++)
                    if (relocRva >= secVa[i] && relocRva < secVa[i] + secSpan[i])
                        relocOff = (int)(secRaw[i] + (relocRva - secVa[i]));
                if (relocOff >= 0 && relocOff + (long)relocSize <= file.Length)
                {
                    int p = relocOff, end = relocOff + (int)relocSize, moved = 0;
                    var r = new byte[4];
                    while (p + 8 <= end)
                    {
                        uint pageRva = U32(file, p), blockSize = U32(file, p + 4);
                        if (blockSize < 8 || p + (int)blockSize > end) break;
                        for (int q = p + 8; q + 2 <= p + (int)blockSize; q += 2)
                        {
                            int entry = (int)U16(file, q);
                            if ((entry >> 12) != 3) continue;
                            IntPtr at = remote + (int)pageRva + (entry & 0xFFF);
                            if (!ReadRemote(h, at, r)) continue;
                            BitConverter.GetBytes(BitConverter.ToInt32(r, 0) + delta).CopyTo(r, 0);
                            WriteProcessMemory(h, at, r, 4, out w);
                            moved++;
                        }
                        p += (int)blockSize;
                    }
                    MapLog("relocations applied: " + moved);
                }
                else MapLog("relocation table not found! rva 0x" + relocRva.ToString("x"));
            }

            MapLog("headers, sections and relocations written (delta " + delta + ")");
            // imports: resolved inside the game (LoadLibraryW + GetProcAddress through remote threads),
            // so the addresses belong to the game's own modules, not to the loader's copies
            if (importRva != 0)
            {
                IntPtr k32 = LoadLibraryA("kernel32.dll");
                IntPtr llw = GetProcAddress(k32, "LoadLibraryW");
                IntPtr gpa = GetProcAddress(k32, "GetProcAddress");
                IntPtr scratch = remote + (int)sizeOfImage;
                if (llw == IntPtr.Zero || gpa == IntPtr.Zero) { err = "kernel32 exports not found"; return false; }
                int namesOff = 0x140;
                var d = new byte[20];
                for (int i = 0; ; i++)
                {
                    if (!ReadRemote(h, remote + (int)importRva + i * 20, d)) break;
                    uint oft = BitConverter.ToUInt32(d, 0), nameRva = BitConverter.ToUInt32(d, 12), ft = BitConverter.ToUInt32(d, 16);
                    if (oft == 0 && nameRva == 0 && ft == 0) break;
                    string module = ReadRemoteString(h, remote + (int)nameRva);
                    var wname = System.Text.Encoding.Unicode.GetBytes(module + "\0");
                    IntPtr wbuf = scratch + 0x900;
                    WriteProcessMemory(h, wbuf, wname, (uint)wname.Length, out w);
                    int tid2; IntPtr th2 = CreateRemoteThread(h, IntPtr.Zero, 0, llw, wbuf, 0, out tid2);
                    if (th2 == IntPtr.Zero) { err = "CreateRemoteThread LoadLibraryW error " + Marshal.GetLastWin32Error(); return false; }
                    WaitForSingleObject(th2, 15000);
                    uint hmod = 0;
                    GetExitCodeThread(th2, out hmod);
                    CloseHandle(th2);
                    if (hmod == 0) { err = "could not load " + module + " in the game"; return false; }
                    int thunkRva = (int)(oft != 0 ? oft : ft);
                    for (int n = 0; ; n++)
                    {
                        var t = new byte[4];
                        if (!ReadRemote(h, remote + thunkRva + n * 4, t)) break;
                        uint thunk = BitConverter.ToUInt32(t, 0);
                        if (thunk == 0) break;
                        int arg2;
                        if ((thunk & 0x80000000) != 0) arg2 = (int)(thunk & 0xFFFF);
                        else
                        {
                            string fn = ReadRemoteString(h, remote + (int)thunk + 2);
                            var fb = System.Text.Encoding.ASCII.GetBytes(fn + "\0");
                            if (namesOff + fb.Length > 0x780) namesOff = 0x140;
                            WriteProcessMemory(h, scratch + namesOff, fb, (uint)fb.Length, out w);
                            arg2 = scratch.ToInt32() + namesOff;
                            namesOff += fb.Length;
                        }
                        int proc;
                        if (!RemoteCall2(h, gpa, (int)hmod, arg2, scratch, out proc) || proc == 0) { err = "could not find an import in " + module; return false; }
                        WriteProcessMemory(h, remote + (int)ft + n * 4, BitConverter.GetBytes(proc), 4, out w);
                    }
                }
            }

            MapLog("imports done");
            // TLS: the CRT has a TLS directory (data, index, callbacks). Give every thread its own TLS data
            // and slot, then run the TLS callbacks before DllMain
            int tlsIndex = -1;
            byte[] tlsTemplate = new byte[0];
            if (tlsRva != 0)
            {
                var t = new byte[24];
                if (ReadRemote(h, remote + (int)tlsRva, t))
                {
                    uint rawStart = BitConverter.ToUInt32(t, 0), rawEnd = BitConverter.ToUInt32(t, 4), addrIndex = BitConverter.ToUInt32(t, 8), addrCb = BitConverter.ToUInt32(t, 12), zeroFill = BitConverter.ToUInt32(t, 16);
                    int rawSize = (int)(rawEnd - rawStart);
                    MapLog("tls dir raw 0x" + rawStart.ToString("x") + "-0x" + rawEnd.ToString("x") + " index ptr 0x" + addrIndex.ToString("x") + " callbacks 0x" + addrCb.ToString("x"));
                    if (rawSize >= 0 && rawSize < 0x1000)
                    {
                        tlsIndex = 64; // well past the TLS slots the loader uses
                        tlsTemplate = new byte[rawSize + (int)Math.Min(zeroFill, 0x1000u)];
                        if (rawSize > 0)
                        {
                            var raw = new byte[rawSize];
                            if (ReadRemote(h, new IntPtr((int)rawStart), raw)) Buffer.BlockCopy(raw, 0, tlsTemplate, 0, rawSize);
                        }
                        IntPtr tw;
                        if (addrIndex != 0) WriteProcessMemory(h, new IntPtr((int)addrIndex), BitConverter.GetBytes(tlsIndex), 4, out tw);
                        if (addrCb != 0)
                        {
                            for (int ci = 0; ci < 32; ci++)
                            {
                                var cp = new byte[4];
                                if (!ReadRemote(h, new IntPtr((int)addrCb + ci * 4), cp)) break;
                                int cb = BitConverter.ToInt32(cp, 0);
                                MapLog("tls callback entry " + ci + " = 0x" + cb.ToString("x"));
                                if (cb == 0) break;
                                uint cres; string cerr;
                                bool cok = CallWithStub(h, new IntPtr(cb), remote, tlsIndex, tlsTemplate, out cres, out cerr, remote + (int)sizeOfImage);
                                MapLog("tls callback 0x" + cb.ToString("x") + " ok=" + cok + " result 0x" + cres.ToString("x") + " " + cerr);
                            }
                        }
                    }
                }
            }
            if (tlsIndex >= 0)
            {
                try
                {
                    using (var proc = Process.GetProcessById(pid))
                        foreach (ProcessThread pt in proc.Threads)
                        {
                            IntPtr ht = OpenThread(0x0048, false, pt.Id); // QUERY_INFORMATION | SET_INFORMATION
                            if (ht == IntPtr.Zero) continue;
                            try { SetTlsForThread(h, TebOf(ht), tlsIndex, tlsTemplate); }
                            finally { CloseHandle(ht); }
                        }
                }
                catch { }
            }

            MapLog("tls index " + tlsIndex + " set on all threads");
            // call DllMain(hinst, DLL_PROCESS_ATTACH, NULL) from a little stub thread
            MapLog("calling DllMain at 0x" + (remote.ToInt32() + (int)entryRva).ToString("x"));
            uint result; string dErr;
            if (!CallWithStub(h, remote + (int)entryRva, remote, tlsIndex, tlsTemplate, out result, out dErr, remote + (int)sizeOfImage))
            {
                err = dErr != "" ? dErr : "the dll would not attach to the game (its entry returned false)";
                return false;
            }
            MapLog("DllMain returned 0x" + result.ToString("x") + " " + dErr);
            if (result == 0 || result >= 0x80000000) { err = "the dll crashed or would not attach to the game (its entry returned 0x" + result.ToString("x") + ")"; return false; }
            return true;
        }
        finally { CloseHandle(h); }
    }

    static bool Inject(int pid, string dll, bool ours, out string err, bool manualMap = false)
    {
        err = "";
        if (manualMap) return ManualMap(pid, dll, out err);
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
            if (!finished || result == 0) { err = "the game could not load " + Path.GetFileName(dll) + ". " + (!ours ? "some cheats say that although they work, look whether its menu opens. if not, it may need other files, or an antivirus blocks it" : "is " + LaunchOption + " in the launch options of the game? if it is, an antivirus may block the file"); return false; }
            return true;
        }
        finally { CloseHandle(h); }
    }
}
