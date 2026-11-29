using System.Text.Json;
using AxiomJamesDSPController;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class NativeLiveprogStatusTests
{
    private static string Message(string session="session-a",string request="request-a",ulong sequence=1,ulong generation=1,string state="published",string hash="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",ulong activeGeneration=1)
        => "[JDSP] "+JsonSerializer.Serialize(new {schema=1,kind="liveprog",session,pid=42,requestId=request,sequence,generation,state,path="same.eel",sourceHash=hash,activeGeneration,activeHash=activeGeneration==0?"":new string('a',64),message="original diagnostic",sourceLine=2,sectionLine=1,section="sample",parameters=new Dictionary<string,string>{{"gain","applied"}}});
    [Fact] public void QueuedIsNotPublishedAndBusyCannotClaimSuccess()
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        Assert.Null(status.Latest);
        Assert.True(status.Accept("session-a",Message(state:"busy",activeGeneration:0)));
        Assert.Equal("busy",status.Latest!.State);Assert.False(status.Latest.SourcePublished);
        Assert.True(status.Accept("session-a",Message(sequence:2)));
        Assert.True(status.Latest!.SourcePublished);
    }
    [Fact] public void SamePathEditsAndOlderCompletionsKeepTheirOwnIdentity()
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        Assert.True(status.Accept("session-a",Message(sequence:5,generation:5,hash:new string('b',64),activeGeneration:1,state:"compile_failed")));
        Assert.Equal(new string('b',64),status.Latest!.SourceHash);
        Assert.Equal(new string('a',64),status.Latest.ActiveHash);Assert.False(status.Latest.SourcePublished);
        Assert.Equal("original diagnostic",status.Latest.Message);Assert.Equal(2UL,status.Latest.SourceLine);
        Assert.False(status.Accept("session-a",Message(sequence:4,generation:4)));
        status.ExpectRequest("request-b");Assert.Null(status.Latest);
        Assert.False(status.Accept("session-a",Message(sequence:99)));
        Assert.True(status.Accept("session-a",Message(request:"request-b",sequence:6,generation:6,state:"reload_required")));
        Assert.Equal("reload_required",status.Latest!.State);
    }
    [Fact] public void RestartRejectsOldHandlersEvenIfPidIsReused()
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        status.Accept("session-a",Message());status.BeginSession("session-b",42);status.ExpectRequest("request-a");
        Assert.Null(status.Latest);
        Assert.False(status.Accept("session-a",Message(session:"session-b")));
        Assert.False(status.Accept("session-b",Message()));
        Assert.True(status.Accept("session-b",Message(session:"session-b")));
        status.EndSession();Assert.False(status.Accept("session-b",Message(session:"session-b",sequence:2)));
    }
    [Theory]
    [InlineData("legacy text")]
    [InlineData("[JDSP] {}")]
    [InlineData("[JDSP] {broken")]
    public void MalformedOrLegacyOutputNeverBecomesAnAppliedResult(string line)
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        Assert.False(status.Accept("session-a",line));Assert.Null(status.Latest);
    }
    [Fact] public void UnknownStatesBadHashesAndDuplicateFieldsAreRejected()
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        Assert.False(status.Accept("session-a",Message(state:"success-ish")));
        Assert.False(status.Accept("session-a",Message(hash:"not-a-sha")));
        Assert.False(status.Accept("session-a",Message().Replace("\"schema\":1","\"schema\":1,\"schema\":1")));
        Assert.Null(status.Latest);
    }
    [Fact] public void MissingSourceReportsFailureWithoutPretendingOldBytesAreNew()
    {
        var status=new NativeLiveprogStatus();status.BeginSession("session-a",42);status.ExpectRequest("request-a");
        Assert.True(status.Accept("session-a",Message(state:"read_failed",hash:"")));
        Assert.False(status.Latest!.SourcePublished);Assert.Equal(new string('a',64),status.Latest.ActiveHash);
    }
    [Fact, Trait("Category","NativeProtocolIntegration")]
    public void ActualNativeEventsPreserveBusyPublicationParametersAndReadFailures()
    {
        var path=Environment.GetEnvironmentVariable("JDSP_NATIVE_PROTOCOL_FIXTURE") ?? throw new InvalidOperationException("Build native controller_protocol and supply JDSP_NATIVE_PROTOCOL_FIXTURE");
        var lines=File.ReadAllLines(path).Where(line=>line.StartsWith("[JDSP] ",StringComparison.Ordinal)).ToArray();
        Assert.Equal(8,lines.Length);Assert.Contains("script_output",lines[0]);Assert.False(NativeLiveprogStatus.TryParse(lines[0],out _));
        var events=lines.Skip(1).Select(line=>{Assert.True(NativeLiveprogStatus.TryParse(line,out var result));return result!;}).ToArray();
        Assert.Equal(new[]{"published","busy","published","updated","compile_failed","reload_required","read_failed"},events.Select(e=>e.State));
        Assert.False(events[1].SourcePublished);Assert.True(events[2].SourcePublished);
        Assert.Equal("applied",events[3].Parameters["gain"]);Assert.False(events[3].SourcePublished);
        Assert.Equal(2UL,events[4].SourceLine);Assert.Equal("sample",events[4].Section);Assert.NotEmpty(events[4].Message);
        Assert.False(events[4].SourcePublished);Assert.Equal(events[3].ActiveHash,events[4].ActiveHash);
        var badSourceHash=Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(System.Text.Encoding.UTF8.GetBytes("@sample\nspl0=;"))).ToLowerInvariant();
        Assert.Equal(badSourceHash,events[4].SourceHash);
        Assert.Equal("reload_required",events[5].Parameters["gain"]);Assert.True(events[5].SourcePublished);
        Assert.Empty(events[6].SourceHash);Assert.Equal(events[5].ActiveHash,events[6].ActiveHash);
        var status=new NativeLiveprogStatus();status.BeginSession(events[0].Session,events[0].Pid);
        foreach(var pair in lines.Skip(1).Zip(events)){status.ExpectRequest(pair.Second.RequestId);Assert.True(status.Accept(pair.Second.Session,pair.First));}
        Assert.Equal("read_failed",status.Latest!.State);
    }
}
