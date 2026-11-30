using AxiomJamesDSPController;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class ProcessorOutputInboxTests
{
    [Fact]
    public void FloodIsBoundedAndReportsDroppedLines()
    {
        var inbox=new ProcessorOutputInbox("session",42);
        for(int i=0;i<10000;i++)inbox.Enqueue("log "+i,false);
        var batch=inbox.Drain();
        Assert.Equal(128,batch.Logs.Count);Assert.Equal(9872,batch.Dropped);
        Assert.Empty(inbox.Drain().Logs);
    }
    [Fact]
    public void TerminalResultSurvivesLogFloodAndStaleResults()
    {
        var inbox=new ProcessorOutputInbox("session",42);inbox.ExpectRequest("request");
        inbox.Enqueue(Event(1,"busy"),true);inbox.Enqueue(Event(2,"published"),true);
        for(int i=0;i<10000;i++)inbox.Enqueue("[JDSP] malformed",true);
        inbox.Enqueue(Event(1,"busy"),true);
        inbox.ExpectRequest("request");
        Assert.Equal(Event(2,"published"),inbox.Drain().Protocol);
        inbox.ExpectRequest("new-request");inbox.Enqueue(Event(3,"published"),true);
        Assert.Null(inbox.Drain().Protocol);
    }
    [Fact]
    public void StderrCannotSetHealthOrProtocolAndHealthSurvivesFlood()
    {
        var inbox=new ProcessorOutputInbox("session",42);inbox.ExpectRequest("request");
        inbox.Enqueue(Event(1,"published"),false);inbox.Enqueue("[AUDIO] frames=1",false);
        var stderrBatch=inbox.Drain();Assert.Null(stderrBatch.Protocol);Assert.Null(stderrBatch.Health);
        inbox.Enqueue("[AUDIO] frames=2",true);
        for(int i=0;i<10000;i++)inbox.Enqueue("noise",true);
        var batch=inbox.Drain();Assert.Equal("[AUDIO] frames=2",batch.Health);
        Assert.All(batch.Logs,line=>Assert.False(line.ParseHealth));
    }
    [Fact]
    public async Task OversizedLineIsDiscardedAndFollowingLineIsIntact()
    {
        using var reader=new StringReader(new string('x',200000)+"\nvalid\r\nlast");
        var lines=new List<string>();long dropped=0;
        await BoundedLineReader.ReadAsync(reader,lines.Add,()=>dropped++);
        Assert.Equal(new[]{"valid","last"},lines);Assert.Equal(1,dropped);
    }
    private static string Event(int sequence,string state)=>"[JDSP] "+System.Text.Json.JsonSerializer.Serialize(new {
        schema=1,kind="liveprog",session="session",pid=42,requestId="request",sequence,generation=1,state,path="test.eel",
        sourceHash=new string('a',64),activeGeneration=1,activeHash=new string('a',64),message="ok",sourceLine=0,sectionLine=0,section="",parameters=new{} });
}
