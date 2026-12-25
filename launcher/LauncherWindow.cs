using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using System.Xml.Serialization;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8", FrameworkDisplayName = ".NET Framework 4.8")]

public class LauncherSettings { public bool ControllerHelper = false; public bool EldenRingInputs = true; public bool Seamless = true; public bool QScaling = false; public bool DisableInvasions = true; public string SaveMode = "sl2"; public string CustomSaveExtension = ""; }

public static class LauncherFiles
{
    // Reapplied on every launcher start while the toggle is on, so changes here reach players with the next update.
    static readonly string[,] QScaling = {
        { "enemy_health_scaling", "50" }, { "enemy_damage_scaling", "0" }, { "enemy_posture_scaling", "25" },
        { "boss_health_scaling", "100" }, { "boss_damage_scaling", "0" }, { "boss_posture_scaling", "50" }
    };
    public static string ReadValue(string text, string section, string key, string fallback)
    {
        Match block = Regex.Match(text, @"(?ims)^\s*\[" + Regex.Escape(section) + @"\][^\r\n]*\r?\n(?<body>.*?)(?=^\s*\[|\z)");
        Match value = Regex.Match(block.Groups["body"].Value, @"(?im)^[ \t]*" + Regex.Escape(key) + @"[ \t]*=[ \t]*([^\r\n]*)");
        return value.Success ? value.Groups[1].Value.Trim() : fallback;
    }
    public static string SetPassword(string text, string password)
    {
        if (password.IndexOfAny(new char[] { '\r', '\n', '\0' }) >= 0)
            throw new InvalidOperationException("The password must be a single line.");
        Match section = Regex.Match(text, @"(?ims)^\s*\[PASSWORD\][^\r\n]*\r?\n(?<body>.*?)(?=^\s*\[|\z)");
        if (!section.Success) throw new InvalidOperationException("The Seamless settings are missing [PASSWORD].");
        Group body = section.Groups["body"];
        if (!Regex.IsMatch(body.Value, @"(?im)^\s*cooppassword\s*="))
            throw new InvalidOperationException("The Seamless settings are missing cooppassword.");
        string updated = Regex.Replace(body.Value, @"(?im)^([ \t]*cooppassword[ \t]*=[ \t]*)[^\r\n]*", m => m.Groups[1].Value + password);
        return text.Substring(0, body.Index) + updated + text.Substring(body.Index + body.Length);
    }
    public static string SetSaveExtension(string text, string extension) {
        if (!Regex.IsMatch(extension ?? "", "^[a-zA-Z0-9]{1,120}$")) throw new InvalidOperationException("Enter a save extension using 1 to 120 letters or numbers after the dot.");
        Match section = Regex.Match(text, @"(?ims)^\s*\[SAVE\][^\r\n]*\r?\n(?<body>.*?)(?=^\s*\[|\z)");
        if (!section.Success || !Regex.IsMatch(section.Groups["body"].Value, @"(?im)^[ \t]*save_file_extension[ \t]*=")) throw new InvalidOperationException("The Seamless settings are missing save_file_extension in [SAVE].");
        Group body = section.Groups["body"];
        string updated = Regex.Replace(body.Value, @"(?im)^([ \t]*save_file_extension[ \t]*=[ \t]*)[^\r\n]*", m => m.Groups[1].Value + extension.ToUpperInvariant());
        return text.Substring(0, body.Index) + updated + text.Substring(body.Index + body.Length);
    }
    public static string SetQScaling(string text) {
        Group body = Regex.Match(text, @"(?ims)^\s*\[SCALING\][^\r\n]*\r?\n(?<body>.*?)(?=^\s*\[|\z)").Groups["body"];
        string updated = body.Value;
        for (int i = 0; i < QScaling.GetLength(0); i++) {
            string key = QScaling[i, 0], value = QScaling[i, 1], pattern = @"(?im)^([ \t]*" + key + @"[ \t]*=[ \t]*)[^\r\n]*";
            if (!Regex.IsMatch(updated, pattern)) throw new InvalidOperationException("The Seamless settings are missing " + key + " in [SCALING].");
            updated = Regex.Replace(updated, pattern, m => m.Groups[1].Value + value);
        }
        return text.Substring(0, body.Index) + updated + text.Substring(body.Index + body.Length);
    }
    public static string SetInvasionsDisabled(string text, bool disabled) {
        Group body = Regex.Match(text, @"(?ims)^\s*\[GAMEPLAY\][^\r\n]*\r?\n(?<body>.*?)(?=^\s*\[|\z)").Groups["body"];
        const string pattern = @"(?im)^([ \t]*allow_invaders[ \t]*=[ \t]*)[^\r\n]*";
        if (!Regex.IsMatch(body.Value, pattern)) throw new InvalidOperationException("The Seamless settings are missing allow_invaders in [GAMEPLAY].");
        string updated = Regex.Replace(body.Value, pattern, m => m.Groups[1].Value + (disabled ? "0" : "1"));
        return text.Substring(0, body.Index) + updated + text.Substring(body.Index + body.Length);
    }
    public static void RequireRealDirectory(string path)
    {
        for (string item = Path.GetFullPath(path); item != null; item = Path.GetDirectoryName(item))
            if (Directory.Exists(item) && (File.GetAttributes(item) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Settings cannot be written through a directory link: " + item);
    }
    public static string ExtractFeatures(string markdown)
    {
        Match section = Regex.Match(markdown ?? "", @"(?ims)^[ \t]*#[ \t]+Features[ \t]*(?:\r?\n|\z)(?<body>.*?)(?=^[ \t]*#[ \t]+|\z)");
        if (!section.Success) return "";
        string body = section.Groups["body"].Value.Trim();
        return body.Length == 0 ? "" : Regex.Replace(body, @"\r\n|\n|\r", Environment.NewLine);
    }
    public static string ReadFeatures(string readmePath)
    {
        if (!File.Exists(readmePath)) return "README.md was not found.";
        try {
            string features = ExtractFeatures(File.ReadAllText(readmePath));
            return features.Length > 0 ? features : "No # Features section was found in README.md.";
        } catch (Exception ex) { return "Could not read README.md: " + ex.Message; }
    }
    public static void Write(string path, string text)
    {
        RequireRealDirectory(Path.GetDirectoryName(path));
        if (File.Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
            throw new IOException("Settings cannot be written through a file link.");
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        string temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try {
            File.WriteAllText(temporary, text, new System.Text.UTF8Encoding(false));
            if (File.Exists(path)) File.Replace(temporary, path, null);
            else File.Move(temporary, path);
        }
        finally { if (File.Exists(temporary)) File.Delete(temporary); }
    }
}

public sealed partial class LauncherWindow : Form
{
    readonly string repository, settingsPath, iniPath;
    readonly CheckBox seamless = new AccentCheckBox(), qScaling = new AccentCheckBox(), disableInvasions = new AccentCheckBox(), controllerHelper = new AccentCheckBox(), eldenRingInputs = new AccentCheckBox();
    readonly TextBox password = new TextBox();
    readonly RadioButton sl2 = new RadioButton(), co2 = new RadioButton(), custom = new RadioButton();
    readonly TextBox customExtension = new TextBox();
    readonly Panel customExtensionGroup = new Panel();
    readonly Label customExtensionPrefix = new SaveExtensionPrefix();
    readonly Label saveInfo = new Label(), status = new Label();
    readonly Label installedSouls = new VersionLabel(), newestSouls = new VersionLabel(), installedCoop = new VersionLabel(), newestCoop = new VersionLabel(), zipHint = new Label();
    readonly Button play = new Button(), check = new Button();
    readonly Button downloadCoop = new Button(), update = new Button();
    readonly RichTextBox details = new RichTextBox();
    readonly RadioButton launcherTab = new RadioButton(), featuresTab = new RadioButton();
    readonly FlowLayoutPanel tabBar = new FlowLayoutPanel();
    readonly Panel tabContent = new Panel(), featuresPanel = new Panel(), featuresCard = new Panel();
    readonly RichTextBox featuresText = new RichTextBox();
    readonly TableLayoutPanel layout, versionGroup, coopGroup, saveGroup;
    bool fittingContent, fitQueued;
    readonly BackgroundWorker worker = new BackgroundWorker(), versionWorker = new BackgroundWorker();
    readonly BackgroundWorker saveWorker = new BackgroundWorker();
    readonly System.Windows.Forms.Timer saveTimer = new System.Windows.Forms.Timer { Interval = 250 };
    readonly System.Windows.Forms.Timer detailsScrollTimer = new System.Windows.Forms.Timer { Interval = 2000 };
    DateTime lastDetailsScrollUtc = DateTime.MinValue;
    bool pendingDetailsScroll, autoScrollingDetails;
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);
    sealed class SettingsChange { public bool Seamless; public bool QScaling; public bool DisableInvasions; public bool ControllerHelper; public bool EldenRingInputs; public string Password; public string SaveMode; public string CustomExtension; public int Revision; }
    SettingsChange saving;
    int saveRevision, savedRevision;
    bool saveFailed, closeAfterSave, showInstallSuccess;
    const string PasswordPrompt = "Enter a co-op password. Everyone in your party must use the same password.";
    const string Sl2Remark = "Vanilla, works with Steam cloud sync.\r\nOnly load modded saves in the modded game and vice versa.";
    const string Co2Remark = "Default for Seemless Co-op. Doesn't work with Steam cloud sync.";
    const string CustomRemark = "You better know what you are doing!";
    const string InstallSuccess = "Seamless Co-op installed successfully";
    readonly Font boldVersionFont;
    PublishedVersion newest;
    bool checking, wasInstalled, restarting;
    readonly bool onlineChecks;

    void PasswordKeyDown(object sender, KeyEventArgs e) {
        if (!e.Control || e.Alt || e.KeyCode != Keys.Back) return;
        // Standard TextBox otherwise inserts DEL (U+007F) for Ctrl+Backspace.
        e.Handled = true; e.SuppressKeyPress = true;
        if (password.SelectionLength > 0) { password.SelectedText = ""; return; }
        int end = password.SelectionStart, start = end;
        while (start > 0 && Char.IsWhiteSpace(password.Text[start - 1])) start--;
        if (start > 0) {
            bool word = Char.IsLetterOrDigit(password.Text[start - 1]) || password.Text[start - 1] == '_';
            while (start > 0 && !Char.IsWhiteSpace(password.Text[start - 1]) &&
                (Char.IsLetterOrDigit(password.Text[start - 1]) || password.Text[start - 1] == '_') == word) start--;
        }
        password.Select(start, end - start);
        if (password.SelectionLength > 0) password.SelectedText = "";
    }
    void RefreshVersions() { if (onlineChecks && !versionWorker.IsBusy) versionWorker.RunWorkerAsync(); }
    void RefreshInstallation() {
        bool installed = Installed();
        seamless.Enabled = installed && !worker.IsBusy;
        try { installedCoop.Text = "Installed: " + (installed ? RepositoryUpdates.CoopInstalled(repository) : "not installed"); }
        catch { installedCoop.Text = "Installed: Unknown (installed)"; }
        UpdateVersionStyles();
    }
    void UpdateVersionStyles() {
        StyleVersionPair(installedSouls, newestSouls);
        StyleVersionPair(installedCoop, newestCoop);
    }
    void StyleVersionPair(Label local, Label remote) {
        bool different = false;
        Match first = Regex.Match(local.Text, @"\sv(\d+\.\d+(?:\.\d+){0,2})$");
        Match second = Regex.Match(remote.Text, @"\sv(\d+\.\d+(?:\.\d+){0,2})$");
        if (first.Success && second.Success) {
            try { different = RepositoryUpdates.ParseVersion(first.Groups[1].Value) != RepositoryUpdates.ParseVersion(second.Groups[1].Value); }
            catch { }
        }
        ((VersionLabel)local).AccentVersion = ((VersionLabel)remote).AccentVersion = different;
        local.Font = remote.Font = different ? boldVersionFont : Font;
        local.Invalidate(); remote.Invalidate();
    }
    bool Installed() {
        foreach (string relative in new[] { "ds1sc.dll", "ds1sc_settings.ini", "locale\\english.json" })
            if (!File.Exists(Path.Combine(repository, "SeamlessCoop_here", "SeamlessCoop", relative))) return false;
        return true;
    }
    void UpdateButton() {
        bool available = false;
        try { available = RepositoryUpdates.Distributable(newest) && RepositoryUpdates.Newer(RepositoryUpdates.InstalledVersion(repository), newest.Version); } catch { }
        update.BackColor = available ? LauncherTheme.Accent : LauncherTheme.Surface;
        update.ForeColor = available ? LauncherTheme.AccentInk : LauncherTheme.Ink;
        update.Enabled = !worker.IsBusy && !SettingsSaving() && !saveFailed && available;
    }
    string SaveMode() { return co2.Checked ? "co2" : custom.Checked ? "custom" : "sl2"; }
    string SaveExtension() { return custom.Checked ? customExtension.Text : co2.Checked ? "co2" : "sl2"; }
    void UpdateSaveInfo() {
        password.Enabled = qScaling.Enabled = disableInvasions.Enabled = seamless.Checked && !worker.IsBusy;
        customExtensionGroup.Visible = custom.Checked;
        string extension = SaveExtension();
        string remark = custom.Checked ? CustomRemark : extension.Equals("sl2", StringComparison.OrdinalIgnoreCase) ? Sl2Remark : extension.Equals("co2", StringComparison.OrdinalIgnoreCase) ? Co2Remark : CustomRemark;
        saveInfo.Text = remark;
        RequestFit();
    }
    bool SettingsSaving() { return saveWorker.IsBusy || saveTimer.Enabled || (!saveFailed && savedRevision != saveRevision); }
    bool SettingsReady() { return !SettingsSaving() && !saveFailed && savedRevision == saveRevision; }
    void UpdatePlayButton() { play.Enabled = !worker.IsBusy && SettingsReady(); }
    void QueueSave() {
        saveRevision++; saveFailed = false;
        saveTimer.Stop(); saveTimer.Start();
        UpdatePlayButton(); UpdateButton();
    }
    void StartSaving() {
        if (saveWorker.IsBusy || IsDisposed) return;
        saving = new SettingsChange { ControllerHelper = controllerHelper.Checked, EldenRingInputs = eldenRingInputs.Checked, Seamless = seamless.Checked, QScaling = qScaling.Checked, DisableInvasions = disableInvasions.Checked, Password = password.Text, SaveMode = SaveMode(), CustomExtension = customExtension.Text, Revision = saveRevision };
        try { saveWorker.RunWorkerAsync(saving); }
        catch (Exception ex) { saveFailed = true; closeAfterSave = false; ShowSaveError(ex); }
        UpdatePlayButton(); UpdateButton();
    }
    void SaveCompleted(object sender, RunWorkerCompletedEventArgs e) {
        if (IsDisposed) return;
        if (InvokeRequired) { BeginInvoke(new Action(() => SaveCompleted(sender, e))); return; }
        if (saving.Revision != saveRevision) {
            // A newer edit must reach disk before Play can be enabled.
            saveTimer.Stop(); StartSaving(); return;
        }
        if (e.Error != null) { saveFailed = true; closeAfterSave = false; ShowSaveError(e.Error); }
        else {
            savedRevision = saving.Revision; saveFailed = false;
            string passwordNotice = BulletOutput((showInstallSuccess ? InstallSuccess + Environment.NewLine : "") + PasswordPrompt);
            if (details.Text.Replace("\r", "") == passwordNotice.Replace("\r", "")) details.Text = showInstallSuccess ? BulletOutput(InstallSuccess) : "";
            SetSaveFeedback("\u2705 Settings saved");
        }
        UpdatePlayButton(); UpdateButton();
        if (closeAfterSave && SettingsReady()) { closeAfterSave = false; Close(); }
    }
    void SetSaveFeedback(string message) {
        var lines = new System.Collections.Generic.List<string>();
        foreach (string line in details.Text.Replace("\r", "").Split('\n')) {
            string content = line.Trim().TrimStart('\u2022', ' ');
            if (content.Length == 0 || content.StartsWith("\u2705 Settings saved") || content.StartsWith("\u26A0\uFE0F Could not save settings.")) continue;
            lines.Add(line);
        }
        lines.Add(message);
        details.Text = String.Join(Environment.NewLine, lines);
    }
    void ColorOutput() {
        autoScrollingDetails = true;
        try {
            details.SelectAll(); details.SelectionColor = LauncherTheme.Ink;
            int offset = 0;
            foreach (string line in details.Lines) {
                string content = line.TrimStart('\u2022', ' ');
                int symbol = offset + line.Length - content.Length;
                if (content.StartsWith("\u2705")) {
                    details.Select(symbol, 1); details.SelectionColor = Color.FromArgb(142, 192, 145);
                }
                else if (content.StartsWith("\u26A0")) {
                    details.Select(symbol, content.StartsWith("\u26A0\uFE0F") ? 2 : 1); details.SelectionColor = LauncherTheme.Ember;
                }
                offset += line.Length + 1;
            }
            details.Select(0, 0);
        } finally { autoScrollingDetails = false; }
    }
    void NoteDetailsUserScroll() {
        if (autoScrollingDetails) return;
        lastDetailsScrollUtc = DateTime.UtcNow;
        if (pendingDetailsScroll) { detailsScrollTimer.Stop(); detailsScrollTimer.Interval = 2000; detailsScrollTimer.Start(); }
    }
    bool ShouldAutoScrollDetails(DateTime nowUtc, bool cursorInside) {
        return pendingDetailsScroll && !cursorInside && (nowUtc - lastDetailsScrollUtc).TotalMilliseconds >= 2000;
    }
    void TryAutoScrollDetails() {
        if (!pendingDetailsScroll || IsDisposed || !details.Visible || !details.IsHandleCreated) return;
        bool cursorInside = details.ClientRectangle.Contains(details.PointToClient(Cursor.Position));
        if (cursorInside) { detailsScrollTimer.Stop(); return; }
        double remainingMs = 2000 - (DateTime.UtcNow - lastDetailsScrollUtc).TotalMilliseconds;
        if (remainingMs > 0) {
            detailsScrollTimer.Stop();
            detailsScrollTimer.Interval = Math.Max(50, (int)Math.Ceiling(remainingMs));
            detailsScrollTimer.Start();
            return;
        }
        pendingDetailsScroll = false;
        detailsScrollTimer.Stop();
        autoScrollingDetails = true;
        try { SendMessage(details.Handle, 0x0115, new IntPtr(7), IntPtr.Zero); }
        finally { autoScrollingDetails = false; }
    }
    void ShowSaveError(Exception ex) {
        if (ex is InvalidOperationException && ex.Message == PasswordPrompt) {
            details.Text = BulletOutput((showInstallSuccess ? InstallSuccess + Environment.NewLine : "") + PasswordPrompt);
        }
        else {
            SetSaveFeedback("\u26A0\uFE0F Could not save settings. Change a setting to retry. " + ex.Message);
        }
        UpdatePlayButton(); UpdateButton();
    }
    void PersistSettings(bool enabled, string selectedPassword, string mode, string customValue, bool helper, bool eldenRing, bool scaling, bool noInvasions) {
        string extension = mode == "custom" ? customValue : mode;
        if (!Regex.IsMatch(extension ?? "", "^[a-zA-Z0-9]{1,120}$")) throw new InvalidOperationException("Enter a save extension using 1 to 120 letters or numbers after the dot.");
        if (enabled && String.IsNullOrWhiteSpace(selectedPassword)) throw new InvalidOperationException(PasswordPrompt);
        if (enabled && !Installed()) throw new IOException("The Seamless Co-op installation is incomplete.");
        if (Installed()) {
            string original = File.ReadAllText(iniPath), updated = LauncherFiles.SetSaveExtension(LauncherFiles.SetPassword(original, selectedPassword), extension);
            if (enabled) updated = LauncherFiles.SetInvasionsDisabled(updated, noInvasions);
            if (enabled && scaling) updated = LauncherFiles.SetQScaling(updated);
            if (updated != original) LauncherFiles.Write(iniPath, updated);
        }
        var serializer = new XmlSerializer(typeof(LauncherSettings));
        using (var writer = new StringWriter()) {
            serializer.Serialize(writer, new LauncherSettings { ControllerHelper = helper, EldenRingInputs = eldenRing, Seamless = enabled, QScaling = scaling, DisableInvasions = noInvasions, SaveMode = mode, CustomSaveExtension = customValue });
            LauncherFiles.Write(settingsPath, writer.ToString().Replace("encoding=\"utf-16\"", "encoding=\"utf-8\""));
        }
    }
    protected override void Dispose(bool disposing) {
        if (disposing) { saveTimer.Dispose(); detailsScrollTimer.Dispose(); }
        base.Dispose(disposing);
        if (disposing && boldVersionFont != null) boldVersionFont.Dispose();
    }
    void SetBusy(bool busy) {
        check.Enabled = downloadCoop.Enabled = !busy;
        UpdatePlayButton();
        seamless.Enabled = !busy && Installed(); password.Enabled = qScaling.Enabled = disableInvasions.Enabled = !busy && seamless.Checked;
        controllerHelper.Enabled = eldenRingInputs.Enabled = !busy;
        sl2.Enabled = co2.Enabled = custom.Enabled = customExtension.Enabled = !busy;
        UseWaitCursor = busy; UpdateButton();
    }
    void Run(bool validateOnly) {
        if (worker.IsBusy || !SettingsReady()) return;
        try {
            UpdateSaveInfo(); checking = validateOnly;
            details.Clear(); status.Text = validateOnly ? "Checking setup..." : "Preparing game...";
            worker.RunWorkerAsync(seamless.Checked); SetBusy(true);
        } catch (Exception ex) { SetBusy(false); ShowError(ex); }
    }
    void InstallArchive(string archive) {
        if (worker.IsBusy) return;
        if (SettingsSaving()) { status.Text = "Wait for settings to finish saving, then drop the ZIP again."; return; }
        wasInstalled = Installed();
        BeginOperation("install", archive);
    }
    void BeginOperation(string action, string archive = null) {
        if (worker.IsBusy) return;
        try {
            if (action == "update" && !SettingsReady()) return;
            showInstallSuccess = false;
            details.Clear();
            status.Text = action == "install" ? "Validating and installing Seamless Co-op..." : action == "setup" ? "Verifying setup and repairing mod files..." : "Downloading and verifying update...";
            worker.RunWorkerAsync(new string[] { action, archive }); SetBusy(true);
        } catch (Exception ex) { SetBusy(false); ShowError(ex); }
    }
    void RunBackend(object sender, DoWorkEventArgs e) {
        var action = e.Argument as string[];
        if (action != null) {
            if (action[0] == "install") { string result = SeamlessInstaller.Install(repository, action[1]); try { RepositoryUpdates.RecordCoopVersion(repository, action[1]); } catch { result += Environment.NewLine + "Installed version could not be recorded; it will display as Unknown."; } e.Result = new string[] { "install", result }; return; }
            if (action[0] == "setup") { e.Result = VerifySetup(repository, action[1] == "Enabled", newest); return; }
            var release = newest ?? RepositoryUpdates.FetchRelease("HEAD", true);
            e.Result = new string[] { "update", RepositoryUpdates.Prepare(repository, release) }; return;
        }
        e.Result = ExecuteGame(repository, (bool)e.Argument, checking);
    }
    public static Tuple<int, string> ExecuteGame(string repository, bool useCoop, bool validateOnly) {
        string powershell = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "WindowsPowerShell", "v1.0", "powershell.exe");
        string script = Path.Combine(repository, "launcher", "Start-Q-Souls-1.ps1");
        var start = new ProcessStartInfo(powershell, "-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + script + "\" -CoopMode " + (useCoop ? "Enabled" : "Disabled") + (validateOnly ? " -CheckOnly" : "")) {
            WorkingDirectory = repository, UseShellExecute = false, CreateNoWindow = true, WindowStyle = ProcessWindowStyle.Hidden, RedirectStandardOutput = true, RedirectStandardError = true
        };
        using (var process = Process.Start(start)) {
            var stdout = process.StandardOutput.ReadToEndAsync(); var stderr = process.StandardError.ReadToEndAsync(); process.WaitForExit();
            return Tuple.Create(process.ExitCode, stdout.Result + stderr.Result);
        }
    }
    public static string BulletOutput(string text) {
        var lines = (text ?? "").Replace("\r", "").Split('\n');
        var output = new System.Collections.Generic.List<string>();
        foreach (string raw in lines) { string line = raw.Trim(); if (line.Length > 0) output.Add(line.StartsWith("\u2022 ") ? line : "\u2022 " + line); }
        return String.Join(Environment.NewLine, output);
    }
    public static string[] VerifySetup(string root, bool useCoop, PublishedVersion latest) {
        var report = new System.Text.StringBuilder();
        Tuple<int, string> game = null;
        try { game = ExecuteGame(root, useCoop, true); report.AppendLine(game.Item2); }
        catch (Exception ex) { report.AppendLine("Game setup check failed: " + ex.Message); }
        try {
            var release = RepositoryUpdates.InstalledRelease(root, latest ?? RepositoryUpdates.FetchRelease("HEAD", true));
            var damaged = RepositoryUpdates.DamagedFiles(root, release);
            if (damaged.Count == 0) {
                report.AppendLine(RepositoryUpdates.VerifySnapshot(root, release));
                return new[] { "setup", report.ToString(), game != null && game.Item1 == 0 ? "Passed" : "Failed" };
            }
            report.AppendLine("Found " + damaged.Count + " missing or changed mod files. Downloading matching files from GitHub.");
            string job = RepositoryUpdates.Prepare(root, release, true);
            bool restart = damaged.Exists(file => file.Path.Equals("_launch-Q-Souls-1.exe", StringComparison.OrdinalIgnoreCase) || file.Path.Equals("_launch-Q-Souls-1.exe.config", StringComparison.OrdinalIgnoreCase));
            if (restart) return new[] { "repair", job, report.ToString() };
            report.AppendLine(RepositoryUpdates.Apply(job));
            RepositoryUpdates.CleanupUpdates(root);
            report.AppendLine(RepositoryUpdates.VerifySnapshot(root, release));
            game = ExecuteGame(root, useCoop, true);
            report.AppendLine("Setup check after repair:"); report.AppendLine(game.Item2);
            return new[] { "setup", report.ToString(), game.Item1 == 0 ? "Passed" : "Failed" };
        }
        catch (Exception ex) { report.AppendLine("Mod file verification/repair could not finish: " + ex.Message); return new[] { "setup", report.ToString(), "Failed" }; }
    }
    void OperationCompleted(object sender, RunWorkerCompletedEventArgs e) {
        if (IsDisposed) return;
        if (InvokeRequired) { BeginInvoke(new Action(() => OperationCompleted(sender, e))); return; }
        SetBusy(false);
        if (e.Error != null) { ShowError(e.Error); return; }
        var action = e.Result as string[];
        if (action != null) {
            if (action[0] == "update" || action[0] == "repair") {
                try {
                    string helper = Path.Combine(action[1], "UpdateHelper.exe");
                    Process.Start(new ProcessStartInfo(helper, "--apply-update \"" + action[1] + "\" " + Process.GetCurrentProcess().Id) { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = action[1] });
                    restarting = true; Close();
                } catch (Exception ex) { ShowError(ex); }
                return;
            }
            details.Text = BulletOutput(action[1]);
            if (action[0] == "setup") { status.Text = action[2] == "Passed" ? "Setup verified. See details below." : "Setup verification needs attention. See details below."; return; }
            showInstallSuccess = true;
            RefreshInstallation();
            if (!wasInstalled) { password.Text = LauncherFiles.ReadValue(File.ReadAllText(iniPath), "PASSWORD", "cooppassword", ""); seamless.Checked = true; }
            UpdateSaveInfo();
            bool needsPassword = seamless.Checked && String.IsNullOrWhiteSpace(password.Text);
            details.Text = BulletOutput(InstallSuccess + (needsPassword ? Environment.NewLine + PasswordPrompt : ""));
            status.Text = needsPassword ? PasswordPrompt : InstallSuccess;
            return;
        }
        var result = (Tuple<int, string>)e.Result;
        details.Text = BulletOutput(result.Item2);
        status.Text = result.Item1 == 0 ? (checking ? "Setup checks passed. Game was not launched." : "Game launched.") : "Could not complete the operation. See details below.";
        if (result.Item1 == 0 && !checking) Close();
    }
    void ShowError(Exception ex) { status.Text = ex.Message; details.Text = BulletOutput(ex.ToString()); }
}

public sealed class UpdateWindow : Form
{
    public UpdateWindow(string job, int parentId) {
        Text = "Q Souls 1 Update";
        StartPosition = FormStartPosition.CenterScreen;
        MaximizeBox = false; ClientSize = new Size(420, 100);
        AutoScaleDimensions = new SizeF(96, 96); AutoScaleMode = AutoScaleMode.Dpi;
        using (var stream = typeof(LauncherWindow).Assembly.GetManifestResourceStream("QS1.ico"))
        using (var icon = new Icon(stream)) Icon = (Icon)icon.Clone();
        var label = new Label { Dock = DockStyle.Fill, Padding = new Padding(16), Text = "Installing the verified update...", AutoSize = false };
        Controls.Add(label); LauncherTheme.Apply(this);
        var worker = new BackgroundWorker();
        FormClosing += delegate(object sender, FormClosingEventArgs e) { if (worker.IsBusy) e.Cancel = true; };
        worker.DoWork += delegate(object sender, DoWorkEventArgs e) {
            Process parent = null;
            try { parent = Process.GetProcessById(parentId); } catch (ArgumentException) { }
            if (parent != null) using (parent) { if (!parent.WaitForExit(60000)) throw new IOException("Close the launcher before updating. No files were changed."); }
            string applied = RepositoryUpdates.Apply(job);
            var plan = RepositoryUpdates.Json().Deserialize<UpdatePlan>(File.ReadAllText(Path.Combine(job, "plan.json")));
            if (plan.Repair) {
                bool coop = false;
                string settings = Path.Combine(plan.Repository, ".local", "launcher.xml");
                if (File.Exists(settings)) using (var input = File.OpenRead(settings)) coop = ((LauncherSettings)new XmlSerializer(typeof(LauncherSettings)).Deserialize(input)).Seamless;
                var checks = LauncherWindow.ExecuteGame(plan.Repository, coop, true);
                LauncherFiles.Write(Path.Combine(plan.Repository, ".local", "setup-report.txt"), LauncherWindow.BulletOutput(applied + Environment.NewLine + RepositoryUpdates.VerifySnapshot(plan.Repository, plan.Release) + Environment.NewLine + checks.Item2));
            }
            e.Result = applied;
        };
        worker.RunWorkerCompleted += delegate(object sender, RunWorkerCompletedEventArgs e) {
            if (e.Error != null) LauncherTheme.ShowMessage(e.Error.Message, Text);
            else {
                try {
                    var plan = RepositoryUpdates.Json().Deserialize<UpdatePlan>(File.ReadAllText(Path.Combine(job, "plan.json")));
                    Process.Start(new ProcessStartInfo(Path.Combine(plan.Repository, "_launch-Q-Souls-1.exe")) { UseShellExecute = true, WorkingDirectory = plan.Repository });
                } catch (Exception ex) { LauncherTheme.ShowMessage("Update installed. Reopen the launcher manually. " + ex.Message, Text); }
            }
            Close();
        };
        Shown += delegate { worker.RunWorkerAsync(); };
    }
}

static class LauncherEntry
{
    [STAThread]
    static void Main(string[] args) {
        Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
        try {
            if (args.Length == 3 && args[0] == "--apply-update") Application.Run(new UpdateWindow(args[1], Int32.Parse(args[2])));
            else Application.Run(new LauncherWindow(AppDomain.CurrentDomain.BaseDirectory));
        } catch (Exception ex) { LauncherTheme.ShowMessage(ex.Message, "Q Souls 1 Launcher"); }
    }
}