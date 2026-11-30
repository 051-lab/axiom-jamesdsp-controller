using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace AxiomJamesDSPController;

/// <summary>Windows-only processor lifetime. Child starts suspended and is assigned
/// before Resume. Only stdin/stdout/stderr handles are inherited. Control calls
/// serialize cleanup; output callbacks never need the UI to complete a read.</summary>
public sealed class OwnedProcessor : IDisposable
{
    private readonly object gate=new();
    private SafeFileHandle? job,thread;
    private StreamReader? output,error;
    private Process? process;
    private Task readers=Task.CompletedTask;
    private bool resumed,reading,disposed;
    private uint lastActive;
    private long oversizedLines;
    public long OversizedLines=>Interlocked.Read(ref oversizedLines);
    public bool IsAssigned {get; private set;}
    private Exception? lifecycleError;
    public Exception? LifecycleError {get=>Volatile.Read(ref lifecycleError);private set=>Interlocked.CompareExchange(ref lifecycleError,value,null);}
    public Process Process=>process ?? throw new InvalidOperationException("Processor not created");
    public Task ReaderCompletion=>readers;
    public uint ActiveProcessCount {get {lock(gate)return job is {IsClosed:false}?QueryActive():lastActive;}}
    private OwnedProcessor(){}

    public static OwnedProcessor CreateSuspended(string executable,string arguments,string directory)
    {
        if(!OperatingSystem.IsWindows())throw new PlatformNotSupportedException("Windows Job ownership required");
        var owner=new OwnedProcessor();var info=new ProcessInfo();bool created=false,assigned=false;
        IntPtr readOut=IntPtr.Zero,writeOut=IntPtr.Zero,readError=IntPtr.Zero,writeError=IntPtr.Zero,input=IntPtr.Zero,list=IntPtr.Zero,handles=IntPtr.Zero;
        bool initialized=false;
        try
        {
            owner.job=new(CreateJobObject(IntPtr.Zero,null),true);Check(!owner.job.IsInvalid,"Create job");
            var limits=new ExtendedLimit();limits.Basic.Flags=0x2000;
            Check(SetInformationJobObject(owner.job,9,ref limits,(uint)Marshal.SizeOf<ExtendedLimit>()),"Set kill-on-close");
            var security=new Security{Length=Marshal.SizeOf<Security>(),Inherit=1};
            Check(CreatePipe(out readOut,out writeOut,ref security,0),"Create stdout pipe");
            Check(CreatePipe(out readError,out writeError,ref security,0),"Create stderr pipe");
            Check(SetHandleInformation(readOut,1,0) && SetHandleInformation(readError,1,0),"Protect parent pipe handles");
            input=CreateFile("NUL",0x80000000,3,ref security,3,0,IntPtr.Zero);Check(input!=new IntPtr(-1),"Open stdin");
            IntPtr bytes=IntPtr.Zero;InitializeProcThreadAttributeList(IntPtr.Zero,1,0,ref bytes);Check(bytes!=IntPtr.Zero,"Size explicit handle list");
            list=Marshal.AllocHGlobal(bytes);Check(InitializeProcThreadAttributeList(list,1,0,ref bytes),"Initialize explicit handle list");initialized=true;
            handles=Marshal.AllocHGlobal(3*IntPtr.Size);Marshal.WriteIntPtr(handles,0,input);Marshal.WriteIntPtr(handles,IntPtr.Size,writeOut);Marshal.WriteIntPtr(handles,2*IntPtr.Size,writeError);
            Check(UpdateProcThreadAttribute(list,0,(IntPtr)0x20002,handles,(IntPtr)(3*IntPtr.Size),IntPtr.Zero,IntPtr.Zero),"Restrict inherited handles");
            var startup=new StartupEx{Startup=new Startup{Size=(uint)Marshal.SizeOf<StartupEx>(),Flags=0x100,Input=input,Output=writeOut,Error=writeError},Attributes=list};
            var command=new StringBuilder(Quote(executable)+" "+arguments);
            Check(CreateProcess(executable,command,IntPtr.Zero,IntPtr.Zero,true,0x08080004,IntPtr.Zero,directory,ref startup,out info),"Create suspended processor");created=true;
            Check(AssignProcessToJobObject(owner.job,info.Process),"Assign suspended processor");assigned=true;owner.IsAssigned=true;
            owner.thread=new(info.Thread,true);info.Thread=IntPtr.Zero;
            owner.process=Process.GetProcessById(checked((int)info.ProcessId));
            // Capture our own process handle before closing the creation handle.
            _=owner.process.Handle;
            owner.output=Reader(ref readOut);owner.error=Reader(ref readError);
            owner.lastActive=owner.QueryActive();
            owner.process.Exited+=(_,_)=>{try{owner.StopAndWait(TimeSpan.FromSeconds(2));}catch(Exception failure){owner.LifecycleError=failure;}};
            owner.process.EnableRaisingEvents=true;
            return owner;
        }
        catch
        {
            if(created && !assigned){TerminateProcess(info.Process,126);WaitForSingleObject(info.Process,2000);}
            owner.Dispose();throw;
        }
        finally
        {
            if(initialized)DeleteProcThreadAttributeList(list);
            if(list!=IntPtr.Zero)Marshal.FreeHGlobal(list);if(handles!=IntPtr.Zero)Marshal.FreeHGlobal(handles);
            foreach(var handle in new[]{readOut,readError,writeOut,writeError,input,info.Process,info.Thread})
                if(handle!=IntPtr.Zero && handle!=new IntPtr(-1))CloseHandle(handle);
        }
    }
    private static StreamReader Reader(ref IntPtr handle)
    {
        var safe=new SafeFileHandle(handle,true);handle=IntPtr.Zero;
        try{return new StreamReader(new FileStream(safe,FileAccess.Read,4096,false),new UTF8Encoding(false,false),true,4096);}
        catch{safe.Dispose();throw;}
    }
    public void BeginRead(Action<string> stdout,Action<string> stderr)
    {
        lock(gate)
        {
            ObjectDisposedException.ThrowIf(disposed,this);
            if(reading)throw new InvalidOperationException("Readers already started");reading=true;
            readers=Task.WhenAll(Read(output!,stdout),Read(error!,stderr));
        }
    }
    private async Task Read(StreamReader reader,Action<string> receive)
    {
        try
        {
            await BoundedLineReader.ReadAsync(reader,line=>
            {try{receive(line);}catch(Exception failure){LifecycleError=failure;}},
                ()=>Interlocked.Increment(ref oversizedLines)).ConfigureAwait(false);
        }
        catch(Exception failure) when(failure is IOException or ObjectDisposedException){if(!disposed)LifecycleError=failure;}
    }
    public void Resume()
    {
        lock(gate)
        {
            ObjectDisposedException.ThrowIf(disposed,this);
            if(resumed || thread is null)throw new InvalidOperationException("Processor already resumed");
            Check(ResumeThread(thread)!=uint.MaxValue,"Resume owned processor");resumed=true;thread.Dispose();thread=null;
        }
    }
    public bool StopAndWait(TimeSpan timeout)
    {
        if(timeout<TimeSpan.Zero || timeout>TimeSpan.FromSeconds(10))throw new ArgumentOutOfRangeException(nameof(timeout));
        lock(gate)
        {
            if(job is null || job.IsClosed)return lastActive==0;
            if(QueryActive()!=0)Check(TerminateJobObject(job,125),"Stop owned processor job");
            var elapsed=Stopwatch.StartNew();
            while(QueryActive()!=0 && elapsed.Elapsed<timeout)Thread.Sleep(10);
            return lastActive==0;
        }
    }
    public void Dispose()
    {
        Task completion;
        lock(gate)
        {
            if(disposed)return;
            try{if(!StopAndWait(TimeSpan.FromSeconds(2)))LifecycleError=new TimeoutException("Owned job did not drain before deadline");}
            catch(Exception failure){LifecycleError=failure;}
            finally
            {
                disposed=true;job?.Dispose();job=null;thread?.Dispose();thread=null;
                output?.Dispose();error?.Dispose();process?.Dispose();completion=readers;
            }
        }
        try{completion.Wait(2000);}catch(AggregateException failure){LifecycleError=failure;}
    }
    private uint QueryActive()
    {
        Check(QueryInformationJobObject(job!,1,out var accounting,(uint)Marshal.SizeOf<Accounting>(),IntPtr.Zero),"Query owned job");return lastActive=accounting.Active;
    }
    private static string Quote(string value)
    {
        var text=new StringBuilder("\"");int slashes=0;
        foreach(var c in value){if(c=='\\'){slashes++;continue;}if(c=='"'){text.Append('\\',slashes*2+1).Append('"');slashes=0;continue;}text.Append('\\',slashes).Append(c);slashes=0;}
        return text.Append('\\',slashes*2).Append('"').ToString();
    }
    private static void Check(bool value,string operation){if(!value)throw new Win32Exception(Marshal.GetLastWin32Error(),operation);}
    [StructLayout(LayoutKind.Sequential)] private struct Security {public int Length;public IntPtr Descriptor;public int Inherit;}
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] private struct Startup {public uint Size;public string? Reserved,Desktop,Title;public uint X,Y,XSize,YSize,XCount,YCount,Fill,Flags;public ushort Show,ReservedSize;public IntPtr ReservedBytes,Input,Output,Error;}
    [StructLayout(LayoutKind.Sequential)] private struct StartupEx {public Startup Startup;public IntPtr Attributes;}
    [StructLayout(LayoutKind.Sequential)] private struct ProcessInfo {public IntPtr Process,Thread;public uint ProcessId,ThreadId;}
    [StructLayout(LayoutKind.Sequential)] private struct BasicLimit {public long ProcessTime,JobTime;public uint Flags;public UIntPtr MinWorking,MaxWorking;public uint ActiveLimit;public UIntPtr Affinity;public uint Priority,Scheduling;}
    [StructLayout(LayoutKind.Sequential)] private struct Io {public ulong ReadOps,WriteOps,OtherOps,ReadBytes,WriteBytes,OtherBytes;}
    [StructLayout(LayoutKind.Sequential)] private struct ExtendedLimit {public BasicLimit Basic;public Io IO;public UIntPtr ProcessMemory,JobMemory,PeakProcess,PeakJob;}
    [StructLayout(LayoutKind.Sequential)] private struct Accounting {public long User,Kernel,PeriodUser,PeriodKernel;public uint Faults,Total,Active,Terminated;}
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] private static extern IntPtr CreateJobObject(IntPtr security,string? name);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool SetInformationJobObject(SafeFileHandle job,int kind,ref ExtendedLimit info,uint size);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool QueryInformationJobObject(SafeFileHandle job,int kind,out Accounting info,uint size,IntPtr returned);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool AssignProcessToJobObject(SafeFileHandle job,IntPtr process);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool TerminateJobObject(SafeFileHandle job,uint code);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool TerminateProcess(IntPtr process,uint code);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern uint WaitForSingleObject(IntPtr handle,uint timeout);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern uint ResumeThread(SafeFileHandle thread);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool CreatePipe(out IntPtr read,out IntPtr write,ref Security security,uint size);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool SetHandleInformation(IntPtr handle,uint mask,uint flags);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] private static extern IntPtr CreateFile(string path,uint access,uint share,ref Security security,uint disposition,uint flags,IntPtr template);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool InitializeProcThreadAttributeList(IntPtr list,int count,int flags,ref IntPtr size);
    [DllImport("kernel32.dll",SetLastError=true)] private static extern bool UpdateProcThreadAttribute(IntPtr list,uint flags,IntPtr attribute,IntPtr value,IntPtr size,IntPtr previous,IntPtr returned);
    [DllImport("kernel32.dll")] private static extern void DeleteProcThreadAttributeList(IntPtr list);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,EntryPoint="CreateProcessW",ExactSpelling=true,SetLastError=true)] private static extern bool CreateProcess(string application,StringBuilder command,IntPtr processAttributes,IntPtr threadAttributes,bool inherit,uint flags,IntPtr environment,string directory,ref StartupEx startup,out ProcessInfo info);
}
