using System.Text;
namespace AxiomJamesDSPController;
public static class BoundedLineReader
{
    // Discard an oversized record in its entirety; never parse a truncated prefix.
    public static async Task ReadAsync(TextReader reader,Action<string> receive,Action oversized)
    {
        const int maximum=65536;
        var buffer=new char[4096];var line=new StringBuilder(4096);bool dropping=false;
        void Finish()
        {
            if(dropping)oversized();
            else {if(line.Length>0 && line[^1]=='\r')line.Length--;receive(line.ToString());}
            dropping=false;line.Clear();
        }
        int count;
        while((count=await reader.ReadAsync(buffer.AsMemory()).ConfigureAwait(false))>0)
            for(int i=0;i<count;i++)
            {
                if(buffer[i]=='\n'){Finish();continue;}
                if(dropping)continue;
                if(line.Length==maximum){line.Clear();dropping=true;continue;}
                line.Append(buffer[i]);
            }
        if(dropping || line.Length>0)Finish();
    }
}
