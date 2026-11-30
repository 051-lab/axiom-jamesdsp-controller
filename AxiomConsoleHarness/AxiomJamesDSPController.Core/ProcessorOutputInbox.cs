namespace AxiomJamesDSPController;

public sealed record ProcessorLogLine(string Text,bool ParseHealth=false);
public sealed record ProcessorOutputBatch(IReadOnlyList<ProcessorLogLine> Logs,string? Protocol,
    string? Health,string? CaptureFormat,string? RenderFormat,long Dropped);

/// <summary>One instance per processor/session. Logs cannot evict a validated
/// terminal result or latest health. All storage is bounded; UI drains on a timer.</summary>
public sealed class ProcessorOutputInbox
{
    private readonly object gate=new();
    private readonly NativeLiveprogStatus status=new();
    private readonly string session;
    private readonly Queue<ProcessorLogLine> logs=new();
    private string? protocol,health,capture,render;
    private long dropped;
    private string expectedRequest="";
    public ProcessorOutputInbox(string session,int pid){this.session=session;status.BeginSession(session,pid);}
    public void ExpectRequest(string request){lock(gate){if(request==expectedRequest)return;expectedRequest=request;status.ExpectRequest(request);protocol=null;}}
    public void RecordDropped(){lock(gate){if(dropped<long.MaxValue)dropped++;}}
    public void Enqueue(string line,bool stdout)
    {
        if(string.IsNullOrWhiteSpace(line))return;
        lock(gate)
        {
            if(line.Length>65536){RecordDropped();return;}
            if(stdout && status.Accept(session,line)){protocol=line;return;}
            if(stdout && line.StartsWith("[AUDIO] ",StringComparison.Ordinal)){health=line[..Math.Min(line.Length,4096)];return;}
            if(stdout && line.StartsWith("[INFO] Capture format:",StringComparison.Ordinal)){capture=line[..Math.Min(line.Length,4096)];return;}
            if(stdout && line.StartsWith("[INFO] Render format:",StringComparison.Ordinal)){render=line[..Math.Min(line.Length,4096)];return;}
            if(logs.Count==128){logs.Dequeue();RecordDropped();}
            logs.Enqueue(new(line[..Math.Min(line.Length,4096)]));
        }
    }
    public ProcessorOutputBatch Drain()
    {
        lock(gate)
        {
            var batch=new ProcessorOutputBatch(logs.ToArray(),protocol,health,capture,render,dropped);
            logs.Clear();protocol=health=capture=render=null;dropped=0;return batch;
        }
    }
}
