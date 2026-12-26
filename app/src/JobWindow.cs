using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Reflection;
using System.Runtime.Versioning;
using System.Text;
using System.Threading;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

// started from the right-click menu: only the job, in a small window
public class JobWindow : Window {
    readonly JobView job;
    public JobWindow() {
        Title = Product.Name;
        Width = 580;
        Height = 470;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        var g = Ui.Frame(this, false);
        job = new JobView(this);
        Grid.SetRow(job, 1);
        g.Children.Add(job);
        job.Closed += Close;
        job.OpenArchive += p => {
            var m = new MainWindow();
            Application.Current.MainWindow = m;
            m.Show();
            Close();
            m.OpenArchive(p);
        };
        Closing += (s, e) => {
            if (job.Busy) {
                e.Cancel = true;
                job.AskStop();
            }
        };
    }
    public void Pack(List<string> paths, string mode) {
        string dir = Path.GetDirectoryName(paths[0]);
        if (!Names.CanWrite(dir)) {
            string d = null;
            Sheet.Show(this, "Where should the archive go?", "Windows does not let you save files in \"" + dir + "\".",
                       null, "Choose a folder", () => {
                           d = Pick.Folder(this, "Save the archive in");
                           if (d == null) return "Choose a folder to go on.";
                           if (!Names.CanWrite(d))
                               return "Windows does not let you save there either. Choose another one.";
                           Dispatcher.BeginInvoke(new Action(() => Now(paths, mode, d)));
                           return null;
                       }, Close);
        } else
            Now(paths, mode, dir);
    }
    void Now(List<string> p, string mode, string dir) {
        job.Pack(
            new PackSpec { Paths = p, Mode = mode, Out = Names.Free(dir, MainWindow.SuggestName(p), Product.Ext) });
    }
    public void Open(string f, bool check) {
        Sheet.Open(this, f, null,
                   a => {
                       if (check) {
                           job.Test(a);
                           return;
                       }
                       string dir = Path.GetDirectoryName(f);
                       if (Names.CanWrite(dir))
                           job.Unpack(MainWindow.Spec(a, dir, null));
                       else
                           Sheet.Show(
                               this, "Where should the files go?",
                               "Windows does not let you save files next to this archive.", null,
                               "Choose a folder", () => {
                                   var d = Pick.Folder(this, "Unpack into");
                                   if (d == null) return "Choose a folder to go on.";
                                   if (!Names.CanWrite(d))
                                       return "Windows does not let you save there either. Choose another one.";
                                   Dispatcher.BeginInvoke(new Action(() => job.Unpack(MainWindow.Spec(a, d, null))));
                                   return null;
                               }, Close);
                   },
                   t => {
                       if (t == null)
                           Close();
                       else
                           Sheet.Show(this, "Cannot open " + Path.GetFileName(f), t, null, null, null, Close, "Close");
                   });
    }
}
