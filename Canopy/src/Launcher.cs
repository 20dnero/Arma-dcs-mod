using System;
using System.IO;
using System.Threading;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using System.Runtime.InteropServices;

internal sealed class Launcher:Form {
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    static readonly Color Paper=Color.FromArgb(236,242,243),Hint=Color.FromArgb(165,185,190),
        Cyan=Color.FromArgb(102,222,200),Ink=Color.FromArgb(14,24,31),Panel=Color.FromArgb(24,38,46);
    readonly CheckBox full=new CheckBox(),beam=new CheckBox(),classic=new CheckBox(),diagnostics=new CheckBox();
    readonly Label status=new Label();
    Button start,restore,attach;
    bool busy;
    Label TextBlock(string text,int x,int y,int w,int h,float size,Color ink,bool bold=false){
        var l=new Label{Text=text,Bounds=new Rectangle(x,y,w,h),AutoSize=false,ForeColor=ink,
            BackColor=Color.Transparent,Font=new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular)};
        Controls.Add(l);return l;
    }
    void Option(CheckBox c,string label,int y,bool selected){
        c.Text=label;c.SetBounds(30,y,553,27);c.Checked=selected;c.FlatStyle=FlatStyle.Standard;c.ForeColor=Paper;Controls.Add(c);
    }
    Button ActionButton(string caption,int x,int w,bool primary,Action task){
        var b=new Button{Text=caption,Bounds=new Rectangle(x,437,w,43),FlatStyle=FlatStyle.Flat,
            BackColor=primary?Cyan:Panel,ForeColor=primary?Ink:Paper,Cursor=Cursors.Hand,Font=new Font("Segoe UI",10,FontStyle.Bold)};
        b.FlatAppearance.BorderSize=0;b.Click+=delegate{task();};Controls.Add(b);return b;
    }
    public Launcher(){
        SuspendLayout();
        AutoScaleMode=AutoScaleMode.Dpi;AutoScaleDimensions=new SizeF(96,96);
        Text="Canopy   /   Local flight";StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;BackColor=Ink;ForeColor=Paper;
        Font=new Font("Segoe UI",10);ClientSize=new Size(610,513);
        var rule=new Panel{Bounds=new Rectangle(0,0,610,4),BackColor=Cyan};Controls.Add(rule);
        TextBlock("CANOPY    /    OFFLINE SINGLE PLAYER",28,23,550,21,9,Cyan,true);
        TextBlock("A-10C II over Altis",26,47,559,50,25,Paper,true);
        TextBlock("DCS World Steam Edition   +   Arma 3",29,100,550,24,11,Hint);
        var size=Screen.PrimaryScreen.Bounds.Size;
        Option(full,"Borderless full screen  ("+size.Width+" × "+size.Height+")",142,true);
        Option(beam,"Start Beam Eye Tracker through Steam before DCS",175,false);
        Option(classic,"Use the original cockpit-only mask and 1600 × 900 window",208,false);
        Option(diagnostics,"Save three test frames locally during flight",241,false);
        classic.CheckedChanged+=delegate{full.Enabled=!classic.Checked;if(classic.Checked)full.Checked=false;};
        TextBlock("Keep both games open. Select FLY in DCS. Never join a server in this session.\nCtrl + Alt + F8   Camera         Ctrl + Alt + F7   Zoom         Ctrl + Alt + F6   Image",29,284,552,40,9.5f,Hint);
        status.Bounds=new Rectangle(30,322,550,96);status.BackColor=Panel;status.ForeColor=Paper;
        status.Padding=new Padding(12,10,12,7);Controls.Add(status);
        status.Text="Close both simulators before starting. The launcher temporarily changes two DCS shaders and restores the original files after loading.";
        start=ActionButton("Start flight",30,226,true,delegate{Run("fly");});
        attach=ActionButton("Reconnect",267,150,false,delegate{
            if(!busy){Run("attach");return;}
            attach.Enabled=false;
            try{
                var reconnect=new Session{Diagnostic=diagnostics.Checked};
                reconnect.Report=delegate(string line){status.Text=line;};
                reconnect.Connect();
            }catch(Exception ex){status.Text=ex.Message;}
            finally{attach.Enabled=true;}
        });
        restore=ActionButton("Restore files",428,152,false,delegate{Run("restore");});
        AcceptButton=start;
        FormClosing+=delegate(object sender,FormClosingEventArgs e){
            if(busy&&e.CloseReason==CloseReason.UserClosing){e.Cancel=true;WindowState=FormWindowState.Minimized;}
        };
        ResumeLayout(false);
    }
    void Lock(bool entered){
        busy=entered;start.Enabled=restore.Enabled=attach.Enabled=beam.Enabled=classic.Enabled=diagnostics.Enabled=!entered;
        full.Enabled=!entered&&!classic.Checked;start.Text=entered?"Session active":"Start flight";
    }
    void Run(string operation){
        if(busy)return;
        Lock(true);
        status.ForeColor=Paper;
        var size=Screen.PrimaryScreen.Bounds.Size;
        var session=new Session{Classic=classic.Checked,Beam=beam.Checked,Full=full.Checked,Diagnostic=diagnostics.Checked};
        if(session.Full){session.Width=size.Width;session.Height=size.Height;}
        session.Report=delegate(string line){BeginInvoke((Action)delegate{
            status.Text=line;
            if(line.StartsWith("Flying over Altis."))attach.Enabled=true;
        });};
        new Thread(delegate(){
            try{
                if(operation=="restore")session.Restore();
                else if(operation=="attach")session.Connect();
                else session.Launch();
            }catch(Exception ex){
                string message=ex.Message;
                BeginInvoke((Action)delegate{status.ForeColor=Color.FromArgb(255,198,133);status.Text=message;});
            }finally{BeginInvoke((Action)delegate{Lock(false);});}
        }){IsBackground=false}.Start();
    }
    [STAThread] public static int Main(string[] args){
        if(args.Length>0){
            string result="";
            try{
                Session s=new Session();s.Report=delegate(string msg){result+=msg+Environment.NewLine;};
                if(args[0]=="--selftest"&&args.Length==3){s.SelfTest(args[1]);File.WriteAllText(args[2],result);return 0;}
                if(args[0]=="--check"){s.Preflight(true);return 0;}
                return 2;
            }catch(Exception e){if(args.Length==3)File.WriteAllText(args[2],result+e);return 1;}
        }
        using(var gate=new Mutex(false,@"Local\CanopyAirStartLauncher")){
            try{if(!gate.WaitOne(0))return 0;}catch(AbandonedMutexException){}
            SetProcessDPIAware();Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new Launcher());return 0;
        }
    }
}
