using System;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace WindowsFormsApp2
{
    public static class AntiDllInjection
    {
        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr GetModuleHandle(string lpModuleName);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr GetProcAddress(IntPtr hModule, string lpProcName);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool WriteProcessMemory(IntPtr hProcess, IntPtr lpBaseAddress, byte[] lpBuffer, uint nSize, out int lpNumberOfBytesWritten);

        [DllImport("kernel32.dll")]
        private static extern bool SetProcessMitigationPolicy(int MitigationPolicy, ref PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY lpBuffer, int dwLength);

        [StructLayout(LayoutKind.Sequential)]
        public struct PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY
        {
            public uint Flags;
        }

        public static void ApplyBasicMitigations()
        {
            try
            {
                // Optional: enable Microsoft signed only (can break some injectors)
                PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY policy = new PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY();
                policy.Flags = 1; // MicrosoftSignedOnly
                SetProcessMitigationPolicy(8, ref policy, Marshal.SizeOf(typeof(PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY)));
            }
            catch { }
        }

        public static void CheckAndReportDebugger()
        {
            // Keep empty or expand with your webhook logic if needed
            // Original was empty - left intentional
        }
    }
}
