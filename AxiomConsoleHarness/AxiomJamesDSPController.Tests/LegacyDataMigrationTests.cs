using System.Text.Json.Nodes;
using AxiomJamesDSPController;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class LegacyDataMigrationTests : IDisposable
{
    private readonly string root=Path.Combine(Path.GetTempPath(),"jdsp-migration-"+Guid.NewGuid().ToString("N"));
    private string Legacy=>Path.Combine(root,"legacy");private string Target=>Path.Combine(root,"new","Controller");
    private string Seed(string relative,string text){var path=Path.Combine(Legacy,relative);Directory.CreateDirectory(Path.GetDirectoryName(path)!);File.WriteAllText(path,text);return path;}
    [Fact] public void CopiesRebasesInternalPathsAndPreservesOriginalAndExternalFiles()
    {
        var source=Seed("runtime/script.eel","@sample\nspl0*=.5;");
        var external=Path.Combine(root,"external.eel");File.WriteAllText(external,"external");
        var ini=Seed("axiom-liveprog-test.ini","[LiveProg]\r\nfile="+source+"\r\n[Impulse]\r\nfile="+external+"\r\n");
        var state=Seed("controller-state.json",new JsonObject{["LiveProgValues"]=new JsonObject{[source]=new JsonObject{["gain"]=.5}},["Unknown"]=17}.ToJsonString());
        var profile=Seed("profiles/custom.json",new JsonObject{["Config"]=new JsonObject{["LiveProg"]=new JsonObject{["file"]=source}},["External"]=external}.ToJsonString());
        var originals=Directory.GetFiles(Legacy,"*",SearchOption.AllDirectories).ToDictionary(x=>x,File.ReadAllBytes);
        Assert.Equal(LegacyMigrationResult.Migrated,LegacyDataMigration.Run(Legacy,Target));
        var migrated=Path.GetFullPath(Path.Combine(Target,"runtime/script.eel"));
        Assert.Contains("file="+migrated,File.ReadAllText(Path.Combine(Target,"axiom-liveprog-test.ini")));
        Assert.Equal(File.ReadAllBytes(Path.Combine(Target,"axiom-liveprog-test.ini")),File.ReadAllBytes(Path.Combine(Target,"jamesdsp-controller.ini")));
        Assert.False(File.Exists(Path.Combine(Legacy,"jamesdsp-controller.ini")));
        Assert.Contains("file="+external,File.ReadAllText(Path.Combine(Target,"axiom-liveprog-test.ini")));
        var json=JsonNode.Parse(File.ReadAllText(Path.Combine(Target,"controller-state.json")))!;
        Assert.NotNull(json["LiveProgValues"]![migrated]);Assert.Equal(17,(int)json["Unknown"]!);
        var saved=JsonNode.Parse(File.ReadAllText(Path.Combine(Target,"profiles/custom.json")))!;
        Assert.Equal(migrated,(string?)saved["Config"]!["LiveProg"]!["file"]);Assert.Equal(external,(string?)saved["External"]);
        foreach(var entry in originals)Assert.Equal(entry.Value,File.ReadAllBytes(entry.Key));
        Assert.Equal("external",File.ReadAllText(external));
        Assert.Equal(LegacyMigrationResult.ExistingDestination,LegacyDataMigration.Run(Legacy,Target));
    }
    [Fact] public void ExistingTargetIsNeverMergedOrOverwritten()
    {
        Seed("old.txt","old");Directory.CreateDirectory(Target);File.WriteAllText(Path.Combine(Target,"current.txt"),"current");
        Assert.Equal(LegacyMigrationResult.ExistingDestination,LegacyDataMigration.Run(Legacy,Target));
        Assert.Equal(new[]{"current.txt"},Directory.GetFiles(Target).Select(Path.GetFileName));
    }
    [Fact] public void MissingLegacyAndEmptyLegacyHaveExplicitResults()
    {
        Assert.Equal(LegacyMigrationResult.NoLegacyData,LegacyDataMigration.Run(Legacy,Target));
        Assert.False(Directory.Exists(Target));Directory.CreateDirectory(Legacy);
        Assert.Equal(LegacyMigrationResult.Migrated,LegacyDataMigration.Run(Legacy,Target));Assert.True(Directory.Exists(Target));
    }
    [Fact] public void InvalidJsonAbortsWithoutPublishingPartialDestination()
    {
        Seed("runtime/test.eel","original");var bad=Seed("controller-state.json","{broken");
        Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Target));
        Assert.False(Directory.Exists(Target));Assert.Equal("{broken",File.ReadAllText(bad));
        Assert.Empty(Directory.GetDirectories(Path.GetDirectoryName(Target)!,"*.migration-*"));
    }
    [Fact] public void LockedSourceAbortsAndLeavesLegacyBytesAndNoStaging()
    {
        var path=Seed("controller-state.json","{}");
        using var held=new FileStream(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None);
        Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Target));Assert.False(Directory.Exists(Target));
        Assert.Empty(Directory.GetDirectories(Path.GetDirectoryName(Target)!,"*.migration-*"));
    }
    [Fact] public void DestinationFileIsAnErrorRatherThanFreshDataFallback()
    {
        Seed("old.txt","old");Directory.CreateDirectory(Path.GetDirectoryName(Target)!);File.WriteAllText(Target,"do not replace");
        Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Target));Assert.Equal("do not replace",File.ReadAllText(Target));
    }
    [Fact] public void RelativeAndPrefixSiblingPathsArePreserved()
    {
        Seed("axiom-liveprog-test.ini","file=runtime/test.eel\nother="+Legacy+"-sibling\\test.eel\n");
        LegacyDataMigration.Run(Legacy,Target);
        Assert.Equal(File.ReadAllText(Path.Combine(Legacy,"axiom-liveprog-test.ini")),File.ReadAllText(Path.Combine(Target,"axiom-liveprog-test.ini")));
    }
    [Fact] public void NestedRootsAreRejected()
    {
        Seed("old.txt","old");Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Path.Combine(Legacy,"nested")));
        Assert.False(Directory.Exists(Path.Combine(Legacy,"nested")));
    }
    [Fact] public void RebasedJsonKeyCollisionAbortsRatherThanLosingValues()
    {
        var old=Path.Combine(Legacy,"test.eel");var next=Path.Combine(Target,"test.eel");
        Seed("controller-state.json",new JsonObject{["LiveProgValues"]=new JsonObject{[old]=1,[next]=2}}.ToJsonString());
        Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Target));Assert.False(Directory.Exists(Target));
    }
    [Fact] public void DirectoryJunctionIsRejectedWithoutReadingExternalTree()
    {
        Seed("old.txt","original");var external=Path.Combine(root,"outside");Directory.CreateDirectory(external);
        File.WriteAllText(Path.Combine(external,"keep.txt"),"external original");var link=Path.Combine(Legacy,"linked");
        using var create=System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo("cmd.exe",$"/d /c mklink /J \"{link}\" \"{external}\"")
            {UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true})!;
        Assert.True(create.WaitForExit(5000));Assert.Equal(0,create.ExitCode);
        try
        {
            Assert.Throws<IOException>(()=>LegacyDataMigration.Run(Legacy,Target));Assert.False(Directory.Exists(Target));
            Assert.Equal("external original",File.ReadAllText(Path.Combine(external,"keep.txt")));
        }
        finally{Directory.Delete(link);}
    }
    public void Dispose(){if(Directory.Exists(root))Directory.Delete(root,true);}
}
