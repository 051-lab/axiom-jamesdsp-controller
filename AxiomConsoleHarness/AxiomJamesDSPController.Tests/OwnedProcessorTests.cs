using System.ComponentModel;
using System.Diagnostics;
using AxiomJamesDSPController;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class OwnedProcessorTests
{
    private static string Probe=>Environment.GetEnvironmentVariable("JDSP_PROCESS_PROBE_EXE") ?? throw new InvalidOperationException("Supply the built ProcessProbe executable");
    [Fact,Trait("Category","NativeProcessIntegration")]
    public async Task AdmissionPrecedesExecutionAndOutputAndExitAreOwned()
    {
        using var child=OwnedProcessor.CreateSuspended(Probe,"normal",Path.GetDirectoryName(Probe)!);
        Assert.True(child.IsAssigned);Assert.Equal(1U,child.ActiveProcessCount);
        var stdout=new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
        var stderr=new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);
        child.BeginRead(line=>stdout.TrySetResult(line),line=>stderr.TrySetResult(line));
        Assert.NotSame(stdout.Task,await Task.WhenAny(stdout.Task,Task.Delay(100)));
        child.Resume();Assert.Equal("owned stdout",await stdout.Task.WaitAsync(TimeSpan.FromSeconds(5)));
        Assert.Equal("owned stderr",await stderr.Task.WaitAsync(TimeSpan.FromSeconds(5)));
        Assert.True(child.Process.WaitForExit(5000));Assert.Equal(7,child.Process.ExitCode);
        await child.ReaderCompletion.WaitAsync(TimeSpan.FromSeconds(5));
        Assert.True(child.StopAndWait(TimeSpan.FromSeconds(2)));Assert.Equal(0U,child.ActiveProcessCount);
    }
    [Theory,Trait("Category","NativeProcessIntegration")]
    [InlineData("tree")][InlineData("orphan")]
    public async Task StopOrRootExitDrainsGrandchildren(string mode)
    {
        using var owner=OwnedProcessor.CreateSuspended(Probe,mode,Path.GetDirectoryName(Probe)!);
        var pid=new TaskCompletionSource<int>(TaskCreationOptions.RunContinuationsAsynchronously);
        owner.BeginRead(line=>{if(line.StartsWith("CHILD="))pid.TrySetResult(int.Parse(line[6..]));},_=>{});
        owner.Resume();var childPid=await pid.Task.WaitAsync(TimeSpan.FromSeconds(5));
        Process? leaf=null;try{leaf=Process.GetProcessById(childPid);_ =leaf.Handle;}catch(ArgumentException){}
        if(mode=="tree")Assert.True(owner.StopAndWait(TimeSpan.FromSeconds(2)));
        else Assert.True(owner.Process.WaitForExit(5000));
        if(leaf is not null){using(leaf)Assert.True(leaf.WaitForExit(5000));}
        Assert.True(owner.StopAndWait(TimeSpan.FromSeconds(2)));Assert.Equal(0U,owner.ActiveProcessCount);
        await owner.ReaderCompletion.WaitAsync(TimeSpan.FromSeconds(5));
    }
    [Fact,Trait("Category","NativeProcessIntegration")]
    public void DisposeBeforeResumeTerminatesSuspendedRoot()
    {
        var owner=OwnedProcessor.CreateSuspended(Probe,"normal",Path.GetDirectoryName(Probe)!);
        using var observed=Process.GetProcessById(owner.Process.Id);
        _=observed.Handle;
        owner.Dispose();
        Assert.True(observed.WaitForExit(5000));
        Assert.Equal(0U,owner.ActiveProcessCount);
        Assert.Null(owner.LifecycleError);
    }
    [Fact,Trait("Category","NativeProcessIntegration")]
    public async Task CallbackFailureDoesNotPreventPipeDrainAndCleanup()
    {
        using var owner=OwnedProcessor.CreateSuspended(Probe,"normal",Path.GetDirectoryName(Probe)!);
        owner.BeginRead(_=>throw new InvalidOperationException("receiver failed"),_=>{});
        owner.Resume();
        Assert.True(owner.Process.WaitForExit(5000));
        await owner.ReaderCompletion.WaitAsync(TimeSpan.FromSeconds(5));
        Assert.True(owner.StopAndWait(TimeSpan.FromSeconds(2)));
        Assert.IsType<InvalidOperationException>(owner.LifecycleError);
    }
    [Fact,Trait("Category","NativeProcessIntegration")]
    public void FailedCreateDoesNotRunAnUnownedChild()
    {
        Assert.Throws<Win32Exception>(()=>OwnedProcessor.CreateSuspended(Path.Combine(Path.GetDirectoryName(Probe)!,"missing.exe"),"",Path.GetDirectoryName(Probe)!));
    }
}
