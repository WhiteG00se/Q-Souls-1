using System;
using System.Drawing;
using System.Text.RegularExpressions;
using System.Windows.Forms;

public static class LauncherTheme
{
    public static readonly Color Background = Color.FromArgb(17, 18, 20);
    public static readonly Color Surface = Color.FromArgb(26, 27, 29);
    public static readonly Color Input = Color.FromArgb(21, 22, 24);
    public static readonly Color Ink = Color.FromArgb(222, 216, 203);
    public static readonly Color Ember = Color.FromArgb(218, 155, 86);
    public static readonly Color Accent = Color.FromArgb(105, 63, 31);
    public static readonly Color AccentInk = Color.FromArgb(255, 229, 188);
    public static readonly Color Border = Color.FromArgb(66, 57, 47);
    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr window, int attribute, ref int value, int size);
    [System.Runtime.InteropServices.DllImport("uxtheme.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
    static extern int SetWindowTheme(IntPtr window, string app, string list);
    public static void Apply(Control control) {
        control.BackColor = control is Form ? Background : Surface;
        control.ForeColor = Ink;
        var text = control as TextBoxBase;
        if (text != null) { text.BackColor = Input; text.ForeColor = Ink; }
        var button = control as ButtonBase;
        if (button != null) {
            button.FlatStyle = FlatStyle.Flat;
            button.UseVisualStyleBackColor = false;
            button.FlatAppearance.BorderColor = Border;
            button.FlatAppearance.MouseOverBackColor = Color.FromArgb(57, 45, 34);
            button.FlatAppearance.MouseDownBackColor = Color.FromArgb(78, 55, 34);
            button.FlatAppearance.CheckedBackColor = Accent;
            var toggle = button as RadioButton;
            if (toggle != null) {
                Action refresh = delegate {
                    toggle.BackColor = toggle.Checked ? Accent : Surface;
                    toggle.ForeColor = toggle.Checked ? AccentInk : Ink;
                    toggle.FlatAppearance.MouseOverBackColor = toggle.Checked ? Accent : Color.FromArgb(57, 45, 34);
                    toggle.FlatAppearance.MouseDownBackColor = toggle.Checked ? Accent : Color.FromArgb(78, 55, 34);
                };
                toggle.CheckedChanged += delegate { refresh(); };
                refresh();
            }
            button.Padding = new Padding(3, 0, 3, 0);
            button.Paint += delegate(object sender, PaintEventArgs e) {
                if (button.Enabled) return;
                e.Graphics.Clear(button.BackColor);
                using (var pen = new Pen(Border)) e.Graphics.DrawRectangle(pen, 0, 0, button.Width - 1, button.Height - 1);
                TextRenderer.DrawText(e.Graphics, button.Text, button.Font, button.ClientRectangle,
                    Color.FromArgb(145, 139, 128), TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            };
        }
        control.HandleCreated += delegate {
            SetWindowTheme(control.Handle, "DarkMode_Explorer", null);
            if (control is Form) { int enabled = 1; DwmSetWindowAttribute(control.Handle, 20, ref enabled, 4); }
        };
        foreach (Control child in control.Controls) Apply(child);
    }
    public static void ShowMessage(string message, string title) {
        using (var dialog = new Form { Text = title, StartPosition = FormStartPosition.CenterScreen,
            ClientSize = new Size(480, 240), MinimizeBox = false, MaximizeBox = false,
            AutoScaleMode = AutoScaleMode.Dpi, Font = new Font("Segoe UI", 10) }) {
            var body = new TextBox { Text = message, Multiline = true, ReadOnly = true,
                ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill, BorderStyle = BorderStyle.None };
            var close = new Button { Text = "Close", Dock = DockStyle.Bottom, Height = 42, DialogResult = DialogResult.OK };
            dialog.Padding = new Padding(20); dialog.Controls.Add(body); dialog.Controls.Add(close);
            dialog.AcceptButton = close; dialog.CancelButton = close;
            Apply(dialog); dialog.ShowDialog();
        }
    }
}
// Draw the indicator explicitly so Windows themes cannot replace the accent color.
public sealed class AccentCheckBox : CheckBox
{
    protected override void OnPaint(PaintEventArgs e) {
        base.OnPaint(e);
        e.Graphics.Clear(BackColor);
        float scale = DeviceDpi / 96F;
        int side = (int)Math.Round(13 * scale);
        var box = new Rectangle(Padding.Left, (Height - side) / 2, side, side);
        using (var fill = new SolidBrush(Checked ? LauncherTheme.Accent : LauncherTheme.Input)) e.Graphics.FillRectangle(fill, box);
        using (var border = new Pen(LauncherTheme.Border)) e.Graphics.DrawRectangle(border, box);
        if (Checked) using (var pen = new Pen(Enabled ? LauncherTheme.AccentInk : SystemColors.GrayText, Math.Max(1, 2 * scale))) {
            e.Graphics.DrawLines(pen, new[] {
                new PointF(box.Left + 3 * scale, box.Top + 6 * scale),
                new PointF(box.Left + 5 * scale, box.Top + 9 * scale),
                new PointF(box.Left + 10 * scale, box.Top + 3 * scale)
            });
        }
        var text = new Rectangle(box.Right + (int)Math.Round(3 * scale), Padding.Top,
            Math.Max(0, Width - box.Right - (int)Math.Round(3 * scale) - Padding.Right), Height - Padding.Vertical);
        TextRenderer.DrawText(e.Graphics, Text, Font, text, Enabled ? ForeColor : SystemColors.GrayText,
            TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPadding);
        if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, text, ForeColor, BackColor);
    }
}
// Match the textbox glyph spacing without Label's default horizontal padding.
public sealed class SaveExtensionPrefix : Label
{
    protected override void OnPaint(PaintEventArgs e) {
        TextRenderer.DrawText(e.Graphics, Text, Font, ClientRectangle, ForeColor,
            TextFormatFlags.NoPadding | TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
    }
}
// Keep the full text accessible while drawing the version suffix in the accent face.
public sealed class VersionLabel : Label
{
    public bool FullAccent { get; set; }
    public bool AccentVersion { get; set; }
    static readonly TextFormatFlags Flags = TextFormatFlags.NoPadding | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine;
    Match Suffix { get { return Regex.Match(Text, @"v\d+\.\d+(?:\.\d+){0,2}$"); } }
    Font AccentFont() { return new Font("Georgia", 13, Font.Style); }
    public override Size GetPreferredSize(Size proposedSize) {
        if (FullAccent) using (Font accent = AccentFont()) {
            Size size = TextRenderer.MeasureText(Text, accent, Size.Empty, Flags);
            return new Size(size.Width + Padding.Horizontal, size.Height + Padding.Vertical);
        }
        Match suffix = Suffix;
        if (!AccentVersion || !suffix.Success) return base.GetPreferredSize(proposedSize);
        using (Font accent = AccentFont()) {
            Size prefix = TextRenderer.MeasureText(Text.Substring(0, suffix.Index), Font, Size.Empty, Flags);
            Size version = TextRenderer.MeasureText(suffix.Value, accent, Size.Empty, Flags);
            return new Size(prefix.Width + version.Width + Padding.Horizontal, Math.Max(prefix.Height, version.Height) + Padding.Vertical);
        }
    }
    protected override void OnPaint(PaintEventArgs e) {
        if (FullAccent) {
            using (Font accent = AccentFont()) TextRenderer.DrawText(e.Graphics, Text, accent,
                new Rectangle(Padding.Left, Padding.Top, Math.Max(0, Width - Padding.Horizontal), Math.Max(0, Height - Padding.Vertical)),
                LauncherTheme.Ember, Flags | TextFormatFlags.VerticalCenter);
            return;
        }
        Match suffix = Suffix;
        if (!AccentVersion || !suffix.Success) { base.OnPaint(e); return; }
        string prefix = Text.Substring(0, suffix.Index);
        using (Font accent = AccentFont()) {
            int width = TextRenderer.MeasureText(e.Graphics, prefix, Font, Size.Empty, Flags).Width;
            var bounds = new Rectangle(Padding.Left, Padding.Top, Math.Max(0, Width - Padding.Horizontal), Math.Max(0, Height - Padding.Vertical));
            TextRenderer.DrawText(e.Graphics, prefix, Font, bounds, ForeColor, Flags | TextFormatFlags.VerticalCenter);
            bounds.X += width; bounds.Width = Math.Max(0, bounds.Width - width);
            TextRenderer.DrawText(e.Graphics, suffix.Value, accent, bounds, LauncherTheme.Ember, Flags | TextFormatFlags.VerticalCenter);
        }
    }
}
