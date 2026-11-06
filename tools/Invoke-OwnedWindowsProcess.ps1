param(
    [Parameter(Mandatory=$true)][string]$CommandLine,
    [Parameter(Mandatory=$true)][string]$WorkingDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateRange(1,600)][int]$TimeoutSeconds = 300
)
$ErrorActionPreference = 'Stop'
if (Test-Path $OutputDirectory) { throw 'Output directory already exists; retain prior evidence' }
if (-not (Test-Path $WorkingDirectory -PathType Container)) { throw 'Working directory missing' }
New-Item $OutputDirectory -ItemType Directory | Out-Null
$OutputDirectory = (Resolve-Path $OutputDirectory).Path
Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
public static class JdspOwnedProcess {
    [StructLayout(LayoutKind.Sequential)] struct Security { public int Length; public IntPtr Descriptor; public int Inherit; }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)] struct Startup {
        public uint Size; public string Reserved, Desktop, Title;
        public uint X,Y,XSize,YSize,XCount,YCount,Fill,Flags;
        public ushort Show,ReservedSize; public IntPtr ReservedBytes,Input,Output,Error;
    }
    [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr Process,Thread; public uint ProcessId,ThreadId; }
    [StructLayout(LayoutKind.Sequential)] struct BasicLimit {
        public long ProcessTime,JobTime; public uint Flags;
        public UIntPtr MinWorking,MaxWorking; public uint ActiveLimit; public UIntPtr Affinity; public uint Priority,Scheduling;
    }
    [StructLayout(LayoutKind.Sequential)] struct Io { public ulong ReadOps,WriteOps,OtherOps,ReadBytes,WriteBytes,OtherBytes; }
    [StructLayout(LayoutKind.Sequential)] struct ExtendedLimit { public BasicLimit Basic; public Io IO; public UIntPtr ProcessMemory,JobMemory,PeakProcess,PeakJob; }
    [StructLayout(LayoutKind.Sequential)] struct Accounting { public long User,Kernel,PeriodUser,PeriodKernel; public uint Faults,Total,Active,Terminated; }
    public sealed class Result {
        public uint ProcessId,ExitCode,ActiveAtRootExit,ActiveAfterCleanup;
        public bool JobAssigned,TimedOut,TerminatedDescendants;
    }
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateJobObject(IntPtr attributes,string name);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool SetInformationJobObject(IntPtr job,int kind,ref ExtendedLimit info,uint size);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool QueryInformationJobObject(IntPtr job,int kind,out Accounting info,uint size,IntPtr returned);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool AssignProcessToJobObject(IntPtr job,IntPtr process);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool TerminateJobObject(IntPtr job,uint code);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool TerminateProcess(IntPtr process,uint code);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr handle,uint milliseconds);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process,out uint code);
    [DllImport("kernel32.dll",SetLastError=true)] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr CreateFile(string name,uint access,uint share,ref Security security,uint disposition,uint flags,IntPtr template);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool CreateProcess(string application,StringBuilder command,IntPtr processAttributes,IntPtr threadAttributes,bool inherit,uint flags,IntPtr environment,string directory,ref Startup startup,out ProcessInfo info);
    static void Check(bool value,string operation) { if(!value)throw new Win32Exception(Marshal.GetLastWin32Error(),operation); }
    static uint Active(IntPtr job) { Accounting a;Check(QueryInformationJobObject(job,1,out a,(uint)Marshal.SizeOf(typeof(Accounting)),IntPtr.Zero),"Query job");return a.Active; }
    static IntPtr Open(string path,uint access,uint disposition) {
        var s=new Security {Length=Marshal.SizeOf(typeof(Security)),Inherit=1};
        var h=CreateFile(path,access,3,ref s,disposition,0,IntPtr.Zero);
        Check(h!=new IntPtr(-1),"Open process log/input");return h;
    }
    public static Result Run(string command,string directory,string stdout,string stderr,int timeout) {
        IntPtr job=IntPtr.Zero,output=IntPtr.Zero,error=IntPtr.Zero,input=IntPtr.Zero;
        var process=new ProcessInfo(); bool created=false,assigned=false,finished=false;
        try {
            job=CreateJobObject(IntPtr.Zero,null);Check(job!=IntPtr.Zero,"Create job");
            var limit=new ExtendedLimit();limit.Basic.Flags=0x2000; // KILL_ON_JOB_CLOSE
            Check(SetInformationJobObject(job,9,ref limit,(uint)Marshal.SizeOf(typeof(ExtendedLimit))),"Set kill-on-close");
            output=Open(stdout,0x40000000,2);error=Open(stderr,0x40000000,2);input=Open("NUL",0x80000000,3);
            var startup=new Startup {Size=(uint)Marshal.SizeOf(typeof(Startup)),Flags=0x100,Input=input,Output=output,Error=error};
            Check(CreateProcess(null,new StringBuilder(command),IntPtr.Zero,IntPtr.Zero,true,0x08000004,IntPtr.Zero,directory,ref startup,out process),"Create suspended child");created=true;
            Check(AssignProcessToJobObject(job,process.Process),"Assign suspended child");assigned=true;
            Check(ResumeThread(process.Thread)!=0xffffffff,"Resume owned child");
            var result=new Result {ProcessId=process.ProcessId,JobAssigned=true};
            uint wait=WaitForSingleObject(process.Process,checked((uint)timeout*1000));
            Check(wait==0 || wait==258,"Wait for owned process");result.TimedOut=wait==258;
            result.ActiveAtRootExit=Active(job);
            if(result.TimedOut || result.ActiveAtRootExit!=0) {
                Check(TerminateJobObject(job,result.TimedOut?124u:125u),"Terminate remaining job");
                result.TerminatedDescendants=true;
            }
            Check(WaitForSingleObject(process.Process,10000)==0,"Wait after cleanup");
            uint code;Check(GetExitCodeProcess(process.Process,out code),"Get exit status");result.ExitCode=result.TimedOut?124u:code;
            var elapsed=Stopwatch.StartNew();
            while(Active(job)!=0 && elapsed.ElapsedMilliseconds<10000)Thread.Sleep(10);
            result.ActiveAfterCleanup=Active(job);Check(result.ActiveAfterCleanup==0,"Drain owned descendants");
            finished=true;return result;
        } finally {
            if(created && !finished) {
                if(assigned)TerminateJobObject(job,126);else TerminateProcess(process.Process,126);
                WaitForSingleObject(process.Process,10000);
            }
            // Closing the final job handle is a second kill boundary even after an exception.
            if(job!=IntPtr.Zero)CloseHandle(job);
            if(process.Thread!=IntPtr.Zero)CloseHandle(process.Thread);
            if(process.Process!=IntPtr.Zero)CloseHandle(process.Process);
            foreach(var h in new[]{input,output,error})if(h!=IntPtr.Zero && h!=new IntPtr(-1))CloseHandle(h);
        }
    }
}
'@
try {
    $result = [JdspOwnedProcess]::Run($CommandLine, (Resolve-Path $WorkingDirectory).Path, (Join-Path $OutputDirectory 'stdout.log'), (Join-Path $OutputDirectory 'stderr.log'), $TimeoutSeconds)
    $result | Add-Member -NotePropertyName CommandLine -NotePropertyValue $CommandLine
    $result | Add-Member -NotePropertyName WorkingDirectory -NotePropertyValue $WorkingDirectory
    $result | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $OutputDirectory 'result.json') -Encoding UTF8
    if ($result.TimedOut) { exit 124 }
    if ($result.ExitCode -gt [int]::MaxValue) { exit 1 }
    exit ([int]$result.ExitCode)
} catch {
    [pscustomobject]@{ Failed=$true; Error=$_.Exception.Message; CommandLine=$CommandLine } | ConvertTo-Json | Set-Content (Join-Path $OutputDirectory 'result.json') -Encoding UTF8
    throw
}
