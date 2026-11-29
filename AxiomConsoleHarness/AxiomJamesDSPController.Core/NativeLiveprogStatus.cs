using System.Text.Json;
namespace AxiomJamesDSPController;

public sealed record NativeLiveprogResult(
    string Session,int Pid,string RequestId,ulong Sequence,ulong Generation,string State,
    string Path,string SourceHash,ulong ActiveGeneration,string ActiveHash,string Message,
    ulong SourceLine,ulong SectionLine,string Section,IReadOnlyDictionary<string,string> Parameters)
{
    public bool SourcePublished => Generation!=0 && ActiveGeneration==Generation && SourceHash.Length==64 && SourceHash==ActiveHash;
}

/// <summary>UI-thread-owned state. Queue acceptance never implies publication.
/// Both the captured reader session and the native envelope must match.</summary>
public sealed class NativeLiveprogStatus
{
    private string? session;
    private int pid;
    private string expectedRequest="";
    private ulong sequence,generation;
    public NativeLiveprogResult? Latest {get; private set;}
    public void BeginSession(string id,int processId)
    {
        if(string.IsNullOrEmpty(id) || processId<=0)throw new ArgumentException("Invalid processor identity");
        session=id;pid=processId;sequence=generation=0;expectedRequest="";Latest=null;
    }
    public void ExpectRequest(string request)
    {
        if(request!=expectedRequest){expectedRequest=request;Latest=null;}
    }
    public void EndSession(){session=null;pid=0;sequence=generation=0;expectedRequest="";Latest=null;}
    public bool Accept(string capturedSession,string line)
    {
        if(session is null || capturedSession!=session || !TryParse(line,out var result) || result is null)return false;
        if(result.Session!=session || result.Pid!=pid || result.RequestId!=expectedRequest || result.Sequence<=sequence || result.Generation<generation)return false;
        sequence=result.Sequence;generation=result.Generation;Latest=result;return true;
    }
    public static bool TryParse(string line,out NativeLiveprogResult? result)
    {
        result=null;
        if(line.Length>65536 || !line.StartsWith("[JDSP] ",StringComparison.Ordinal))return false;
        try
        {
            using var document=JsonDocument.Parse(line.AsMemory(7),new JsonDocumentOptions{MaxDepth=8});
            var root=document.RootElement;
            if(root.ValueKind!=JsonValueKind.Object)return false;
            var names=new HashSet<string>(StringComparer.Ordinal);
            foreach(var property in root.EnumerateObject())if(!names.Add(property.Name))return false;
            string Text(string key)=>root.GetProperty(key).GetString() ?? throw new FormatException();
            ulong Number(string key)=>root.GetProperty(key).GetUInt64();
            if(Number("schema")!=1 || Text("kind")!="liveprog")return false;
            var state=Text("state");
            if(state is not ("updated" or "published" or "busy" or "stale" or "compile_failed" or "reload_required" or "rejected" or "closed" or "read_failed"))return false;
            var hash=Text("sourceHash");var activeHash=Text("activeHash");var active=Number("activeGeneration");
            static bool Hash(string value)=>value.Length==64 && value.All(c=>c is >= '0' and <= '9' or >= 'a' and <= 'f');
            if(!(Hash(hash) || (state=="read_failed" && hash.Length==0)) || (active==0?activeHash.Length!=0:!Hash(activeHash)))return false;
            var parameters=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            var values=root.GetProperty("parameters");if(values.ValueKind!=JsonValueKind.Object)return false;
            foreach(var property in values.EnumerateObject())
            {
                var outcome=property.Value.GetString();
                if(outcome is not ("applied" or "rejected" or "reload_required") || !parameters.TryAdd(property.Name,outcome))return false;
            }
            var id=Text("session");var request=Text("requestId");var processId=root.GetProperty("pid").GetInt32();
            var seq=Number("sequence");var gen=Number("generation");
            if(id.Length is 0 or >128 || request.Length is 0 or >128 || processId<=0 || seq==0 || gen==0)return false;
            result=new(id,processId,request,seq,gen,state,Text("path"),hash,active,activeHash,Text("message"),Number("sourceLine"),Number("sectionLine"),Text("section"),parameters);return true;
        }
        catch(Exception error) when(error is JsonException or InvalidOperationException or KeyNotFoundException or FormatException or OverflowException){return false;}
    }
}
