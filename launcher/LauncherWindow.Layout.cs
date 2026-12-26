using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using System.Xml.Serialization;

public sealed partial class LauncherWindow
{
    List<Tuple<int, int, string>> FormatFeatures(string markdown)
    {
        featuresText.Clear();
        var links = new Regex(@"\[([^\]]+)\]\(([^)]+)\)");
        var targets = new List<Tuple<int, int, string>>();
        foreach (string line in markdown.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)) {
            if (featuresText.TextLength > 0) featuresText.AppendText("\n");
            int start = featuresText.TextLength;
            string body = Regex.Replace(line, @"^( *)[-*+] +", "$1$1\u2022  ");
            featuresText.AppendText(links.Replace(body, "$1"));
            int removed = 0;
            foreach (Match match in links.Matches(body)) {
                int index = start + match.Index - removed;
                int length = match.Groups[1].Length;
                targets.Add(Tuple.Create(index, index + length, match.Groups[2].Value));
                featuresText.Select(index, length);
                featuresText.SelectionColor = LauncherTheme.Ember;
                using (var underline = new Font(featuresText.Font, FontStyle.Underline))
                    featuresText.SelectionFont = underline;
                removed += match.Length - length;
            }
            featuresText.Select(featuresText.TextLength, 0);
            featuresText.SelectionColor = featuresText.ForeColor;
            featuresText.SelectionFont = featuresText.Font;
        }
        featuresText.Select(0, 0);
        featuresText.ScrollToCaret();
        return targets;
    }

    void WireFeatureLinks(List<Tuple<int, int, string>> targets)
    {
        Func<Point, string> linkAt = delegate(Point point) {
            int index = featuresText.GetCharIndexFromPosition(point);
            foreach (var target in targets) {
                if (index < target.Item1 || index >= target.Item2) continue;
                Point start = featuresText.GetPositionFromCharIndex(index);
                Point end = featuresText.GetPositionFromCharIndex(index + 1);
                int right = start.Y == end.Y && end.X > start.X ? end.X : start.X +
                    TextRenderer.MeasureText(featuresText.Text.Substring(index, 1), featuresText.Font,
                        Size.Empty, TextFormatFlags.NoPadding).Width;
                if (point.Y >= start.Y && point.Y < start.Y + featuresText.Font.Height &&
                    point.X >= start.X && point.X < right) return target.Item3;
            }
            return null;
        };
        featuresText.MouseMove += delegate(object sender, MouseEventArgs e) {
            featuresText.Cursor = e.Button == MouseButtons.None && linkAt(e.Location) != null ? Cursors.Hand : Cursors.IBeam;
        };
        Point press = Point.Empty;
        string pressedTarget = null;
        featuresText.MouseDown += delegate(object sender, MouseEventArgs e) {
            press = e.Location;
            pressedTarget = e.Button == MouseButtons.Left ? linkAt(press) : null;
        };
        featuresText.MouseUp += delegate(object sender, MouseEventArgs e) {
            if (e.Button != MouseButtons.Left || pressedTarget == null || featuresText.SelectionLength != 0) return;
            Size drag = SystemInformation.DragSize;
            var clickArea = new Rectangle(press.X - drag.Width / 2, press.Y - drag.Height / 2, drag.Width, drag.Height);
            if (clickArea.Contains(e.Location) && pressedTarget == linkAt(e.Location)) OpenFeatureLink(pressedTarget);
            pressedTarget = null;
        };
        featuresText.MouseLeave += delegate { featuresText.Cursor = Cursors.IBeam; };
    }

    void OpenFeatureLink(string target)
    {
        try {
            Uri url;
            if (Uri.TryCreate(target, UriKind.Absolute, out url) && (url.Scheme == "https" || url.Scheme == "http")) {
                Process.Start(url.AbsoluteUri);
                return;
            }
            if (Path.IsPathRooted(target) || target.Contains(":")) throw new IOException("Unsupported link.");
            string root = Path.GetFullPath(repository).TrimEnd('\\') + "\\";
            string file = Path.GetFullPath(Path.Combine(root, target));
            if (!file.StartsWith(root, StringComparison.OrdinalIgnoreCase) || !File.Exists(file))
                throw new IOException("Linked file was not found in the repository.");
            Process.Start(Path.Combine(Environment.SystemDirectory, "notepad.exe"), "\"" + file + "\"");
        } catch (Exception ex) { LauncherTheme.ShowMessage(ex.Message, "Cannot open link"); }
    }

    public LauncherWindow(string root) : this(root, true) { }
    public LauncherWindow(string root, bool checkVersions)
    {
        SuspendLayout();
        repository = root; onlineChecks = checkVersions;
        settingsPath = Path.Combine(root, ".local", "launcher.xml");
        iniPath = Path.Combine(root, "SeamlessCoop_here", "SeamlessCoop", "ds1sc_settings.ini");
        Text = "Q Souls 1 Launcher";
        using (var stream = typeof(LauncherWindow).Assembly.GetManifestResourceStream("QS1.ico"))
        using (var icon = new Icon(stream)) Icon = (Icon)icon.Clone();
        StartPosition = FormStartPosition.CenterScreen;
        MaximizeBox = false;
        ClientSize = new Size(610, 400); MinimumSize = new Size(570, 0);
        AutoScaleDimensions = new SizeF(96F, 96F); AutoScaleMode = AutoScaleMode.Dpi;
        Font = new Font("Segoe UI", 10);
        boldVersionFont = new Font(Font, FontStyle.Bold);
        tabBar.Dock = DockStyle.Top; tabBar.AutoSize = true; tabBar.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        tabBar.WrapContents = false; tabBar.Padding = new Padding(23, 14, 23, 0); tabBar.Margin = Padding.Empty;
        launcherTab.Text = "Launcher"; featuresTab.Text = "Features";
        foreach (var tab in new[] { launcherTab, featuresTab }) {
            tab.Appearance = Appearance.Button; tab.AutoSize = true; tab.TextAlign = ContentAlignment.MiddleCenter;
            tab.Margin = new Padding(0, 0, 8, 0); tabBar.Controls.Add(tab);
        }
        launcherTab.Checked = true;
        tabContent.Dock = DockStyle.Fill;
        layout = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(20, 12, 20, 20), ColumnCount = 1, AutoScroll = false };
        layout.SuspendLayout();
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        featuresPanel.Dock = DockStyle.Fill; featuresPanel.Padding = new Padding(23, 15, 23, 20); featuresPanel.Visible = false;
        featuresCard.Dock = DockStyle.Fill; featuresCard.Padding = new Padding(12);
        featuresCard.Paint += delegate(object sender, PaintEventArgs e) {
            using (var border = new Pen(LauncherTheme.Border)) e.Graphics.DrawRectangle(border, 0, 0, featuresCard.Width - 1, featuresCard.Height - 1);
        };
        featuresCard.Resize += delegate { featuresCard.Invalidate(); };
        featuresText.Dock = DockStyle.Fill; featuresText.ReadOnly = true; featuresText.DetectUrls = false;
        featuresText.BorderStyle = BorderStyle.None; featuresText.ScrollBars = RichTextBoxScrollBars.Vertical;
        featuresCard.Controls.Add(featuresText); featuresPanel.Controls.Add(featuresCard);
        tabContent.Controls.Add(layout); tabContent.Controls.Add(featuresPanel);
        Controls.Add(tabContent); Controls.Add(tabBar);
        Action switchTab = delegate {
            bool showFeatures = featuresTab.Checked;
            layout.Visible = !showFeatures; featuresPanel.Visible = showFeatures;
            if (!showFeatures) RequestFit();
        };
        launcherTab.CheckedChanged += delegate { if (launcherTab.Checked) switchTab(); };
        featuresTab.CheckedChanged += delegate { if (featuresTab.Checked) switchTab(); };
        versionGroup = CreateSettingsGroup(); coopGroup = CreateSettingsGroup(); saveGroup = CreateSettingsGroup();
        layout.Controls.Add(versionGroup); layout.Controls.Add(coopGroup); layout.Controls.Add(saveGroup);
        var headingRow = new TableLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1, Margin = new Padding(0, 2, 0, 10) };
        headingRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        headingRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        headingRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        headingRow.Controls.Add(new VersionLabel { Text = "Q SOULS 1", FullAccent = true, AutoSize = true,
            Anchor = AnchorStyles.Left, Margin = new Padding(3, 0, 3, 0) }, 0, 0);
        headingRow.Controls.Add(new Label { Text = "for DARK SOULS: REMASTERED", AutoSize = true,
            Anchor = AnchorStyles.Right, Margin = new Padding(12, 0, 3, 0) }, 1, 0);
        versionGroup.Controls.Add(headingRow);
        string version = File.Exists(Path.Combine(root, "VERSION.txt")) ? File.ReadAllText(Path.Combine(root, "VERSION.txt")).Trim() : null;
        installedSouls.Text = "Installed: " + (String.IsNullOrWhiteSpace(version) ? "Unavailable" : "v" + version); installedSouls.AutoSize = true;
        newestSouls.Text = "Newest: Checking..."; newestSouls.AutoSize = true;
        var versions = new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            FlowDirection = FlowDirection.TopDown, WrapContents = false, Margin = Padding.Empty, Dock = DockStyle.Fill };
        versions.Controls.Add(installedSouls); versions.Controls.Add(newestSouls);
        var updateRow = new TableLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
            Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1, Margin = Padding.Empty };
        updateRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        updateRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        updateRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        updateRow.Controls.Add(versions, 0, 0);
        update.Text = "Update to Q Souls 1"; update.AutoSize = true; update.Enabled = false;
        update.Click += delegate { BeginOperation("update"); };
        update.Anchor = AnchorStyles.Right;
        updateRow.Controls.Add(update, 1, 0); versionGroup.Controls.Add(updateRow);
        seamless.Text = "Enable Seamless Co-op"; seamless.AutoSize = true; coopGroup.Controls.Add(seamless);
        qScaling.Text = "Q Scaling for NG+ 3 Player"; qScaling.AutoSize = true;
        disableInvasions.Text = "Disable Invasions"; disableInvasions.AutoSize = true;
        var coopOptions = new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Dock = DockStyle.Fill, Margin = Padding.Empty };
        qScaling.Margin = new Padding(3, 3, 20, 3);
        coopOptions.Controls.Add(qScaling); coopOptions.Controls.Add(disableInvasions); coopGroup.Controls.Add(coopOptions);
        installedCoop.AutoSize = true; coopGroup.Controls.Add(installedCoop);
        newestCoop.Text = "Newest: Checking..."; newestCoop.AutoSize = true; coopGroup.Controls.Add(newestCoop);
        downloadCoop.Text = "Open Seamless Co-op Download Page"; downloadCoop.AutoSize = true;
        downloadCoop.Click += delegate {
            zipHint.Visible = true;
            try { Process.Start(new ProcessStartInfo("https://www.nexusmods.com/darksoulsremastered/mods/899?tab=files") { UseShellExecute = true }); }
            catch (Exception ex) { ShowError(ex); }
        };
        coopGroup.Controls.Add(downloadCoop);
        zipHint.Text = "Drag the downloaded ZIP file onto this window to install Seamless Co-op.";
        zipHint.AutoSize = true; zipHint.MaximumSize = new Size(550, 0); zipHint.Visible = false; coopGroup.Controls.Add(zipHint);
        AllowDrop = true;
        DragEnter += delegate(object sender, DragEventArgs e) {
            var files = e.Data.GetData(DataFormats.FileDrop) as string[];
            e.Effect = !worker.IsBusy && files != null && files.Length == 1 && files[0].EndsWith(".zip", StringComparison.OrdinalIgnoreCase) ? DragDropEffects.Copy : DragDropEffects.None;
        };
        DragDrop += delegate(object sender, DragEventArgs e) {
            var files = e.Data.GetData(DataFormats.FileDrop) as string[];
            if (files != null && files.Length == 1) InstallArchive(files[0]);
        };
        var passwordRow = new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Dock = DockStyle.Fill };
        passwordRow.Controls.Add(new Label { Text = "Co-op password:", AutoSize = true, Margin = new Padding(0, 6, 12, 0) });
        password.Width = 230; password.UseSystemPasswordChar = false; passwordRow.Controls.Add(password);
        password.KeyDown += PasswordKeyDown;
        coopGroup.Controls.Add(passwordRow);
        controllerHelper.Text = "Controller detection helper"; controllerHelper.AutoSize = true;
        saveGroup.Controls.Add(controllerHelper);
        eldenRingInputs.Text = "Elden Ring Inputs"; eldenRingInputs.AutoSize = true;
        saveGroup.Controls.Add(eldenRingInputs);
        var saveModes = new FlowLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Dock = DockStyle.Fill };
        saveModes.Controls.Add(new Label { Text = "Savegame:", AutoSize = true, Margin = new Padding(0, 7, 12, 0) });
        sl2.Text = ".sl2"; co2.Text = ".co2"; custom.Text = "custom";
        foreach (var mode in new[] { sl2, co2, custom }) { mode.Appearance = Appearance.Button; mode.AutoSize = true; mode.TextAlign = ContentAlignment.MiddleCenter; saveModes.Controls.Add(mode); }
        sl2.Checked = true; saveGroup.Controls.Add(saveModes);
        customExtensionGroup.BorderStyle = BorderStyle.FixedSingle; customExtensionGroup.BackColor = LauncherTheme.Input;
        customExtensionPrefix.Text = "."; customExtensionPrefix.Dock = DockStyle.Left; customExtensionPrefix.Width = 8;
        customExtensionPrefix.TextAlign = ContentAlignment.MiddleCenter; customExtensionPrefix.BackColor = LauncherTheme.Input; customExtensionPrefix.ForeColor = LauncherTheme.Ink;
        var customEntry = new Panel { Dock = DockStyle.Fill, Padding = new Padding(0, 4, 4, 4), BackColor = LauncherTheme.Input };
        customExtension.BorderStyle = BorderStyle.None; customExtension.Dock = DockStyle.Fill;
        customEntry.Controls.Add(customExtension); customExtensionGroup.Controls.Add(customEntry); customExtensionGroup.Controls.Add(customExtensionPrefix);
        customExtensionPrefix.Click += delegate { customExtension.Focus(); };
        saveModes.Controls.Add(customExtensionGroup);
        saveInfo.AutoSize = false; saveInfo.Dock = DockStyle.Fill; saveInfo.MaximumSize = new Size(550, 0); saveGroup.Controls.Add(saveInfo);
        var openSaves = new Button { Text = "Open savefile folder", AutoSize = true };
        openSaves.Click += delegate {
            try {
                string path = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "NBGI", "DARK SOULS REMASTERED");
                if (!Directory.Exists(path)) throw new IOException("No save folder found. Create a character first.");
                Process.Start(new ProcessStartInfo("explorer.exe", "\"" + path + "\"") { UseShellExecute = true });
            } catch (Exception ex) { ShowError(ex); }
        };
        // Equal percent columns keep all actions on one row, each as wide as the longest label needs.
        var actions = new TableLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Anchor = AnchorStyles.Left,
            ColumnCount = 3, RowCount = 1 };
        actions.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        play.Text = "Play"; check.Text = "Verify setup";
        foreach (Button button in new[] { play, openSaves, check }) {
            button.AutoSize = true; button.Dock = DockStyle.Fill;
            actions.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100)); actions.Controls.Add(button);
        }
        // The default GrowOnly mode keeps oversized buttons after DPI scaling.
        foreach (Button button in new[] { update, downloadCoop, play, openSaves, check }) button.AutoSizeMode = AutoSizeMode.GrowAndShrink;
        saveGroup.Controls.Add(actions);
        status.AutoSize = true; status.MaximumSize = new Size(550, 0); status.Text = "Ready. Keep Steam running and signed in."; saveGroup.Controls.Add(status);
        details.Multiline = true; details.ReadOnly = true; details.DetectUrls = false; details.ScrollBars = RichTextBoxScrollBars.Vertical;
        details.AutoSize = false; details.Dock = DockStyle.Fill; details.MinimumSize = new Size(100, 0); layout.Controls.Add(details);
        FinishSettingsRows(versionGroup); FinishSettingsRows(coopGroup); FinishSettingsRows(saveGroup);
        layout.RowStyles.Clear();
        layout.RowCount = layout.Controls.Count;
        for (int i = 0; i < layout.Controls.Count; i++) {
            layout.SetCellPosition(layout.Controls[i], new TableLayoutPanelCellPosition(0, i));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        }
        details.TextChanged += delegate {
            ColorOutput();
            pendingDetailsScroll = !String.IsNullOrWhiteSpace(details.Text);
            if (!pendingDetailsScroll) detailsScrollTimer.Stop();
            RequestFit();
            TryAutoScrollDetails();
        };
        details.VScroll += delegate { NoteDetailsUserScroll(); };
        details.MouseWheel += delegate { NoteDetailsUserScroll(); };
        details.MouseLeave += delegate { TryAutoScrollDetails(); };
        detailsScrollTimer.Tick += delegate { detailsScrollTimer.Stop(); TryAutoScrollDetails(); };
        layout.Layout += delegate { RequestFit(); };
        ClientSizeChanged += delegate { RequestFit(); };
        DpiChanged += delegate { ConstrainToScreen(); RequestFit(); };
        LocationChanged += delegate { ConstrainToScreen(); };
        Load += delegate { FitToContent(); };
        play.Click += delegate { Run(false); }; check.Click += delegate { if (SettingsReady()) { RefreshVersions(); BeginOperation("setup", seamless.Checked ? "Enabled" : "Disabled"); } };
        seamless.CheckedChanged += delegate { UpdateSaveInfo(); };
        FormClosing += delegate(object sender, FormClosingEventArgs e) {
            if (worker.IsBusy && !restarting) { e.Cancel = true; status.Text = "Please wait for the current operation to finish."; return; }
            if (SettingsSaving()) { e.Cancel = true; closeAfterSave = true; status.Text = "Saving settings before closing..."; }
        };
        worker.DoWork += RunBackend;
        worker.RunWorkerCompleted += OperationCompleted;
        versionWorker.DoWork += delegate(object sender, DoWorkEventArgs e) { e.Result = RepositoryUpdates.CheckVersions(); };
        versionWorker.RunWorkerCompleted += delegate(object sender, RunWorkerCompletedEventArgs e) {
            if (IsDisposed) return;
            if (e.Error != null) { newestSouls.Text = "Newest: Unavailable"; newestCoop.Text = "Newest: Unavailable"; UpdateVersionStyles(); return; }
            var result = (VersionCheck)e.Result;
            newest = result.Souls;
            newestSouls.Text = "Newest: " + (newest == null ? "Unavailable" : "v" + newest.Version);
            newestCoop.Text = "Newest: " + (result.CoopVersion == null ? "Unavailable" : "v" + result.CoopVersion);
            UpdateVersionStyles();
            update.Text = newest == null ? "Update to Q Souls 1" : "Update to Q Souls 1 v" + newest.Version;
            UpdateButton();
            if (!worker.IsBusy && details.Text.Length == 0 && newest != null && !RepositoryUpdates.Distributable(newest)) details.Text = BulletOutput("The GitHub snapshot does not include the prebuilt GUI launcher yet. Publish the .exe and its .config with the repository to enable automatic updates.");
            if (!worker.IsBusy && details.Text.Length == 0 && (result.SoulsError != null || result.CoopError != null)) details.Text = BulletOutput("Version lookup: " + result.SoulsError + Environment.NewLine + result.CoopError + Environment.NewLine + "The launcher can still be used offline.");
        };
        string previousReport = Path.Combine(root, ".local", "setup-report.txt");
        if (File.Exists(previousReport)) {
            details.Text = BulletOutput(File.ReadAllText(previousReport));
            try { File.Delete(previousReport); } catch { }
        }
        RefreshInstallation();
        var settings = new LauncherSettings();
        if (File.Exists(settingsPath)) using (var reader = File.OpenRead(settingsPath)) settings = (LauncherSettings)new XmlSerializer(typeof(LauncherSettings)).Deserialize(reader);
        controllerHelper.Checked = settings.ControllerHelper;
        eldenRingInputs.Checked = settings.EldenRingInputs;
        seamless.Checked = settings.Seamless && Installed();
        qScaling.Checked = settings.QScaling;
        disableInvasions.Checked = settings.DisableInvasions;
        customExtension.Text = settings.CustomSaveExtension ?? "";
        if (settings.SaveMode == "co2") co2.Checked = true;
        else if (settings.SaveMode == "custom") custom.Checked = true;
        if (File.Exists(iniPath)) password.Text = LauncherFiles.ReadValue(File.ReadAllText(iniPath), "PASSWORD", "cooppassword", "");
        saveTimer.Tick += delegate { saveTimer.Stop(); StartSaving(); };
        saveWorker.DoWork += delegate(object sender, DoWorkEventArgs e) {
            var change = (SettingsChange)e.Argument;
            PersistSettings(change.Seamless, change.Password, change.SaveMode, change.CustomExtension, change.ControllerHelper, change.EldenRingInputs, change.QScaling, change.DisableInvasions);
        };
        saveWorker.RunWorkerCompleted += SaveCompleted;
        seamless.CheckedChanged += delegate { QueueSave(); };
        qScaling.CheckedChanged += delegate { QueueSave(); };
        disableInvasions.CheckedChanged += delegate { QueueSave(); };
        controllerHelper.CheckedChanged += delegate { QueueSave(); };
        eldenRingInputs.CheckedChanged += delegate { QueueSave(); };
        password.TextChanged += delegate { QueueSave(); };
        foreach (var mode in new[] { sl2, co2, custom }) mode.CheckedChanged += delegate(object sender, EventArgs e) { if (((RadioButton)sender).Checked) { UpdateSaveInfo(); QueueSave(); } };
        customExtension.TextChanged += delegate { UpdateSaveInfo(); QueueSave(); };
        LauncherTheme.Apply(this);
        tabBar.BackColor = tabContent.BackColor = layout.BackColor = featuresPanel.BackColor = LauncherTheme.Background;
        featuresCard.BackColor = featuresText.BackColor = LauncherTheme.Surface;
        WireFeatureLinks(FormatFeatures(LauncherFiles.ReadFeatures(Path.Combine(root, "README.md"))));
        foreach (Button button in new[] { update, play, openSaves, check }) button.Padding = new Padding(10, 4, 10, 4);
        play.BackColor = LauncherTheme.Accent; play.ForeColor = LauncherTheme.AccentInk;
        customExtensionGroup.BackColor = customExtensionPrefix.BackColor = customEntry.BackColor = LauncherTheme.Input;
        status.ForeColor = LauncherTheme.Ember;
        QueueSave();
        UpdateSaveInfo(); versionGroup.ResumeLayout(true); coopGroup.ResumeLayout(true); saveGroup.ResumeLayout(true); layout.ResumeLayout(true); ResumeLayout(true);
        Shown += delegate {
            FitToContent();
            if (onlineChecks) RefreshVersions();
            System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                try {
                    if (RepositoryUpdates.CleanupUpdates(repository)) {
                        System.Threading.Thread.Sleep(500);
                        RepositoryUpdates.CleanupUpdates(repository);
                    }
                } catch { }
            });
        };
    }
    TableLayoutPanel CreateSettingsGroup() {
        var group = new TableLayoutPanel {
            ColumnCount = 1, AutoSize = false,
            Dock = DockStyle.Fill, Padding = new Padding(10), Margin = new Padding(3, 3, 3, 8),
            BackColor = LauncherTheme.Surface
        };
        group.SuspendLayout(); group.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        group.Paint += delegate(object sender, PaintEventArgs e) {
            using (var border = new Pen(LauncherTheme.Border)) e.Graphics.DrawRectangle(border, 0, 0, group.Width - 1, group.Height - 1);
        };
        group.Layout += delegate { RequestFit(); };
        return group;
    }
    static void FinishSettingsRows(TableLayoutPanel group) {
        group.RowStyles.Clear(); group.RowCount = group.Controls.Count;
        for (int i = 0; i < group.Controls.Count; i++) {
            group.SetCellPosition(group.Controls[i], new TableLayoutPanelCellPosition(0, i));
            group.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        }
    }
    int ContentRowHeight(Control control, int width, float scale) {
        if (control == zipHint && !zipHint.Visible) return 0;
        var flow = control as FlowLayoutPanel;
        if (flow != null) {
            // Measure the controls, never the old height of their container.
            flow.AutoSize = false;
            int used = flow.Padding.Left, rowHeight = 0, height = flow.Padding.Vertical;
            int available = Math.Max(1, width - flow.Padding.Horizontal);
            foreach (Control child in flow.Controls) {
                if (!child.Visible) continue;
                Size size;
                var input = child as TextBox;
                if (input != null) size = new Size(input.Width, input.PreferredHeight);
                else size = child.AutoSize ? child.GetPreferredSize(Size.Empty) : child.Size;
                int outerWidth = size.Width + child.Margin.Horizontal;
                if (flow.WrapContents && used > flow.Padding.Left && used - flow.Padding.Left + outerWidth > available) {
                    height += rowHeight; used = flow.Padding.Left; rowHeight = 0;
                }
                used += outerWidth;
                rowHeight = Math.Max(rowHeight, size.Height + child.Margin.Vertical);
                if (flow.GetFlowBreak(child)) { height += rowHeight; used = flow.Padding.Left; rowHeight = 0; }
            }
            return height + rowHeight;
        }
        if (control is VersionLabel) return control.GetPreferredSize(new Size(width, 0)).Height;
        var label = control as Label;
        if (label != null) {
            if (label.MaximumSize.Width > 0) width = Math.Min(width, label.MaximumSize.Width);
            return TextRenderer.MeasureText(label.Text, label.Font, new Size(Math.Max(1, width), Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl).Height + label.Padding.Vertical;
        }
        return control.GetPreferredSize(new Size(Math.Max(1, width), 0)).Height;
    }
    void SizeSettingsGroup(TableLayoutPanel group, float scale) {
        int width = Math.Max(1, layout.ClientSize.Width - layout.Padding.Horizontal - group.Margin.Horizontal - group.Padding.Horizontal);
        int height = group.Padding.Vertical;
        foreach (Control child in group.Controls) {
            int row = group.GetRow(child);
            int contentHeight = ContentRowHeight(child, Math.Max(1, width - child.Margin.Horizontal), scale);
            int rowHeight = contentHeight > 0 ? contentHeight + child.Margin.Vertical : 0;
            group.RowStyles[row].SizeType = SizeType.Absolute;
            group.RowStyles[row].Height = rowHeight;
            height += rowHeight;
        }
        RowStyle outerRow = layout.RowStyles[layout.GetRow(group)];
        outerRow.SizeType = SizeType.Absolute;
        outerRow.Height = height + group.Margin.Vertical;
    }
    void RequestFit() {
        if (fitQueued || fittingContent || !IsHandleCreated || IsDisposed) return;
        fitQueued = true;
        BeginInvoke(new Action(() => { fitQueued = false; if (!IsDisposed) FitToContent(); }));
    }
    protected override void WndProc(ref Message message) {
        base.WndProc(ref message);
        // Recheck after resolution, taskbar/work-area, or per-monitor DPI changes.
        if (message.Msg == 0x007E || message.Msg == 0x001A || message.Msg == 0x02E0) {
            ConstrainToScreen(); RequestFit();
        }
    }
    public static Rectangle ScreenBounds(Rectangle desired, Rectangle workingArea) {
        int width = Math.Min(Math.Max(1, desired.Width), workingArea.Width);
        int height = Math.Min(Math.Max(1, desired.Height), workingArea.Height);
        int left = Math.Max(workingArea.Left, Math.Min(desired.Left, workingArea.Right - width));
        int top = Math.Max(workingArea.Top, Math.Min(desired.Top, workingArea.Bottom - height));
        return new Rectangle(left, top, width, height);
    }
    public static Rectangle AvailableScreenArea(Rectangle workingArea, int dpi) {
        int margin = Math.Min((int)Math.Round(16 * dpi / 96F), Math.Max(0, (workingArea.Height - 1) / 4));
        return new Rectangle(workingArea.Left, workingArea.Top + margin, workingArea.Width, workingArea.Height - 2 * margin);
    }
    void ApplyScreenBounds(Rectangle desired) {
        Rectangle workingArea = AvailableScreenArea(Screen.FromControl(this).WorkingArea, DeviceDpi);
        Size minimum = new Size(Math.Min((int)Math.Round(570 * DeviceDpi / 96F), workingArea.Width), 0);
        if (MinimumSize != minimum) MinimumSize = minimum;
        if (MaximumSize != workingArea.Size) MaximumSize = workingArea.Size;
        desired.Width = Math.Max(minimum.Width, desired.Width);
        Rectangle fitted = ScreenBounds(desired, workingArea);
        if (Bounds != fitted) SetBounds(fitted.X, fitted.Y, fitted.Width, fitted.Height, BoundsSpecified.All);
    }
    void ConstrainToScreen() {
        if (fittingContent || !IsHandleCreated || IsDisposed || WindowState != FormWindowState.Normal) return;
        fittingContent = true;
        try { ApplyScreenBounds(Bounds); }
        finally { fittingContent = false; }
    }
    void FitToContent() {
        if (fittingContent || !IsHandleCreated || IsDisposed || WindowState != FormWindowState.Normal) return;
        fittingContent = true;
        try {
            ApplyScreenBounds(Bounds);
            if (!layout.Visible) return;
            float scale = DeviceDpi / 96F;
            int toggleGap = sl2.Margin.Right + co2.Margin.Left;
            int inputGap = (int)Math.Round(toggleGap * 2.5);
            int inset = (int)Math.Round(4 * scale);
            customExtensionPrefix.Width = (int)Math.Round(8 * scale);
            customExtensionGroup.Size = new Size(
                TextRenderer.MeasureText("0000000000", customExtension.Font, Size.Empty, TextFormatFlags.NoPadding).Width
                    + customExtensionPrefix.Width + inset + 2,
                custom.GetPreferredSize(Size.Empty).Height);
            int verticalInset = Math.Max(0, (customExtensionGroup.ClientSize.Height - customExtension.PreferredHeight) / 2);
            customExtension.Parent.Padding = new Padding(0, verticalInset, inset, verticalInset);
            int top = custom.Margin.Top;
            customExtensionGroup.Margin = new Padding(Math.Max(0, inputGap - custom.Margin.Right), top, sl2.Margin.Right, sl2.Margin.Bottom);
            for (int pass = 0; pass < 2; pass++) {
                int oldWidth = layout.ClientSize.Width;
                SizeSettingsGroup(versionGroup, scale); SizeSettingsGroup(coopGroup, scale); SizeSettingsGroup(saveGroup, scale);
                bool hasOutput = !String.IsNullOrWhiteSpace(details.Text);
                details.Visible = hasOutput;
                int outputHeight = 0;
                if (hasOutput) {
                    int textWidth = Math.Max(100, layout.ClientSize.Width - layout.Padding.Horizontal - details.Margin.Horizontal - SystemInformation.VerticalScrollBarWidth - (int)(12 * scale));
                    Size measured = TextRenderer.MeasureText(details.Text, details.Font, new Size(textWidth, Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.TextBoxControl | TextFormatFlags.NoPrefix);
                    outputHeight = Math.Min(measured.Height + (int)(12 * scale), (int)(220 * scale));
                }
                int outputIndex = layout.GetRow(details), groupsHeight = 0;
                for (int i = 0; i < layout.RowStyles.Count; i++)
                    if (i != outputIndex) groupsHeight += (int)Math.Ceiling(layout.RowStyles[i].Height);
                int desiredOutputRow = hasOutput ? outputHeight + details.Margin.Vertical : 0;
                RowStyle outputRow = layout.RowStyles[outputIndex];
                outputRow.SizeType = hasOutput ? SizeType.Percent : SizeType.Absolute;
                outputRow.Height = hasOutput ? 100 : 0;
                tabBar.PerformLayout();
                int preferred = tabBar.Height + layout.Padding.Vertical + groupsHeight + desiredOutputRow;
                int border = Height - ClientSize.Height;
                ApplyScreenBounds(new Rectangle(Left, Top, Width, preferred + border));
                layout.PerformLayout();
                if (oldWidth == layout.ClientSize.Width) break;
            }
            TryAutoScrollDetails();
        }
        finally { fittingContent = false; }
    }
}
