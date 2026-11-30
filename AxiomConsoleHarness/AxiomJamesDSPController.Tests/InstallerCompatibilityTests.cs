using System.Text.RegularExpressions;
using Xunit;
namespace AxiomJamesDSPController.Tests;
public sealed class InstallerCompatibilityTests
{
    private static string[] Section(string text,string section)=>text.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries)
        .SkipWhile(x=>x!="["+section+"]").Skip(1).TakeWhile(x=>!x.StartsWith('[')).Where(x=>!x.StartsWith(';')).ToArray();
    [Fact] public void UpgradeKeepsProductIdentityInstallDirectoryAndBothInstanceMutexes()
    {
        var current=File.ReadAllText(Path.Combine(AppContext.BaseDirectory,"Fixtures","installer-current.iss"));
        var prior=File.ReadAllText(Path.Combine(AppContext.BaseDirectory,"Fixtures","installer-0.2.0.iss"));
        var setup=Section(current,"Setup");
        Assert.Equal(Section(prior,"Setup").Single(x=>x.StartsWith("AppId=")),setup.Single(x=>x.StartsWith("AppId=")));
        Assert.Contains("UsePreviousAppDir=yes",setup);
        Assert.Contains(@"AppMutex=Local\JamesDSPController.SingleInstance,Local\AxiomJamesDSPController.SingleInstance",setup);
        Assert.Contains("RestartApplications=no",setup);
    }
    [Fact] public void CleanupIsRestrictedToObsoleteBinariesAndShortcuts()
    {
        var current=File.ReadAllText(Path.Combine(AppContext.BaseDirectory,"Fixtures","installer-current.iss"));
        var permitted=new HashSet<string>(StringComparer.OrdinalIgnoreCase){
            @"{app}\AxiomJamesDSPController.exe",@"{app}\AxiomJamesDSPController.dll",@"{app}\AxiomJamesDSPController.deps.json",
            @"{app}\AxiomJamesDSPController.runtimeconfig.json",@"{app}\AxiomJamesDSPController.Core.dll",@"{app}\AxiomJamesDSPConsole.exe",
            @"{app}\Launch Axiom JamesDSP Controller.cmd",@"{autodesktop}\Axiom JamesDSP Controller.lnk",
            @"{commonstartup}\Axiom JamesDSP Controller.lnk",@"{group}\Axiom JamesDSP Controller.lnk"};
        var deletes=Section(current,"InstallDelete");Assert.NotEmpty(deletes);
        foreach(var line in deletes)
        {
            Assert.StartsWith("Type: files; Name: ",line);
            var match=Regex.Match(line,"Name: \\\"(?<name>[^\\\"]+)\\\"$");Assert.True(match.Success,line);
            Assert.Contains(match.Groups["name"].Value,permitted);
        }
        Assert.Empty(Section(current,"UninstallDelete"));
        Assert.Contains("Local AppData will be preserved",current);
    }
}
