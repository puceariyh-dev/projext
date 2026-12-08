using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Windows.Forms;

namespace WindowsFormsApp2
{
    public static class AntiDebug
    {
        [DllImport("kernel32.dll")]
        private static extern bool IsDebuggerPresent();

        [DllImport("kernel32.dll")]
        private static extern bool CheckRemoteDebuggerPresent(IntPtr hProcess, ref bool isDebuggerPresent);

        private static readonly string[] Blacklist =
        {
            "dnspy", "x64dbg", "x32dbg", "ollydbg", "ida", "ida64",
            "cheatengine", "processhacker", "scylla", "hxd", "wireshark"
        };

        // Replace with real SHA256 after building your EXE
        private const string OriginalHash = "PUT_YOUR_SHA256_HERE";

        public static void CheckProtection()
        {
            if (Debugger.IsAttached || IsDebuggerPresent())
            {
                Kill("Debugger detected");
                return;
            }

            bool remote = false;
            CheckRemoteDebuggerPresent(Process.GetCurrentProcess().Handle, ref remote);
            if (remote)
            {
                Kill("Remote debugger detected");
                return;
            }

            var running = Process.GetProcesses().Select(p => p.ProcessName.ToLower()).ToList();
            foreach (var bad in Blacklist)
            {
                if (running.Any(p => p.Contains(bad)))
                {
                    Kill($"Tool detected: {bad}");
                    return;
                }
            }

            if (!string.IsNullOrEmpty(OriginalHash) && OriginalHash != "PUT_YOUR_SHA256_HERE")
            {
                if (!VerifyIntegrity())
                {
                    Kill("File integrity failed (modified)");
                    return;
                }
            }
        }

        private static bool VerifyIntegrity()
        {
            try
            {
                string path = Application.ExecutablePath;
                using (var sha = SHA256.Create())
                {
                    byte[] hash = sha.ComputeHash(File.ReadAllBytes(path));
                    string current = BitConverter.ToString(hash).Replace("-", "");
                    return current.Equals(OriginalHash, StringComparison.OrdinalIgnoreCase);
                }
            }
            catch
            {
                return false;
            }
        }

        private static void Kill(string reason)
        {
            MessageBox.Show(
                $"{reason}\n\nApplication will now close.",
                "Security",
                MessageBoxButtons.OK,
                MessageBoxIcon.Error);

            Environment.Exit(0);
        }
    }
}
