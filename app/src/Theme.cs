// Light and dark colours, and following the setting of Windows.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Shapes;
using System.Windows.Shell;
using Microsoft.Win32;

public static class Theme {
    public static bool Dark;
    public static event Action Changed;
    static readonly string[] Names = { "Bg",    "Rail",   "Surface",  "Raised",  "Hover",     "Line",   "Text",
                                       "Muted", "Accent", "OnAccent", "Primary", "OnPrimary", "Danger", "Scrim" };
    static readonly string[] L = { "#F6F6F4", "#ECECE9", "#FFFFFF", "#E4E4E0", "#EFEFEC", "#D3D4D0", "#141516",
                                   "#595D62", "#FFD21F", "#141516", "#141516", "#FFFFFF", "#B3261E", "#66000000" };
    static readonly string[] D = { "#141516", "#0E0F10", "#1C1E20", "#2B2E31", "#232527", "#3A3E42", "#F3F3F1",
                                   "#A9ADB2", "#FFD21F", "#141516", "#F3F3F1", "#141516", "#FF8A80", "#99000000" };
    public static Brush Of(string n) { return (Brush)Application.Current.Resources[n]; }
    static bool SystemDark() {
        try {
            return Convert.ToInt32(Registry.GetValue(
                       @"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize",
                       "AppsUseLightTheme", 1)) == 0;
        } catch {
            return false;
        }
    }
    public static void Apply() {
        string w = Settings.Get("theme", "system");
        Dark = w == "dark" || (w == "system" && SystemDark());
        var r = Application.Current.Resources;
        var p = Dark ? D : L;
        for (int i = 0; i < Names.Length; i++) {
            var b = new SolidColorBrush((Color)ColorConverter.ConvertFromString(p[i]));
            b.Freeze();
            r[Names[i]] = b;
        }
        if (SystemParameters.HighContrast) {
            foreach (var n in new[] { "Bg", "Rail", "Surface", "Raised", "Hover" }) r[n] = SystemColors.WindowBrush;
            foreach (var n in new[] { "Text", "Muted", "Line", "Danger" }) r[n] = SystemColors.WindowTextBrush;
            foreach (var n in new[] { "Accent", "Primary" }) r[n] = SystemColors.HighlightBrush;
            foreach (var n in new[] { "OnAccent", "OnPrimary" }) r[n] = SystemColors.HighlightTextBrush;
        }
        if (Changed != null) Changed();
    }
    public static void Start() {
        Application.Current.Resources.MergedDictionaries.Add((ResourceDictionary)Res.Xaml("style.xaml"));
        Apply();
        SystemEvents.UserPreferenceChanged += (s, e) => {
            if (e.Category == UserPreferenceCategory.General || e.Category == UserPreferenceCategory.Color ||
                e.Category == UserPreferenceCategory.Accessibility)
                Application.Current.Dispatcher.BeginInvoke(new Action(Apply));
        };
    }
    public static bool Motion {
        get { return SystemParameters.ClientAreaAnimation; }
    }
}
