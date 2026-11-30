using System.Diagnostics;
if(args.Length==0 || args[0]=="normal") {Console.WriteLine("owned stdout");Console.Error.WriteLine("owned stderr");return 7;}
if(args[0]=="tree" || args[0]=="orphan"){
    using var child=Process.Start(new ProcessStartInfo(Environment.ProcessPath!,"leaf"){UseShellExecute=false})!;
    Console.WriteLine("CHILD="+child.Id);Console.Out.Flush();
    if(args[0]=="orphan")return 0;
}
Thread.Sleep(60000);return 0;
