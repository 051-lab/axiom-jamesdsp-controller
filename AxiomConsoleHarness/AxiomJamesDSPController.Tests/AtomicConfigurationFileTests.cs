using AxiomJamesDSPController;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class AtomicConfigurationFileTests : IDisposable
{
    private readonly string folder=Path.Combine(Path.GetTempPath(),"jdsp-config-"+Guid.NewGuid().ToString("N"));
    public AtomicConfigurationFileTests(){Directory.CreateDirectory(folder);}
    [Fact] public void ChangedContentReplacesWholeFileAndIdenticalContentIsANoop()
    {
        var path=Path.Combine(folder,"settings.ini");
        Assert.True(AtomicConfigurationFile.WriteIfChanged(path,"[LiveProg]\nrequestid=one\n"));
        Assert.False(AtomicConfigurationFile.WriteIfChanged(path,"[LiveProg]\nrequestid=one\n"));
        Assert.True(AtomicConfigurationFile.WriteIfChanged(path,"[LiveProg]\nrequestid=two\n"));
        Assert.Equal("[LiveProg]\nrequestid=two\n",File.ReadAllText(path));Assert.Single(Directory.GetFiles(folder));
    }
    [Fact] public void LockedDestinationPreservesPreviousBytesInsteadOfTruncating()
    {
        var path=Path.Combine(folder,"settings.ini");File.WriteAllText(path,"previous request and settings");
        using(var locked=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite))
        {
            var error=Record.Exception(()=>AtomicConfigurationFile.WriteIfChanged(path,"new request"));
            Assert.True(error is IOException or UnauthorizedAccessException);
        }
        Assert.Equal("previous request and settings",File.ReadAllText(path));Assert.Single(Directory.GetFiles(folder));
    }
    public void Dispose()=>Directory.Delete(folder,true);
}
