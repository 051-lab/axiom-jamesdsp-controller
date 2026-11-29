using System.Text;
namespace AxiomJamesDSPController;

public static class AtomicConfigurationFile
{
    /// <summary>Commit by same-directory replacement. Failed replacement leaves
    /// the previous file intact; no truncate-in-place fallback is permitted.</summary>
    public static bool WriteIfChanged(string path,string content)
    {
        if(File.Exists(path) && File.ReadAllText(path)==content)return false;
        var staging=path+".tmp-"+Guid.NewGuid().ToString("N");
        try
        {
            File.WriteAllText(staging,content,new UTF8Encoding(false,true));
            for(var attempt=0;;attempt++)
            {
                try{File.Move(staging,path,true);return true;}
                catch(Exception error) when(attempt<2 && (error is IOException or UnauthorizedAccessException)){Thread.Sleep(10);}
            }
        }
        finally
        {
            if(File.Exists(staging))File.Delete(staging);
        }
    }
}
