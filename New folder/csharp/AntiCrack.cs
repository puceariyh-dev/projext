using System;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace INTERNAL_X_CHEAT
{
    public static class AntiCrack
    {
        private static readonly string[] Blacklist =
        {
            "dnspy", "x64dbg", "x32dbg", "ollydbg", "ida", "ida64", "idag", "idaw",
            "cheatengine", "cheat engine", "processhacker", "process hacker",
            "scylla", "megadumper", "hxd", "wireshark", "fiddler", "httpdebugger",
            "pestudio", "lordpe", "importrec", "xenos", "extreme injector",
            "ksdumper", "joebox", "sandboxie", "vmtoolsd", "vboxservice"
        };

        public static string GetDetectedName()
        {
            // Fast process scan first
            foreach (var proc in Process.GetProcesses())
            {
                try
                {
                    string name = proc.ProcessName.ToLower();
                    foreach (var bad in Blacklist)
                    {
                        if (name.Contains(bad))
                            return bad;
                    }
                }
                catch { }
            }

            // Lightweight file scan (Desktop + Downloads only)
            string[] safePaths =
            {
                Environment.GetFolderPath(Environment.SpecialFolder.Desktop),
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads")
            };

            foreach (var path in safePaths)
            {
                try
                {
                    if (!Directory.Exists(path)) continue;

                    foreach (var file in Directory.EnumerateFiles(path, "*.exe", SearchOption.TopDirectoryOnly))
                    {
                        string fileName = Path.GetFileName(file).ToLower();
                        foreach (var bad in Blacklist)
                        {
                            if (fileName.Contains(bad))
                                return bad;
                        }
                    }
                }
                catch { }
            }

            return null;
        }
    }
}
