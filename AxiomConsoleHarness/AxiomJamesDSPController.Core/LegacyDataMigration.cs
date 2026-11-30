using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
namespace AxiomJamesDSPController;

public enum LegacyMigrationResult { NoLegacyData, ExistingDestination, Migrated }

/// <summary>One-time copy into a sibling stage, then directory rename. Never
/// modifies legacy data, merges an existing destination, or follows reparse points.</summary>
public static class LegacyDataMigration
{
    public static LegacyMigrationResult Run(string legacyRoot,string dataRoot)
    {
        legacyRoot=Path.TrimEndingDirectorySeparator(Path.GetFullPath(legacyRoot));
        dataRoot=Path.TrimEndingDirectorySeparator(Path.GetFullPath(dataRoot));
        if(Inside(legacyRoot,dataRoot) || Inside(dataRoot,legacyRoot))throw new IOException("Migration roots must be separate directories.");
        var stage=dataRoot+".migration-"+Guid.NewGuid().ToString("N");
        try
        {
            var destinationAttributes=Attributes(dataRoot);
            if(destinationAttributes is not null)
            {
                RejectReparse(dataRoot);
                if((destinationAttributes.Value&FileAttributes.Directory)==0)throw new IOException("Migration destination is a file: "+dataRoot);
                return LegacyMigrationResult.ExistingDestination;
            }
            var sourceAttributes=Attributes(legacyRoot);
            if(sourceAttributes is null)return LegacyMigrationResult.NoLegacyData;
            if((sourceAttributes.Value&FileAttributes.Directory)==0)throw new IOException("Legacy settings root is a file: "+legacyRoot);
            RejectReparse(legacyRoot);
            Directory.CreateDirectory(Path.GetDirectoryName(dataRoot)!);
            Directory.CreateDirectory(stage);
            CopyDirectory(legacyRoot,stage,legacyRoot,dataRoot);
            var oldConfig=Path.Combine(stage,"axiom-liveprog-test.ini");
            var newConfig=Path.Combine(stage,"jamesdsp-controller.ini");
            if(File.Exists(oldConfig) && !File.Exists(newConfig))File.Copy(oldConfig,newConfig,false);
            Directory.Move(stage,dataRoot); // Fails if another actor created a destination; never merge.
            return LegacyMigrationResult.Migrated;
        }
        catch(Exception failure) when(failure is IOException or UnauthorizedAccessException or JsonException or ArgumentException)
        {
            Exception? cleanup=null;
            try{if(Directory.Exists(stage))Directory.Delete(stage,true);}catch(Exception error) when(error is IOException or UnauthorizedAccessException){cleanup=error;}
            throw new IOException("Settings migration failed. Legacy settings are unchanged; no new destination was published. Source: "+legacyRoot+". Destination: "+dataRoot+
                ". Reason: "+failure.Message+(cleanup is null?"":". Staging cleanup also failed: "+stage),cleanup is null?failure:new AggregateException(failure,cleanup));
        }
    }
    private static FileAttributes? Attributes(string path)
    {
        try{return File.GetAttributes(path);}
        catch(FileNotFoundException){return null;}
        catch(DirectoryNotFoundException){return null;}
    }
    private static void RejectReparse(string path)
    {
        if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Migration cannot follow a linked file or directory: "+path);
    }
    private static bool Inside(string path,string root)=>path.Equals(root,StringComparison.OrdinalIgnoreCase) || path.StartsWith(root+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase);
    private static string Rebase(string value,string legacy,string target)
    {
        // Only whole absolute path values, never embedded text or prefix siblings.
        if(!Path.IsPathFullyQualified(value))return value;
        var full=Path.GetFullPath(value);
        return Inside(full,legacy)?Path.GetFullPath(Path.Combine(target,Path.GetRelativePath(legacy,full))):value;
    }
    private static void CopyDirectory(string source,string destination,string legacy,string target)
    {
        RejectReparse(source);
        foreach(var entry in Directory.EnumerateFileSystemEntries(source))
        {
            RejectReparse(entry);
            var output=Path.Combine(destination,Path.GetFileName(entry));
            if(Directory.Exists(entry)){Directory.CreateDirectory(output);CopyDirectory(entry,output,legacy,target);continue;}
            File.Copy(entry,output,false);
            var extension=Path.GetExtension(entry);
            if(extension.Equals(".ini",StringComparison.OrdinalIgnoreCase))
            {
                var text=File.ReadAllText(output);
                var lines=System.Text.RegularExpressions.Regex.Replace(text,@"(?m)^(?<prefix>[^\r\n;#=]+=[ \t]*)(?<value>[^\r\n]*?)(?<space>[ \t]*)(?=\r?$)",match=>
                {
                    var value=match.Groups["value"].Value;bool quoted=value.Length>=2 && value[0]=='\"' && value[^1]=='\"';
                    var path=quoted?value[1..^1]:value;var replacement=Rebase(path,legacy,target);
                    return replacement==path?match.Value:match.Groups["prefix"].Value+(quoted?"\""+replacement+"\"":replacement)+match.Groups["space"].Value;
                });
                if(lines!=text)File.WriteAllText(output,lines,new UTF8Encoding(false));
            }
            else if(extension.Equals(".json",StringComparison.OrdinalIgnoreCase))
            {
                var node=JsonNode.Parse(File.ReadAllText(output)) ?? throw new JsonException("Empty JSON settings: "+entry);
                var changed=false;var rebased=RebaseJson(node,legacy,target,ref changed);
                if(changed)File.WriteAllText(output,rebased.ToJsonString(new JsonSerializerOptions{WriteIndented=true}),new UTF8Encoding(false));
            }
        }
    }
    private static JsonNode RebaseJson(JsonNode node,string legacy,string target,ref bool changed)
    {
        if(node is JsonObject obj)
        {
            var result=new JsonObject();
            foreach(var pair in obj)
            {
                var key=Rebase(pair.Key,legacy,target);changed|=key!=pair.Key;
                if(result.ContainsKey(key))throw new JsonException("Rebased settings keys collide: "+key);
                result.Add(key,pair.Value is null?null:RebaseJson(pair.Value,legacy,target,ref changed));
            }
            return result;
        }
        if(node is JsonArray array)
        {
            var result=new JsonArray();foreach(var value in array)result.Add(value is null?null:RebaseJson(value,legacy,target,ref changed));return result;
        }
        if(node is JsonValue scalar && scalar.TryGetValue<string>(out var text))
        {
            var rebased=Rebase(text,legacy,target);changed|=rebased!=text;return JsonValue.Create(rebased)!;
        }
        return node.DeepClone();
    }
}
