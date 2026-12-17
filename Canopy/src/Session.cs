using System;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using System.Threading;
using System.Text;
using System.Text.RegularExpressions;

internal sealed class Session {
    internal static readonly string Home=AppDomain.CurrentDomain.BaseDirectory;
    internal static string Asset(string path){return Path.Combine(Home,"Canopy",path);}
    internal static readonly string Steam=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),"Steam");
    internal static readonly string Common=Path.Combine(Steam,@"steamapps\common");
    internal string Dcs=Path.Combine(Common,"DCSWorld"),Arma=Path.Combine(Common,"Arma 3");
    internal string Normal=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),@"Saved Games\DCS");
    internal string Profile {get{return Normal+".Canopy";}}
    internal string Lab {get{return Path.Combine(Profile,"Altis");}}
    string Pbo {get{return Path.Combine(Arma,@"Missions\Canopy.Altis.pbo");}}
    string Backup {get{return Path.Combine(Profile,"CanopyBackup");}}
    string Miz {get{return Path.Combine(Profile,@"Missions\Altis.miz");}}
    string Shader(string name){return Path.Combine(Dcs,@"Bazar\shaders\deferred",name);}
    internal bool Full,Classic,Beam,Diagnostic;
    internal int Width=1600,Height=900;
    public Action<string> Report=delegate(string s){Console.WriteLine(s);};
    static readonly string[][] Patches={
        new[]{"Compose.fx","E80E0910422EBEC4AC1C071AE642BA14C2429073DDDC58D5D05286AFECA06566","uint materialId = input.stencil & STENCIL_COMPOSITION_MASK;","compose.inc"},
        new[]{"Tonemap.fx","4B06161F6A062C1BCB59EB38E5B71050D6FCF70CA81D31345FE38D4BDF27B203","debugDraw(i.projPos.xy, uv, screenColor);","tonemap.inc"}
    };
    static void Need(bool condition,string message){if(!condition)throw new InvalidOperationException(message);}
    internal static bool Running(string name){return Process.GetProcessesByName(name).Length!=0;}
    static string Hash(byte[] data){using(var h=SHA256.Create())return BitConverter.ToString(h.ComputeHash(data)).Replace("-","");}
    static string HashFile(string file){return Hash(File.ReadAllBytes(file));}
    static void Replace(string dest,byte[] data){
        string tmp=dest+".Canopy-"+Guid.NewGuid().ToString("N");
        File.WriteAllBytes(tmp,data);
        try{if(File.Exists(dest))File.Replace(tmp,dest,null);else File.Move(tmp,dest);}
        finally{if(File.Exists(tmp))File.Delete(tmp);}
    }
    static void Write(string dest,string text){Replace(dest,new UTF8Encoding(false).GetBytes(text));}
    static void Copy(string src,string dest){Replace(dest,File.ReadAllBytes(src));}
    static void CopyFolder(string src,string dest){
        if(!Directory.Exists(src) || (File.GetAttributes(src)&FileAttributes.ReparsePoint)!=0)return;
        Directory.CreateDirectory(dest);
        foreach(string file in Directory.GetFiles(src,"*.lua"))Copy(file,Path.Combine(dest,Path.GetFileName(file)));
        foreach(string child in Directory.GetDirectories(src))CopyFolder(child,Path.Combine(dest,Path.GetFileName(child)));
    }
    static Process Start(string exe,string args,string wd,bool quiet){
        var info=new ProcessStartInfo(exe,args){UseShellExecute=false,WorkingDirectory=wd,CreateNoWindow=quiet};
        return Process.Start(info);
    }
    internal void CheckStock(){
        foreach(var p in Patches)Need(HashFile(Shader(p[0]))==p[1],"Unrecognized "+p[0]+". Use Restore after an interrupted flight. Requires the original 2.9.33.31054 shaders.");
    }
    internal void Preflight(bool graphics){
        foreach(string x in new[]{Path.Combine(Steam,"steam.exe"),Path.Combine(Dcs,@"bin\DCS.exe"),Path.Combine(Dcs,@"Mods\aircraft\A-10C_2\entry.lua"),
            Path.Combine(Arma,"arma3_x64.exe"),Path.Combine(Normal,@"Config\options.lua"),Asset(@"bin\Canopy.exe"),Asset(@"bin\CanopyEye_x64.dll"),Asset(@"src\blend.hlsl"),Asset(@"src\route.hlsl")})
            Need(File.Exists(x),"Missing "+x);
        CheckStock();
        if(graphics){
            using(var check=Start(Asset(@"bin\Canopy.exe"),"--check"+(Classic?" --baseline":""),Home,true)){
                Need(check.WaitForExit(20000)&&check.ExitCode==0,"Direct3D or Windows Graphics Capture preflight failed.");
            }
        }
    }
    void ApplyShaders(){
        CheckStock();Directory.CreateDirectory(Backup);
        foreach(var p in Patches){
            string dest=Shader(p[0]),bak=Path.Combine(Backup,p[0]);
            var bytes=File.ReadAllBytes(dest);
            Need(Hash(bytes)==p[1],"Shader version changed during launch.");
            Encoding raw=Encoding.GetEncoding(28591);
            string code=raw.GetString(bytes);
            Need(code.IndexOf(p[2],StringComparison.Ordinal)>=0 && code.IndexOf(p[2],StringComparison.Ordinal)==code.LastIndexOf(p[2],StringComparison.Ordinal),"Unexpected shader structure.");
            string body=File.ReadAllText(Asset(@"DCS\"+(Classic?@"Baseline\":"")+p[3]));
            var mod=raw.GetBytes(code.Replace(p[2],p[2]+"\r\n"+body+"\r\n"));
            Replace(bak,bytes);Need(HashFile(bak)==p[1],"Could not verify shader backup.");
            Write(bak+".applied",Hash(mod));
            Need(HashFile(dest)==p[1],"Shader changed during backup.");
            Replace(dest,mod);Need(HashFile(dest)==Hash(mod),"Could not verify test shader.");
        }
    }
    void RestoreShaders(){
        Exception failure=null;
        foreach(var p in Patches)try{
            string dest=Shader(p[0]),bak=Path.Combine(Backup,p[0]);
            string current=HashFile(dest);
            if(current==p[1])continue;
            Need(File.Exists(bak+".applied") && File.ReadAllText(bak+".applied")==current && File.Exists(bak) && HashFile(bak)==p[1],
                "Different shader version. Left "+p[0]+" unchanged. Verify the DCS build.");
            Replace(dest,File.ReadAllBytes(bak));
            Need(HashFile(dest)==p[1],"Original file verification failed for "+p[0]);
        }catch(Exception e){failure=e;}
        if(failure!=null)throw failure;
        CheckStock();
    }
    void RemoveMission(){
        if(!File.Exists(Pbo))return;
        string hash=Path.Combine(Lab,"mission.hash");
        Need(File.Exists(hash)&&HashFile(Pbo)==File.ReadAllText(hash),"An unrelated Canopy.Altis.pbo exists. It was left untouched.");
        File.Delete(Pbo);
    }
    internal void Restore(){
        RestoreShaders();
        Need(!Running("arma3_x64"),"Shaders verified. Close Arma 3 and run Restore again to remove the scenario.");
        RemoveMission();
        Report("Stock shaders verified. The temporary Arma scenario is removed. Your isolated controls and logs are retained.");
    }
    static void Entry(ZipArchive z,string path,string contents){
        using(var writer=new StreamWriter(z.CreateEntry(path).Open(),new UTF8Encoding(false)))writer.Write(contents);
    }
    static byte[] BuildMiz(){
        using(var stream=new MemoryStream()){
            using(var z=new ZipArchive(stream,ZipArchiveMode.Create,true)){
                Entry(z,"mission",File.ReadAllText(Asset(@"DCS\mission")));
                Entry(z,"theatre","Caucasus");Entry(z,"l10n/DEFAULT/dictionary","dictionary = {}");
                Entry(z,"l10n/DEFAULT/mapResource","mapResource = {}");Entry(z,"warehouses","warehouses = {airports={},warehouses={}}");
            }
            return stream.ToArray();
        }
    }
    static byte[] BuildPbo(){
        using(var stream=new MemoryStream())using(var w=new BinaryWriter(stream)){
            var files=new[]{"mission.sqm","description.ext","init.sqf"};
            var parts=files.Select(x=>File.ReadAllBytes(Asset(@"Arma\Canopy.Altis\"+x))).ToArray();
            for(int i=0;i<files.Length;i++){w.Write(Encoding.ASCII.GetBytes(files[i]));w.Write(new byte[17]);w.Write(parts[i].Length);}
            w.Write(new byte[21]);foreach(var bytes in parts)w.Write(bytes);w.Flush();
            using(var sha=SHA1.Create()){var sum=sha.ComputeHash(stream.ToArray());w.Write((byte)0);w.Write(sum);w.Flush();}
            return stream.ToArray();
        }
    }
    void Stage(){
        string marker=Path.Combine(Profile,"Canopy.profile");
        Need(!Directory.Exists(Profile)||(File.Exists(marker)&&File.ReadAllText(marker).Trim()=="Canopy local test profile v1"),
             "A different DCS.Canopy folder exists. It was left untouched.");
        foreach(string name in new[]{"Config","Scripts","Missions","Altis","CanopyLogs"})Directory.CreateDirectory(Path.Combine(Profile,name));
        Write(marker,"Canopy local test profile v1");
        string opts=Path.Combine(Profile,@"Config\options.lua");
        if(!File.Exists(opts)){
            foreach(string dir in new[]{"Input","View"})CopyFolder(Path.Combine(Normal,"Config",dir),Path.Combine(Profile,"Config",dir));
            foreach(string file in new[]{"inputUserProfiles.lua","inputProfiles.lua"}){
                string path=Path.Combine(Normal,"Config",file);
                if(File.Exists(path))Copy(path,Path.Combine(Profile,"Config",file));
            }
            Copy(Path.Combine(Normal,@"Config\options.lua"),opts);
        }
        string text=Regex.Replace(File.ReadAllText(opts),@"(\[""(?:launcher|autologin)""\]\s*=\s*)true","$1false");
        Write(opts,text);
        Copy(Asset(@"DCS\Export.lua"),Path.Combine(Profile,@"Scripts\Export.lua"));
        text=File.ReadAllText(Asset(@"DCS\autoexec.cfg")).Replace("g.width=1600","g.width="+Width).Replace("g.height=900","g.height="+Height);
        if(!Classic)text=text.Replace("g.cockpitOnly=true","g.cockpitOnly=false");
        Write(Path.Combine(Profile,@"Config\autoexec.cfg"),text);
        Replace(Miz,BuildMiz());
        string mod=Path.Combine(Lab,"@Canopy");
        Directory.CreateDirectory(Path.Combine(mod,"addons"));
        Copy(Asset(@"bin\CanopyEye_x64.dll"),Path.Combine(mod,"CanopyEye_x64.dll"));
        // Preserve the desktop aspect ratio. The terrain source may be smaller than the cockpit.
        int ah=Math.Min(Height,1080),aw=2*(int)Math.Round(Width*(double)ah/Height/2);
        text=File.ReadAllText(Asset(@"Arma\Arma3.cfg")).Replace("=1600;","="+aw+";").Replace("=900;","="+ah+";");
        Write(Path.Combine(Lab,"Arma3.cfg"),text);
        Directory.CreateDirectory(Path.Combine(Lab,@"Users\Canopy"));
        string aProfile=File.ReadAllText(Asset(@"Arma\Canopy.Arma3Profile")).Replace("1.33333333",(.75*aw/ah).ToString("F8",CultureInfo.InvariantCulture));
        Write(Path.Combine(Lab,@"Users\Canopy\Canopy.Arma3Profile"),aProfile);
        Write(Path.Combine(Profile,"view.args"),(Full?" --fullscreen":"")+(Classic?" --baseline":""));
        RemoveMission();
        byte[] pbo=BuildPbo();
        Write(Path.Combine(Lab,"mission.hash"),Hash(pbo));
        using(var f=new FileStream(Pbo,FileMode.CreateNew,FileAccess.Write,FileShare.None))f.Write(pbo,0,pbo.Length);
    }
    static string Tail(string file){
        try{using(var f=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete)){
            f.Position=Math.Max(0,f.Length-24000);using(var r=new StreamReader(f))return r.ReadToEnd();
        }}catch(IOException){return "";}
    }
    internal void Connect(){
        Need(Running("DCS")&&Running("arma3_x64"),"Open the Canopy flight and Altis scenario first.");
        Need(!Running("Canopy")&&!Running("CanopyB"),"The compositor is running. Ctrl+Alt+F9 toggles it.");
        string dir=Path.Combine(Profile,"CanopyLogs",DateTime.Now.ToString("yyyyMMdd-HHmmss"));
        Directory.CreateDirectory(dir);
        string argsFile=Path.Combine(Profile,"view.args");
        var flags=File.Exists(argsFile)?File.ReadAllText(argsFile):" --baseline";
        string args="--log"+(flags.Contains("--baseline")?" --baseline":"")+(flags.Contains("--fullscreen")?" --fullscreen":"")+(Diagnostic?" --diagnose":"");
        var proc=Start(Asset(@"bin\Canopy.exe"),args,dir,true);
        if(proc.WaitForExit(1600))throw new InvalidOperationException("Compositor exited. "+Tail(Path.Combine(dir,"errors.log")));
        Report("Connected. Select FLY in DCS. Use Ctrl+Alt+F11 for full screen. Exit both games normally after the flight.");
    }
    internal void Launch(){
        Need(!Running("DCS")&&!Running("arma3_x64")&&!Running("arma3")&&!Running("Canopy")&&!Running("CanopyB"),"Close both games first. If only the overlay is missing, use Reconnect.");
        Need(Running("Steam"),"Open Steam and let it finish starting before launching the flight.");
        Report("Checking Direct3D, game files and the original shaders...");
        Preflight(true);Stage();
        try {
            Report("Loading Altis. Leave Arma open and unminimized. DCS starts after the camera is ready.");
            string args="-window -noPause -skipIntro -noSplash -noSound -world=empty -name=Canopy \"-profiles="+Lab+"\" \"-cfg="+Lab+"\\Arma3.cfg\" \"-mod="+Lab+"\\@Canopy\" \"-init=playMission['','Canopy.Altis']\"";
            DateTime start=DateTime.UtcNow;
            var arma=Start(Path.Combine(Arma,"arma3_x64.exe"),args,Arma,false);
            while(true){
                Thread.Sleep(1500);
                Need(!arma.HasExited,"Arma closed before the camera was ready.");
                string report=Directory.GetFiles(Lab,"*.rpt").OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault();
                if(report!=null&&File.GetLastWriteTimeUtc(report)>start&&Tail(report).Contains("CANOPY fps="))break;
                Need(DateTime.UtcNow-start<TimeSpan.FromMinutes(4),"No camera status. Check the latest RPT in "+Lab);
            }
            if(Beam&&!Running("BeamEyeTracker")){
                Report("Opening Beam Eye Tracker. Start tracking in Beam and complete any setup there.");
                Start(Path.Combine(Steam,"steam.exe"),"-applaunch 2375780",Steam,true);
                DateTime wait=DateTime.UtcNow;
                while(!Running("BeamEyeTracker")){
                    Thread.Sleep(1000);
                    Need(DateTime.UtcNow-wait<TimeSpan.FromMinutes(2),"Beam was not detected. Open it from Steam and retry.");
                }
                Thread.Sleep(7500);
            }
            Need(!Running("DCS"),"A separate DCS session started. Test shaders were not applied.");
            Report("Starting DCS in single-player. First-time shader compilation can take several minutes. Keep this launcher open.");
            try {
                ApplyShaders();
                start=DateTime.UtcNow;
                Start(Path.Combine(Steam,"steam.exe"),"-applaunch 223750 -w DCS.Canopy --force_disable_VR --mission \""+Miz+"\"",Steam,true);
                var log=Path.Combine(Profile,@"Logs\dcs.log");
                bool seen=false;int misses=0;
                while(true){
                    Thread.Sleep(1200);
                    if(Running("DCS")){seen=true;misses=0;}else if(seen)++misses;
                    Need(misses<8,"DCS closed before the flight was ready.");
                    Need(DateTime.UtcNow-start<TimeSpan.FromMinutes(7),"Timed out. Check Steam and the DCS.Canopy log.");
                    if(!File.Exists(log)||File.GetLastWriteTimeUtc(log)<=start)continue;
                    string lines=Tail(log);
                    if(lines.Contains("Control passed to the player")||lines.Contains("Canopy (Main): frame "))break;
                    Need(!Regex.IsMatch(lines,@"error X\d{4}"),"DCS shader compilation failed. See the DCS.Canopy log.");
                }
                Connect();Thread.Sleep(8000);
            } finally {RestoreShaders();}
            Report("Flying over Altis. Both original shaders are restored. Keep this launcher open until you exit both games.");
            while(!arma.HasExited){
                if(!Running("DCS")){Report("DCS closed. Please exit the Arma test window so the launcher can remove the scenario.");break;}
                Thread.Sleep(3000);
            }
            arma.WaitForExit();
        } finally {
            if(!Running("arma3_x64"))RemoveMission();
        }
        Report("Flight complete. Original shaders verified and the Altis scenario removed.");
    }
    internal void SelfTest(string scratch){
        // No game launch or edits to the live profile. Exercise the installer in a disposable fixture.
        var save=Dcs;
        Dcs=Path.Combine(scratch,"DCSWorld");Arma=Path.Combine(scratch,"Arma 3");Normal=Path.Combine(scratch,"DCS");
        Need(!Directory.Exists(scratch),"Choose a fresh fixture directory.");
        Directory.CreateDirectory(Path.GetDirectoryName(Shader("Compose.fx")));Directory.CreateDirectory(Path.GetDirectoryName(Pbo));
        Directory.CreateDirectory(Path.Combine(Normal,"Config"));
        File.WriteAllText(Path.Combine(Normal,@"Config\options.lua"),"options={ [\"launcher\"]=true, [\"autologin\"]=true }");
        foreach(var p in Patches)File.Copy(Path.Combine(save,@"Bazar\shaders\deferred",p[0]),Shader(p[0]));
        foreach(bool classic in new[]{true,false}){
            Classic=classic;Full=!classic;Width=classic?1600:3440;Height=classic?900:1440;
            Stage();
            using(var z=new ZipArchive(File.OpenRead(Miz),ZipArchiveMode.Read))Need(z.GetEntry("mission")!=null&&z.Entries.Count==5,"MIZ error");
            Need(!File.ReadAllText(Path.Combine(Profile,@"Config\options.lua")).Contains("true"),"Launcher setting mismatch");
            ApplyShaders();foreach(var p in Patches)Need(HashFile(Shader(p[0]))!=p[1],"Patch missing");
            RestoreShaders();RemoveMission();Need(!File.Exists(Pbo),"Scenario cleanup failed");
            Report("PASS: "+Width+"x"+Height+" staging, shader apply, byte-for-byte restoration, scenario cleanup.");
        }
        File.WriteAllText(Pbo,"other mission");bool stopped=false;
        try{RemoveMission();}catch(InvalidOperationException){stopped=true;}
        Need(stopped&&File.ReadAllText(Pbo)=="other mission","Mission collision guard");
        ApplyShaders();string one=Shader("Compose.fx");File.AppendAllText(one,"// simulated update");
        stopped=false;try{RestoreShaders();}catch(InvalidOperationException){stopped=true;}
        Need(stopped&&File.ReadAllText(one).EndsWith("// simulated update")&&HashFile(Shader("Tonemap.fx"))==Patches[1][1],"Shader update guard");
        Report("PASS: changed files protected. Unconflicted shader recovered.");
    }
}
